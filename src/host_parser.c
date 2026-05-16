// host_parser 実装スケルトン
//
// 重要: 6KRO/NKRO の最終分岐と Report ID 値は Phase 0 実測で確定する。
//   - 実測で 6KRO → NKRO ビットマップ解析は後続版へ繰延べ可（仕様書 8.3）
//   - 実測で NKRO ビットマップ → 本ファイルの NKRO パスを初期版で実装必須（仕様書 8.3）
// 現状は Boot/6KRO パスを実装し、NKRO パスは TODO スタブ。
#include "host_parser.h"
#include <string.h>

static host_kb_layout_t s_layout;
static boot_kb_report_t s_report;   // 現在保持中の合成レポート（先着 6 キー）

void hostparse_set_layout(const host_kb_layout_t *layout) {
    if (layout) s_layout = *layout;
}

void hostparse_reset(void) {
    memset(&s_report, 0, sizeof(s_report));
}

void hostparse_on_disconnect(void) {
    // 仕様書 15: 切断時は必ず全リリースを送る。ここでは合成状態を空に。
    memset(&s_report, 0, sizeof(s_report));
}

// 6KRO（Boot 互換）パス: [modifier][reserved][k0..k5]
static bool feed_boot_6kro(const uint8_t *p, uint16_t len) {
    if (len < 3) return false;
    boot_kb_report_t next;
    memset(&next, 0, sizeof(next));
    next.modifier = p[s_layout.modifier_offset];

    // 先着 6 キー維持・超過新規破棄（仕様書 7.2）。
    // 初期スケルトンは入力配列をそのまま 6 キーへ丸める単純版。
    uint8_t n = 0;
    for (uint16_t i = 2; i < len && n < 6; i++) {
        uint8_t kc = p[i];
        if (kc == 0) continue;
        next.keycode[n++] = kc;
    }
    s_report = next;
    return true;
}

// NKRO ビットマップパス: TODO(Phase 0 が NKRO と確定したら実装必須・仕様書 8.3)
static bool feed_nkro_bitmap(const uint8_t *p, uint16_t len) {
    (void)p; (void)len;
    // TODO: s_layout.nkro_bitmap_offset/bytes を使い立っているビット→HID Usage を
    //       先着 6 個まで s_report.keycode へ。modifier は s_layout.modifier_offset。
    return false;
}

bool hostparse_feed(const uint8_t *data, uint16_t len) {
    if (!data || len == 0) return false;

    const uint8_t *p = data;
    uint16_t n = len;

    // Report ID prefix の解釈（仕様書 8.2 / 8 章）。
    if (s_layout.has_report_id) {
        if (len < 1) return false;
        if (data[0] != s_layout.keyboard_report_id) {
            return false;            // 対象外レポート（マウス等）→ 破棄
        }
        p = data + 1;                // Report ID を剥がす
        n = len - 1;
    }

    switch (s_layout.format) {
        case INPUT_FMT_BOOT_6KRO:   return feed_boot_6kro(p, n);
        case INPUT_FMT_NKRO_BITMAP: return feed_nkro_bitmap(p, n);
        default:                    return false;   // 仕様書 15: 解釈不能 → LED エラー
    }
}

void hostparse_get_boot_report(boot_kb_report_t *out) {
    if (out) *out = s_report;
}
