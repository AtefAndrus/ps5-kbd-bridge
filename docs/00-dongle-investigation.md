# 00 — 8BitDo 2.4GHz ドングル HID 実測記録（仕様書 0.1 / 8 / 22.3）

> **状態: 確定（2026-05-16 実測）。** 8BitDo ドングルを PC 直挿し → usbipd → WSL で
> Report Descriptor（debugfs rdesc）＋実レポート（usbhid-dump stream）を取得・解析済み。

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

## 確定事項（仕様書 0.1）

| 項目 | 値 |
|---|---|
| VID:PID / Product | `2dc8:5201` / "8BitDo 8BitDo Retro Keyboard Receiver" |
| HID Interface 構成 | **composite 3 IF**: IF0=Mouse(Boot/Proto2,1EP)、IF1=Vendor(SubClass0,2EP,rdesc82B)、**IF2=Keyboard(Boot Interface Subclass/Proto1,1EP,rdesc245B)** |
| Report ID prefix | **あり**。IF2 は複数 Report ID を持つ multi-report 構造 |
| IF2 の Report ID 一覧 | 1=6KRO(boot互換), 2=Consumer, 6=System, **0x0C=NKRO bitmap**, 0x0A=NKRO bitmap, 0x11=Consumer/Vendor |
| **2.4G モードで実際に送出される report** | **Report ID `0x0C`（NKRO bitmap）のみ**（60 レコード全て先頭 `0C`。Report protocol 既定）|
| 入力形式 | **NKRO ビットマップ**（仕様書 8.3 → NKRO 解析は **初期版必須**）|
| Report ID 0x0C の構造 | `[0]=0x0C` `[1]=modifier(E0..E7)` `[2..16]=15B/120bit NKRO bitmap (Usage 0..0x77)`、計 17B |
| 修飾キーバイト | report 先頭から offset 1（Report ID 直後の 1 バイト）。実証: `0C 01 00…`=LCtrl, `0C 03 00…`=LCtrl+LShift |
| ビットマップ | Usage code = (bitmap内バイト index)*8 + bit(LSB=bit0)。bit セット=該当 Usage 押下 |
| ステッピング/基板 | RP2350 A2、R13 問題は `00-board-investigation.md` 参照 |

補足: IF2 が **Boot Interface Subclass** のため、ホスト側 `SET_PROTOCOL(Boot)` で
8 バイト boot report（Report ID 無し）へ切替できる可能性がある（実装単純化の最適化候補）。
ただし 2.4G 既定は NKRO(0x0C) 送出のため、初期版は **NKRO bitmap 解析を確定実装**し、
boot protocol 最適化は実機検証課題とする。

## host_parser へのマッピング（確定）

`hostparse_feed()` は Report ID を 1 バイト剥がして渡す。剥離後バッファ基準で:

```c
layout.has_report_id      = true;
layout.keyboard_report_id = 0x0C;
layout.format             = INPUT_FMT_NKRO_BITMAP;
layout.modifier_offset    = 0;   // 剥離後先頭 = modifier
layout.nkro_bitmap_offset = 1;   // modifier の次
layout.nkro_bitmap_bytes  = 15;  // 120bit
```

（汎用有線キーボード=6KRO/boot は `INPUT_FMT_BOOT_6KRO` 経路で処理。`tuh_hid_mount_cb`
の `hostparse_derive_layout()` が Report Descriptor を走査して 6KRO/NKRO と Report ID を判定する。）

## 結論

- [x] **NKRO ビットマップ確認** → `feed_nkro_bitmap()` を初期版で実装必須（仕様書 8.3）。実装済み。
- [ ] 6KRO 繰延べは該当せず（NKRO 機）。
- [x] **実機検証済み（2026-05-16, R13除去後）**: `mount=1 inst=2 proto=1 layouts=3`、
  NKRO(0x0C) を Boot へ変換し `mod`/`k` が打鍵に追従。composite の Mouse/Vendor IF は
  Keyboard instance 限定処理で無視（`fail` 誤計上を排除する修正を実装）。

## 有線 8BitDo（2dc8:5200）と Report protocol 強制（2026-05-17）

- 有線 8BitDo Retro Keyboard 本体（`2dc8:5200`、ドングルは `2dc8:5201`）の
  Keyboard IF Report Descriptor / wire レポートは**ドングルと同一**（RID 0x0C NKRO 17B）。
- 当初ブリッジ経由で有線のみ全 `fail`・`rep=0`。原因は **TinyUSB ホスト HID 既定が Boot
  protocol** で、有線機がそれに従い Report ID 無し 8B Boot を送出 → RID 付き NKRO 前提の
  解析と不整合（ドングルは Boot 指定を無視し NKRO 送出のため動いていた）。
- 対策: `tuh_hid_set_default_protocol(HID_PROTOCOL_REPORT)` ＋ mount 時
  `tuh_hid_set_protocol(REPORT)`。→ 有線機も記述子どおり RID 0x0C NKRO を送出。
- 実機確認: `mount=1 inst=1 itf_proto=1 hid_proto=1(report) layouts=3`、
  `rep` 連続増加、`k=04 07 09`(a/d/f)・`mod=0x01`(LCtrl) 等が打鍵追従。
  **ドングル/有線とも NKRO で動作（per-device 切替不要）**。
- 残ノイズ: 起動直後 `fail` が一定数（protocol 交渉成立前の Boot 取りこぼし）で停止、
  `umount` 1 回（列挙整定の一過性）。以後安定。LED/fail の過渡抑制は任意改善。

## IF2 Report Descriptor デコード（debugfs rdesc 1 行目より）

- RID 1 : 標準 6KRO（8mod bit + 1 reserved + 5LED + 6×8bit key array, Usage 0..0xF1）
- RID 2 : Consumer Control（16bit usage 0x01..0x38C）
- RID 6 : System Control（Power/Sleep/WakeUp）
- RID 0x0C: **NKRO**（8 modifier bit + 120 bit bitmap, Usage 0..0x77）← 2.4G 実送出
- RID 0x0A: NKRO（0x0C と同型）
- RID 0x11: Consumer + Vendor(0xFF00) ボタン

raw rdesc / stream の全文は `/tmp/kernel-debug_01.txt` / `/tmp/usbdump_01.txt`（巨大）。
代表サンプル: 無入力=`0C 00 …00`、LCtrl=`0C 01 00…`、LCtrl+LShift=`0C 03 00…`、
キー=`0C 00 00 00 08 00…`（bitmapバイト2 bit3 → Usage 0x13)。
