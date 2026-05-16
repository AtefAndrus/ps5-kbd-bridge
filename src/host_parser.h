// 入力 HID 解析（USB-A / 8BitDo ドングル → Boot Keyboard 化）
// 仕様書 7 / 8 / 15。実装方針の最終確定は Phase 0 実測（docs/00-dongle-investigation.md）に依存。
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

// 入力レポート形式（Phase 0 実測で確定）
typedef enum {
    INPUT_FMT_UNKNOWN = 0,
    INPUT_FMT_BOOT_6KRO,      // Boot 互換キーコード配列（仕様書 8.3）
    INPUT_FMT_NKRO_BITMAP,    // NKRO ビットマップ（実測で NKRO の場合に初期必須）
} input_format_t;

// マウント済み HID の解析メタ情報（Report Descriptor 解析結果）
typedef struct {
    bool      has_report_id;     // 先頭 Report ID prefix を持つか（仕様書 8.2）
    uint8_t   keyboard_report_id;// Keyboard Usage を含むレポートの Report ID（0 = なし）
    input_format_t format;       // 6KRO / NKRO ビットマップ
    uint8_t   nkro_bitmap_offset;// NKRO 時: ビットマップ先頭バイトオフセット
    uint8_t   nkro_bitmap_bytes; // NKRO 時: ビットマップ長
    uint8_t   modifier_offset;   // 修飾キーバイトのオフセット
} host_kb_layout_t;

// レイアウト確定（tuh_hid_mount 時に Report Descriptor から構築）
void hostparse_set_layout(const host_kb_layout_t *layout);

// 受信レポートを投入。Report ID prefix を解釈し、Keyboard Usage のみ抽出（仕様書 8.2）。
// 成功時 true。対象外レポート/解釈不能は false（仕様書 15: LED エラー側で扱う）。
bool hostparse_feed(const uint8_t *data, uint16_t len);

// 現在の合成 Boot Keyboard レポートを取得（6 キー超過は先着保持・新規破棄: 仕様書 7.2）
void hostparse_get_boot_report(boot_kb_report_t *out);

// 切断時: 全キーリリース（仕様書 15。押しっぱなし防止）
void hostparse_on_disconnect(void);

// 状態リセット
void hostparse_reset(void);

#endif // HOST_PARSER_H_
