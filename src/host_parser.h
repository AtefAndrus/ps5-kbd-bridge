// 入力 HID 解析（USB-A / 8BitDo ドングル等 → Boot Keyboard 化）
// 仕様書 7 / 8 / 15。実測（docs/00-dongle-investigation.md）に基づく確定実装。
//
// 方針（仕様書 8.2）: Report Descriptor を走査し、Keyboard Usage を含む各レポートの
//   Report ID と形式（6KRO 配列 / NKRO ビットマップ）を列挙して保持。受信時は先頭の
//   Report ID で該当レイアウトへディスパッチし、対象外（マウス等）は破棄する。
#ifndef HOST_PARSER_H_
#define HOST_PARSER_H_

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

// PS5 へ送る 8 バイト Boot Keyboard レポート（仕様書 7）
typedef struct __attribute__((packed)) {
    uint8_t modifier;     // 仕様書 7.1
    uint8_t reserved;     // 常に 0
    uint8_t keycode[6];   // 6KRO（仕様書 7.2）
} boot_kb_report_t;

typedef enum {
    INPUT_FMT_BOOT_6KRO = 1,  // Boot 互換キーコード配列（Size8 ×N）
    INPUT_FMT_NKRO_BITMAP,    // NKRO ビットマップ（Size1 ×多数, Usage=bit index）
} input_format_t;

// Keyboard Usage を含む 1 レポートのレイアウト。offset は「Report ID を剥がした後」基準。
typedef struct {
    bool           valid;
    uint8_t        report_id;      // 0 = Report ID prefix なし
    input_format_t format;
    uint8_t        modifier_offset;// 修飾キーバイトの位置
    uint8_t        key_offset;     // 6KRO: 先頭キーバイト / NKRO: ビットマップ先頭
    uint8_t        key_len;        // 6KRO: 最大キー数 / NKRO: ビットマップ長(byte)
} kb_report_layout_t;

#define HOSTPARSE_MAX_LAYOUTS 8

// Report Descriptor を走査して Keyboard レポートのレイアウト群を構築（仕様書 8.2）。
// itf_protocol: HID interface protocol（1=Keyboard）。1 つも取れない場合のフォールバック判定に使用。
// 1 つ以上構築できれば true。
bool hostparse_derive_layouts(const uint8_t *desc_report, uint16_t desc_len,
                              uint8_t itf_protocol);

// hostparse_feed の結果（仕様書 7.3 / 15）
//   OK      : Keyboard レポートを解析し合成レポート更新
//   IGNORED : 非対象 report（Mouse/Consumer/System 等の別 Report ID）→ 破棄＝正常。エラーにしない
//   ERROR   : Keyboard の Report ID だが構造が不正（長さ不足等）＝真の解釈不能
typedef enum {
    HOSTPARSE_OK = 0,
    HOSTPARSE_IGNORED,
    HOSTPARSE_ERROR,
} hostparse_result_t;

// 受信レポートを投入。先頭 Report ID を解釈し該当レイアウトへ振り分け（仕様書 8.2）。
hostparse_result_t hostparse_feed(const uint8_t *data, uint16_t len);

// 現在の合成 Boot Keyboard レポートを取得（6 キー超過は先着保持・新規破棄: 仕様書 7.2）
void hostparse_get_boot_report(boot_kb_report_t *out);

// 切断時: 全キーリリース（仕様書 15。押しっぱなし防止）
void hostparse_on_disconnect(void);

// 状態リセット（レイアウトは保持）
void hostparse_reset(void);

// デバッグ用: 現在のレイアウト概要（先頭エントリの Report ID / 形式）
void hostparse_debug_info(uint8_t *count, uint8_t *rid0, int *fmt0);

#endif // HOST_PARSER_H_
