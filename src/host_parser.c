// host_parser 実装（実測確定: docs/00-dongle-investigation.md）
//
// 8BitDo 2.4G ドングルは IF2(Keyboard) に複数 Report ID を持ち、2.4G では
// Report ID 0x0C の NKRO ビットマップを送出（仕様書 8.3 → NKRO 解析を初期実装必須）。
// Report Descriptor から 6KRO/NKRO 各レイアウトを列挙し、受信 Report ID で振り分ける。
#include "host_parser.h"
#include <string.h>

static kb_report_layout_t s_layouts[HOSTPARSE_MAX_LAYOUTS];
static uint8_t            s_layout_count;
static bool               s_has_report_id;     // descriptor が Report ID を宣言したか
static boot_kb_report_t   s_report;            // 合成中の Boot レポート（先着 6 キー保持）

// ---------------- 状態管理 ----------------
void hostparse_reset(void) {
    memset(&s_report, 0, sizeof(s_report));
}

void hostparse_on_disconnect(void) {
    memset(&s_report, 0, sizeof(s_report)); // 仕様書 15: 全リリース
}

// ---------------- Report Descriptor 走査（仕様書 8.2） ----------------
// 短項目のみ対応（対象機器の descriptor は短項目のみ）。Keyboard Usage を含む
// Input レポートを列挙し、modifier 位置とキー領域（6KRO 配列 / NKRO ビットマップ）を確定。
bool hostparse_derive_layouts(const uint8_t *d, uint16_t len, uint8_t itf_protocol) {
    // composite デバイスでは本コールバックが IF ごとに呼ばれ順序不定。Keyboard を
    // 取れた時のみ確定し、Mouse/Vendor IF の呼び出しで既存レイアウトを壊さない（非破壊）。
    kb_report_layout_t tmp[HOSTPARSE_MAX_LAYOUTS];
    uint8_t tmp_count   = 0;
    bool    tmp_has_rid = false;
    memset(tmp, 0, sizeof(tmp));

    uint16_t usage_page = 0;
    uint16_t report_id  = 0;
    uint16_t rep_size = 0, rep_count = 0;
    uint16_t usage_min = 0, usage_max = 0;
    bool     in_kbd_app = false;          // Keyboard Application Collection 内か
    uint16_t input_bit  = 0;              // 現 report 内の Input ビット位置
    uint16_t last_rid_for_bit = 0xFFFF;   // bit 位置リセット判定用

    kb_report_layout_t *cur = NULL;       // 現 report のレイアウト（modifier 確定後に確保）

    uint16_t i = 0;
    while (i < len) {
        uint8_t b = d[i++];
        if (b == 0xFE) break;             // 長項目は非対応（出現しない想定）
        uint8_t bSize = b & 0x03; if (bSize == 3) bSize = 4;
        uint8_t bType = (b >> 2) & 0x03;
        uint8_t bTag  = (b >> 4) & 0x0F;
        uint32_t v = 0;
        for (uint8_t k = 0; k < bSize && i < len; k++) v |= (uint32_t)d[i++] << (8 * k);

        if (bType == 1) {                 // Global
            switch (bTag) {
                case 0x0: usage_page = (uint16_t)v; break;          // Usage Page
                case 0x7: rep_size  = (uint16_t)v; break;            // Report Size
                case 0x8: report_id = (uint16_t)v; tmp_has_rid = true; break; // Report ID
                case 0x9: rep_count = (uint16_t)v; break;            // Report Count
                default: break;
            }
        } else if (bType == 2) {          // Local
            switch (bTag) {
                case 0x1: usage_min = (uint16_t)v; break;            // Usage Minimum
                case 0x2: usage_max = (uint16_t)v; break;            // Usage Maximum
                default: break;
            }
        } else if (bType == 0) {          // Main
            if (bTag == 0xA) {            // Collection
                if (usage_page == 0x01 /*Generic Desktop*/ && v == 0x01 /*Application*/)
                    in_kbd_app = true;    // Keyboard/Keypad は usage 0x06 を直前に持つが簡略化
            } else if (bTag == 0xC) {     // End Collection
                in_kbd_app = false;
                cur = NULL;
            } else if (bTag == 0x8) {     // Input
                // report 切替で Input ビット位置をリセット
                if (last_rid_for_bit != report_id) { input_bit = 0; last_rid_for_bit = report_id; }
                bool is_const = (v & 0x01);
                bool is_var   = (v & 0x02);

                if (in_kbd_app && usage_page == 0x07 /*Keyboard*/ && !is_const) {
                    if (is_var && usage_min == 0xE0 && usage_max == 0xE7) {
                        // 修飾キー領域 → このレポートのレイアウトを確保
                        if (tmp_count < HOSTPARSE_MAX_LAYOUTS) {
                            cur = &tmp[tmp_count++];
                            cur->valid           = true;
                            cur->report_id       = (uint8_t)report_id;
                            cur->modifier_offset = (uint8_t)(input_bit / 8);
                            cur->format          = INPUT_FMT_BOOT_6KRO; // 暫定
                            cur->key_offset      = 0;
                            cur->key_len         = 0;
                        }
                    } else if (cur && !is_var && rep_size == 8) {
                        // 6KRO: Size8 のキーコード配列
                        cur->format     = INPUT_FMT_BOOT_6KRO;
                        cur->key_offset = (uint8_t)(input_bit / 8);
                        cur->key_len    = (uint8_t)rep_count;
                    } else if (cur && is_var && rep_size == 1 && rep_count >= 0x20) {
                        // NKRO: Size1 の大規模ビットマップ
                        cur->format     = INPUT_FMT_NKRO_BITMAP;
                        cur->key_offset = (uint8_t)(input_bit / 8);
                        cur->key_len    = (uint8_t)(rep_count / 8);
                    }
                }
                input_bit += (uint32_t)rep_size * rep_count;
            } else if (bTag == 0x9 || bTag == 0xB) { // Output / Feature は Input 位置に影響しない
                // no-op
            }
            usage_min = usage_max = 0;    // Local はメイン項目で消費
        }
    }

    // フォールバック: 何も取れず IF が Keyboard なら標準 Boot(8B, Report ID なし) を仮定
    if (tmp_count == 0 && itf_protocol == 1 /*Keyboard*/) {
        tmp_has_rid = false;
        tmp[0] = (kb_report_layout_t){ .valid = true, .report_id = 0,
            .format = INPUT_FMT_BOOT_6KRO, .modifier_offset = 0,
            .key_offset = 2, .key_len = 6 };
        tmp_count = 1;
    }

    if (tmp_count == 0) return false;     // 非 Keyboard IF → 既存レイアウトを壊さず無視

    memcpy(s_layouts, tmp, sizeof(s_layouts));
    s_layout_count  = tmp_count;
    s_has_report_id = tmp_has_rid;
    return true;
}

// ---------------- 先着 6 キー合成（仕様書 7.2） ----------------
// 既存スロットのうち押下継続中は維持し、空きへ新規を昇順で詰める。超過新規は破棄。
static void compose(uint8_t modifier, const uint8_t *usages, uint8_t n_usages) {
    uint8_t next[6] = {0};

    // 1) 継続キーを元スロット位置で維持
    for (int s = 0; s < 6; s++) {
        uint8_t kc = s_report.keycode[s];
        if (kc == 0) continue;
        for (uint8_t u = 0; u < n_usages; u++) {
            if (usages[u] == kc) { next[s] = kc; break; }
        }
    }
    // 2) 新規キーを空きスロットへ昇順で（usages は昇順前提）
    for (uint8_t u = 0; u < n_usages; u++) {
        uint8_t kc = usages[u];
        bool already = false;
        for (int s = 0; s < 6; s++) if (next[s] == kc) { already = true; break; }
        if (already) continue;
        for (int s = 0; s < 6; s++) {
            if (next[s] == 0) { next[s] = kc; break; } // 空き無しなら破棄
        }
    }
    s_report.modifier = modifier;
    s_report.reserved = 0;
    memcpy(s_report.keycode, next, 6);
}

// ---------------- 受信処理 ----------------
hostparse_result_t hostparse_feed(const uint8_t *data, uint16_t len) {
    if (!data || len == 0) return HOSTPARSE_IGNORED;   // 中身なし＝無視（正常）

    const uint8_t *p = data;
    uint16_t       n = len;
    uint8_t        rid = 0;

    if (s_has_report_id) {
        if (len < 1) return HOSTPARSE_IGNORED;
        rid = data[0];
        p = data + 1;
        n = (uint16_t)(len - 1);
    }

    const kb_report_layout_t *L = NULL;
    for (uint8_t k = 0; k < s_layout_count; k++) {
        if (s_layouts[k].valid && s_layouts[k].report_id == rid) { L = &s_layouts[k]; break; }
    }
    // 非対象 Report ID（Mouse/Consumer/System 等、または Boot 過渡で剥がした先頭が
    // Report ID でない）→ 破棄＝正常（仕様書 7.3）。エラーにしない。
    if (!L) return HOSTPARSE_IGNORED;

    // ここからは「Keyboard の Report ID」。構造不正は真の解釈不能（仕様書 15）。
    if (n < (uint16_t)(L->key_offset + L->key_len)) return HOSTPARSE_ERROR;
    if (L->modifier_offset >= n)                     return HOSTPARSE_ERROR;

    uint8_t usages[64];
    uint8_t cnt = 0;

    if (L->format == INPUT_FMT_BOOT_6KRO) {
        for (uint8_t j = 0; j < L->key_len && cnt < sizeof(usages); j++) {
            uint8_t kc = p[L->key_offset + j];
            if (kc > 3) usages[cnt++] = kc;            // 0..3 は None/ErrorRollOver 等
        }
    } else { // INPUT_FMT_NKRO_BITMAP（昇順で usage を収集）
        for (uint8_t by = 0; by < L->key_len; by++) {
            uint8_t bits = p[L->key_offset + by];
            while (bits) {
                uint8_t bit = (uint8_t)__builtin_ctz(bits);
                uint16_t usage = (uint16_t)by * 8u + bit;
                if (usage > 3 && cnt < sizeof(usages)) usages[cnt++] = (uint8_t)usage;
                bits &= (uint8_t)(bits - 1);
            }
        }
    }

    compose(p[L->modifier_offset], usages, cnt);
    return HOSTPARSE_OK;
}

void hostparse_get_boot_report(boot_kb_report_t *out) {
    if (out) *out = s_report;
}

void hostparse_debug_info(uint8_t *count, uint8_t *rid0, int *fmt0) {
    if (count) *count = s_layout_count;
    if (rid0)  *rid0  = s_layout_count ? s_layouts[0].report_id : 0;
    if (fmt0)  *fmt0  = s_layout_count ? (int)s_layouts[0].format : 0;
}
