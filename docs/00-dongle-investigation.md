# 00 — 8BitDo 2.4GHz ドングル HID 実測記録（仕様書 0.1 / 8 / 22.3）

> **状態: [USER] ダンプ待ち。** ドングルを PC へ直挿し→ usbipd→ WSL で取得後に Claude が記入。

本記録が確定するまで `src/host_parser.c` の 6KRO/NKRO 分岐と `src/main.c` の
`tuh_hid_mount_cb` レイアウト構築は暫定（`INPUT_FMT_BOOT_6KRO` 仮置き）。

## 取得手順（ファーム不要）

1. [USER] 8BitDo キーボードのモードスイッチ「2.4」、ペアリング済みを確認（仕様書 5.3）。
2. [USER] 2.4GHz ドングルを **PC（Windows）の USB へ直挿し**。
3. [USER] Windows 管理者で一度だけバインド:
   `usbipd bind --busid <BUSID>`（`usbipd list` で 8BitDo の BUSID を確認）
4. [USER/CLAUDE] WSL へアタッチ: `usbipd.exe attach --wsl --busid <BUSID>`
5. [CLAUDE] WSL で取得:
   - `lsusb -v -d <VID:PID>`
   - `sudo usbhid-dump -d <VID:PID> -e descriptor`（Report Descriptor）
   - `sudo usbhid-dump -d <VID:PID>`（実レポート、キー押下時）
   - `cat /sys/kernel/debug/hid/*<VID:PID>*/rdesc`（parsed）

## 確定すべき項目（仕様書 0.1）

| 項目 | 値 | 備考 |
|---|---|---|
| VID:PID | ____ | |
| HID Interface 数 / 構成 | ____ | composite か（仕様書 8.2）|
| Report ID prefix の有無 | ____ | 仕様書 8.2: 実測例では Report ID=1 |
| Keyboard レポートの Report ID | ____ | |
| 入力形式 | 6KRO / NKRO ビットマップ | 仕様書 8.3 の初期必須要否を決定 |
| 修飾キーバイトのオフセット | ____ | |
| NKRO 時: ビットマップ offset / 長 | ____ | |

## host_parser へのマッピング（記入後）

`host_kb_layout_t`（`src/host_parser.h`）への設定値:

```c
// 例（実測後に確定値へ）
layout.has_report_id      = ____;
layout.keyboard_report_id = ____;
layout.format             = ____;   // INPUT_FMT_BOOT_6KRO | INPUT_FMT_NKRO_BITMAP
layout.modifier_offset    = ____;
layout.nkro_bitmap_offset = ____;
layout.nkro_bitmap_bytes  = ____;
```

## 結論

- [ ] 6KRO 確認 → NKRO ビットマップ解析は後続版へ繰延べ（仕様書 8.3）
- [ ] NKRO ビットマップ確認 → `feed_nkro_bitmap()` を初期版で実装必須（仕様書 8.3）

## 生ダンプ

（取得後に貼付）
