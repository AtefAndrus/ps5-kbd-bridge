// PS5 HID Keyboard Bridge — メイン
// 起動処理は仕様書 14.2、メインループは 14.3 に準拠。
//   - クロックを 240MHz に「最初」に確定（USB スタック初期化より前。仕様書 4.3 / 14.2）
//   - Host (USB-A / Pico-PIO-USB) は core1、Device (USB-C ネイティブ) は core0
//   - 入力 → host_parser → Boot Keyboard 化 → PS5 へ送信
#include <stdio.h>
#include <string.h>

#include "pico/stdlib.h"
#include "pico/multicore.h"
#include "hardware/clocks.h"

#include "pio_usb.h"
#include "tusb.h"

#include "host_parser.h"

// ---- Debug モードのホスト列挙ログ（仕様書 22.2）----------------------------
// R13 除去前後の合否を CDC で可視化する。core1(host) は volatile へ書き、
// core0(device) の dbg_task() が CDC へ出力（stack を跨いだ tud 呼び出しを避ける）。
#if BRIDGE_DEBUG
static volatile uint32_t dbg_seq;
static volatile struct {
    bool     mounted;
    uint8_t  dev, inst, proto, hidproto, layouts, rid0;
    int      fmt0;
    uint32_t umount_cnt, fail_cnt, ignored_cnt, rep_cnt;
    uint8_t  mod, k0, k1, k2;
} dbg;
static inline void dbg_bump(void) { dbg_seq++; }
static void dbg_task(void) {
    static uint32_t last = 0xFFFFFFFFu;
    static bool     was_conn = false;
    static uint32_t hb_ms = 0;

    bool conn = tud_cdc_connected();
    if (!conn) { was_conn = false; return; }

    char a[160];
    if (!was_conn) {                       // CDC 接続の立ち上がりでバナー
        was_conn = true; last = 0xFFFFFFFFu;
        int m = snprintf(a, sizeof a,
            "\r\n[boot] ps5-kbd-bridge DEBUG up. clk=240MHz. waiting USB-A device "
            "(R13 present => mount should NOT appear)\r\n");
        if (m > 0) { tud_cdc_write(a, (uint32_t)m); tud_cdc_write_flush(); }
    }

    uint32_t now = to_ms_since_boot(get_absolute_time());
    if (now - hb_ms >= 2000) {             // 2 秒ごと生存確認（CDC 経路の証明）
        hb_ms = now;
        int m = snprintf(a, sizeof a, "[hb] t=%lus host_mounted=%d rep=%lu\r\n",
            (unsigned long)(now / 1000), dbg.mounted, (unsigned long)dbg.rep_cnt);
        if (m > 0) { tud_cdc_write(a, (uint32_t)m); tud_cdc_write_flush(); }
    }

    if (dbg_seq == last) return;
    last = dbg_seq;
    char b[224];
    int n = snprintf(b, sizeof b,
        "[host] mount=%d dev=%u inst=%u itf_proto=%u hid_proto=%u(0=boot,1=report) "
        "layouts=%u rid0=0x%02X fmt0=%d umount=%lu err=%lu ign=%lu rep=%lu "
        "mod=0x%02X k=%02X %02X %02X\r\n",
        dbg.mounted, dbg.dev, dbg.inst, dbg.proto, dbg.hidproto,
        dbg.layouts, dbg.rid0, dbg.fmt0,
        (unsigned long)dbg.umount_cnt, (unsigned long)dbg.fail_cnt,
        (unsigned long)dbg.ignored_cnt,
        (unsigned long)dbg.rep_cnt, dbg.mod, dbg.k0, dbg.k1, dbg.k2);
    if (n > 0) { tud_cdc_write(b, (uint32_t)n); tud_cdc_write_flush(); }
}
#else
#define dbg_bump()  ((void)0)
#define dbg_task()  ((void)0)
#endif

// ---- LED 状態（仕様書 11）。RGB LED ドライバは実装時確定 ----
typedef enum {
    LED_BOOT, LED_USBA_IDLE, LED_USBA_ENUM_OK, LED_HID_FOUND,
    LED_USBC_READY, LED_ERROR
} led_state_t;

static volatile led_state_t s_led = LED_BOOT;

// 公式ピンアウト確定: RGB LED = WS2812、DIN = GP16（docs/00-board-investigation.md 2.5）
#define LED_WS2812_PIN 16

static void led_init(void) {
    // TODO(spec 11): GP16 の WS2812 を PIO で駆動して 1 画素 RGB を制御。
    //   PS5 モードでは USB 動作へ影響しないよう低頻度更新にする。
    //   注意: USB-A 側 PIO USB と PIO/SM 競合しないよう PIO インスタンスを分ける。
}
static void led_set(led_state_t st) { s_led = st; }
static void led_task(void) {
    // TODO: s_led に応じて点滅/常灯（低頻度）。
}

// ============================================================
// core1: USB Host（Pico-PIO-USB / USB-A）
// ============================================================
static void core1_main(void) {
    // Pico-PIO-USB: D+ = GPIO12（公式回路図確定。docs/00-board-investigation.md）
    pio_usb_configuration_t pio_cfg = PIO_USB_DEFAULT_CONFIG;
    pio_cfg.pin_dp = PIO_USB_DP_PIN_DEFAULT;   // = 12（CMake で定義）
    tuh_configure(1, TUH_CFGID_RPI_PIO_USB_CONFIGURATION, &pio_cfg);

    // TinyUSB ホスト HID の既定は Boot protocol。Boot を素直に従う機（有線 8BitDo 等）は
    // Report ID 無し 8B Boot を送り、Report ID 付き NKRO 前提の解析と不整合になる。
    // Report protocol を強制 → 全機が記述子どおり（8BitDo は RID 0x0C NKRO）を送出（仕様書 8.2/8.3）。
    tuh_hid_set_default_protocol(HID_PROTOCOL_REPORT);

    tuh_init(1);                                // rhport1 = PIO host
    while (true) {
        tuh_task();
    }
}

// 採用した Keyboard の (dev, instance)。composite の Mouse/Vendor IF は無視するため記録。
static uint8_t s_kbd_dev = 0xFF, s_kbd_inst = 0xFF;

// LED エラーのデバウンス（仕様書 15）。一過性/非対象 report で誤点灯しないよう、
// 連続 ERROR が閾値以上 かつ 一定時間 OK 無し のときだけ ERROR 表示する。
#define LED_ERR_STREAK     16
#define LED_ERR_WINDOW_MS  750
static uint32_t s_err_streak  = 0;
static uint32_t s_last_ok_ms  = 0;

// ---- Host HID コールバック ----
void tuh_hid_mount_cb(uint8_t dev_addr, uint8_t instance,
                      uint8_t const *desc_report, uint16_t desc_len) {
    // 仕様書 8.2: Report Descriptor を走査し Keyboard レポート群（Report ID / 6KRO|NKRO）
    //   を構築。8BitDo 2.4G は Report ID 0x0C の NKRO bitmap を送出
    //   （docs/00-dongle-investigation.md）。Mouse/Vendor IF はレイアウト 0 件で無視される。
    uint8_t itf_proto = tuh_hid_interface_protocol(dev_addr, instance);
    bool ok = hostparse_derive_layouts(desc_report, desc_len, itf_proto);
    if (ok) {
        led_set(LED_HID_FOUND);
        s_kbd_dev = dev_addr; s_kbd_inst = instance;   // この IF を Keyboard として採用
        hostparse_reset();
        // 既定 Boot を上書きし Report protocol を明示要求（記述子どおりの送出にさせる）
        tuh_hid_set_protocol(dev_addr, instance, HID_PROTOCOL_REPORT);
    }
#if BRIDGE_DEBUG
    uint8_t cnt = 0, rid0 = 0; int fmt0 = 0;
    hostparse_debug_info(&cnt, &rid0, &fmt0);
    dbg.mounted = true; dbg.dev = dev_addr; dbg.inst = instance;
    dbg.proto = itf_proto; dbg.hidproto = tuh_hid_get_protocol(dev_addr, instance);
    dbg.layouts = ok ? cnt : 0;
    dbg.rid0 = rid0; dbg.fmt0 = fmt0; dbg_bump();
#endif
    tuh_hid_receive_report(dev_addr, instance); // 次レポート要求
}

void tuh_hid_umount_cb(uint8_t dev_addr, uint8_t instance) {
    if (dev_addr == s_kbd_dev && instance == s_kbd_inst) {
        hostparse_on_disconnect();              // 仕様書 15: 全リリース
        led_set(LED_USBA_IDLE);
        s_kbd_dev = s_kbd_inst = 0xFF;
#if BRIDGE_DEBUG
        dbg.mounted = false; dbg.umount_cnt++; dbg_bump();
#endif
    }
}

void tuh_hid_report_received_cb(uint8_t dev_addr, uint8_t instance,
                                uint8_t const *report, uint16_t len) {
    // 採用した Keyboard IF のみ処理。Mouse/Vendor IF の report は静かに破棄
    //   （仕様書 7.3/15: 非対象 Usage は破棄。エラー扱いにしない）。
    if (dev_addr != s_kbd_dev || instance != s_kbd_inst) {
        tuh_hid_receive_report(dev_addr, instance);
        return;
    }
    hostparse_result_t res = hostparse_feed(report, len);
    uint32_t now_ms = to_ms_since_boot(get_absolute_time());

    if (res == HOSTPARSE_OK) {
        s_err_streak = 0;
        s_last_ok_ms = now_ms;
        if (s_led == LED_ERROR) led_set(LED_HID_FOUND);   // (b) ERROR ラッチ解除
    } else if (res == HOSTPARSE_ERROR) {                   // (c) デバウンス
        s_err_streak++;
        if (s_err_streak >= LED_ERR_STREAK &&
            (now_ms - s_last_ok_ms) > LED_ERR_WINDOW_MS) {
            led_set(LED_ERROR);                            // 仕様書 15
        }
    }
    // HOSTPARSE_IGNORED: 非対象 report＝正常 → 何もしない（(d) 仕様書 7.3）
#if BRIDGE_DEBUG
    dbg.hidproto = tuh_hid_get_protocol(dev_addr, instance); // set 後の実値を反映
    if (res == HOSTPARSE_OK) {
        boot_kb_report_t r; hostparse_get_boot_report(&r);
        dbg.rep_cnt++; dbg.mod = r.modifier;
        dbg.k0 = r.keycode[0]; dbg.k1 = r.keycode[1]; dbg.k2 = r.keycode[2];
    } else if (res == HOSTPARSE_ERROR) {
        dbg.fail_cnt++;
    } else {
        dbg.ignored_cnt++;
    }
    dbg_bump();
#endif
    tuh_hid_receive_report(dev_addr, instance); // 継続ポーリング
}

// ============================================================
// core0: USB Device（USB-C ネイティブ / PS5・PC）
// ============================================================
static void send_boot_report_if_changed(void) {
    static boot_kb_report_t prev;
    boot_kb_report_t cur;
    hostparse_get_boot_report(&cur);

    if (memcmp(&prev, &cur, sizeof(cur)) == 0) return;
    if (!tud_hid_ready()) return;

    // Report ID 無し Boot Keyboard（仕様書 7 / 22.1）
    tud_hid_keyboard_report(0, cur.modifier, cur.keycode);
    prev = cur;
}

void tud_mount_cb(void)   { led_set(LED_USBC_READY); }
void tud_umount_cb(void)  { led_set(LED_USBA_IDLE); }
void tud_suspend_cb(bool remote_wakeup_en) { (void)remote_wakeup_en; }
void tud_resume_cb(void)  { led_set(LED_USBC_READY); }

// HID 出力（LED 出力レポート = Caps/Num/Scroll）。仕様書 22.1: 受理して初期版は無視。
void tud_hid_set_report_cb(uint8_t instance, uint8_t report_id,
                           hid_report_type_t report_type,
                           uint8_t const *buffer, uint16_t bufsize) {
    (void)instance; (void)report_id; (void)report_type; (void)buffer; (void)bufsize;
    // 初期版は無視（将来ホスト側 LED へ転送可）
}

uint16_t tud_hid_get_report_cb(uint8_t instance, uint8_t report_id,
                               hid_report_type_t report_type,
                               uint8_t *buffer, uint16_t reqlen) {
    (void)instance; (void)report_id; (void)report_type; (void)buffer; (void)reqlen;
    return 0;
}

// ============================================================
// 起動処理（仕様書 14.2）
// ============================================================
int main(void) {
    // 1. クロック初期化: 240MHz を USB スタックより前に確定（仕様書 4.3 / 14.2）
    //    Pico-PIO-USB は sys クロックが 48MHz 整数分周である必要があり 240MHz が最安定。
    set_sys_clock_khz(240000, true);

    // 2. GPIO / LED 初期化
    led_init();
    led_set(LED_BOOT);

#if BRIDGE_DEBUG
    // Debug モードのみ: ログ用 stdio（CDC は usb_descriptors 側で複合化）
    stdio_init_all();
#endif

    // 3-5. Host を core1 で起動（PIO USB はタイミング安定のため専用コア）
    multicore_reset_core1();
    multicore_launch_core1(core1_main);

    // 3. Device（USB-C ネイティブ = rhport0）初期化
    tud_init(0);
    hostparse_reset();
    led_set(LED_USBA_IDLE);

    // 7. メインループ（仕様書 14.3）
    while (true) {
        tud_task();                       // USB Device task
        send_boot_report_if_changed();    // 変換結果を PS5/PC へ
        dbg_task();                       // Debug: ホスト列挙ログ(CDC)
        led_task();                       // LED 状態更新（低頻度）
    }
}
