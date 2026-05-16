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

    tuh_init(1);                                // rhport1 = PIO host
    while (true) {
        tuh_task();
    }
}

// ---- Host HID コールバック ----
void tuh_hid_mount_cb(uint8_t dev_addr, uint8_t instance,
                      uint8_t const *desc_report, uint16_t desc_len) {
    // 仕様書 8.2: Report Descriptor を走査し Keyboard レポート群（Report ID / 6KRO|NKRO）
    //   を構築。8BitDo 2.4G は Report ID 0x0C の NKRO bitmap を送出
    //   （docs/00-dongle-investigation.md）。Mouse/Vendor IF はレイアウト 0 件で無視される。
    uint8_t itf_proto = tuh_hid_interface_protocol(dev_addr, instance);
    if (hostparse_derive_layouts(desc_report, desc_len, itf_proto)) {
        led_set(LED_HID_FOUND);
    }
    hostparse_reset();
    tuh_hid_receive_report(dev_addr, instance); // 次レポート要求
}

void tuh_hid_umount_cb(uint8_t dev_addr, uint8_t instance) {
    (void)dev_addr; (void)instance;
    hostparse_on_disconnect();                  // 仕様書 15: 全リリース
    led_set(LED_USBA_IDLE);
}

void tuh_hid_report_received_cb(uint8_t dev_addr, uint8_t instance,
                                uint8_t const *report, uint16_t len) {
    if (!hostparse_feed(report, len)) {
        led_set(LED_ERROR);                     // 仕様書 15
    }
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
        led_task();                       // LED 状態更新（低頻度）
    }
}
