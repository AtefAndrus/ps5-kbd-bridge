# 02 — 開発ログ（経緯・実験記録）

着手から現在までの時系列ナラティブ。判断・実験・根拠・つまずきを残す。細部の数値・raw は `00-board-investigation.md` / `00-dongle-investigation.md` / `01-pinned-versions.md`、設計の確定文言は仕様書を参照。

---

## 2026-05-16 — 着手と仕様検証（commit `5423ace`）

### 出発点

リポジトリは空（コミット無し）、`ps5_hid_keyboard_bridge_spec_v0.2.md` のみ。ユーザー要望は「初期セットアップ」→ 途中で再定義され「**まず仕様書の内容が正しいか調査/検証**」「WSL2+Windows でのデバッグ手段確定」「ツールは mise 管理」「Git はローカル初回コミットのみ」。実機 RP2350-USB-A は手元にあり。

### 環境調査

- ホスト: cmake/ninja/git あり、ARM ツールチェーン・Pico SDK・picotool 無し。
- `mise` あり。registry に cmake / ninja / gcc-arm-none-eabi。picotool は無し。
- WSL カーネルが `…usbMassStrageSupported-WSL2+`（カスタム、USB mass storage passthrough 対応の命名）、`usbip` クライアント有り。Windows 側 `usbipd-win 4.3.0`。

### 仕様書 v0.2 の一次情報照合（要点）

- **240MHz / PIO クロック**: 妥当。Pico-PIO-USB は sys クロックが 48MHz の整数分周である必要。240MHz=48×5 で最安定、デフォルト 150MHz は不適。→ v0.3 で表現精緻化。
- **Report ID 必須化**: 妥当。むしろ強化が必要だった（後述、実機は multi-report-ID）。
- **ツールチェーン固定**: 妥当（`gcc-arm 12.2.Rel1` に SDK ビルド不具合報告。13/14 系へ）。
- **重大訂正**: 仕様 13.1「基板が D+/D- 終端を吸収する見込み」は **誤り**。 Waveshare 公式回路図で、USB-A コネクタ D+ に device 用 1.5KΩ プルアップ **R13** が実装、D- 側 R10 は **NC**。素のままでは USB ホスト不動作。第一者レポート（qsantos, 2025-11）とも一致。E9 erratum とは別問題。→ 仕様 v0.3 で 13.2 新設・撤回。
- **ステッピング実態**: A2 が長期流通、A4 は 2025/07 以降。手元個体は要確認。

### スキャフォールドとビルド検証

- mise（`cmake 3.31.12`/`ninja 1.13.2`/`gcc-arm-none-eabi 14.2.Rel1`）導入。
- 依存は **CMake FetchContent で tag ピン**（submodule 不使用）。Pico SDK 2.1.1 / Pico-PIO-USB 0.7.2 / TinyUSB は SDK 同梱。
- 統合上のつまずき（重要、`01-pinned-versions.md` にも記載）:
  - Pico-PIO-USB の CMake は `pico_generate_pio_header` を使うため `pico_sdk_init()` **後**に `add_subdirectory`（FetchContent は取得のみ）。
  - `PICO_PIO_USB_PATH` を init 前に設定、`tinyusb_host` INTERFACE に `pico_pio_usb`。
  - `tinyusb_board`（サンプル BSP）はリンク不可（`BOARD_TUH_RHPORT` 未定義）。自前 init。
  - 旧 SDK で要との報告があった `hcd_pio_usb.c` の `return` 除去は **2.1.1 では不要**。
- 結果: RP2350 ARM-S 用 `ps5_kbd_bridge.uf2`（family `0xe48bff57`）生成成功。
- 仕様書を版非依存名 `ps5_hid_keyboard_bridge_spec.md` に改名し **v0.3** へ in-place 改訂。

---

## 2026-05-16 — Phase 0: 8BitDo ドングル実測（commit `e5c37e1`）

ドングルを PC 直結 → usbipd → WSL でダンプ。

- `2dc8:5201` "8BitDo Retro Keyboard Receiver"、**composite 3 IF** （IF0 Mouse / IF1 Vendor / IF2 Keyboard, Boot Interface Subclass）。
- Keyboard IF は multi-report-ID（RID 1=6KRO / 2=Consumer / 6=System / **0x0C・0x0A=NKRO 120bit** / 0x11=Consumer+Vendor）。
- **2.4G で実送出されるのは Report ID `0x0C` の NKRO bitmap のみ**: `[0]=0x0C [1]=modifier(E0..E7) [2..16]=15B/120bit bitmap`。実証: 単独修飾で `0C 01..`(LCtrl)/`0C 03..`(LCtrl+LShift)。
- 仕様 8.3 より NKRO bitmap 解析を初期実装必須と確定。
- `host_parser`: Report Descriptor を走査して 6KRO/NKRO レイアウトを列挙し、受信 Report ID でディスパッチ。NKRO デコード＋先着 6 キー保持（仕様 7.2）。 composite の IF 順不定対策で derive を非破壊化。

---

## 2026-05-16 — Debug ログ基盤（commit `dd2e7f6`, `9d27fef`, `d0eb40d`）

R13 除去の前後比較を可視化するため Debug ビルドに CDC ログを実装。

- core1(host) は volatile へ記録、core0(device) の `dbg_task()` が CDC 出力（USB stack を跨いだ tud 呼び出しを回避）。
- 起動バナー＋2 秒ハートビートを追加（無反応が R13 か CDC 不通かの曖昧さ排除）。
- **重要なバグと修正**: `-DBRIDGE_DEBUG=1` は CMake キャッシュ変数で、 `#if BRIDGE_DEBUG` に届いておらず **Debug ビルドにも CDC が一切入っていなかった** （PS5/Debug UF2 が同一サイズだったのが傍証）。`option()` + `target_compile_definitions` でコンパイラ定義へ伝播して解決。

---

## 2026-05-16 — R13 除去の前後実測（commit `f379c32`, `95e5d5b`）

- テスター: 実機 USB-A D+↔3V3 ≈ **1.5KΩ** → R13 実装ありを確認。
- ステッピング: チップ刻印 `RP2350A0A2` → **A2**（E9 未修正）。RGB は **WS2812/GP16**。
- **除去前**（非破壊・Debug+CDC）: USB-A に有線 USB キーボードを挿しても `host_mounted=0`、`[host] mount` 出ず → ホスト不動作を実機再現。
- ユーザーが R13 を desolder（D+↔3V3 が開放になったことをテスターで確認）。
- **除去後**: 8BitDo ドングルを USB-A 接続で `mount=1 inst=2 proto=1 layouts=3`、`rep` 連続増加、 `mod=0x02`(Shift)/`0x03`(Ctrl+Shift)、`k=07 09 0A`(d/f/g) 等を確認。
- 結論: **R13 が原因で確定。除去で USB ホスト復活**。同時に 240MHz/PIO/配線/ NKRO 解析の健全性も裏付け。
- 併せて composite の Mouse/Vendor IF を Keyboard instance 限定処理にし、非対象 report の誤計上を排除。

---

## 2026-05-17 — 有線 8BitDo の不動作と根治（commit `1815490`, `fb9d36f`）

### 症状

「ドングルだと動くが、有線（8BitDo 本体を USB-C 直結）だと打てない」。ブリッジ Debug ログ: `mount=1` だが `rep=0`・`fail` 爆増・`umount=1`。

### 切り分け

- 当初 Low-Speed 終端不足を仮説 → **棄却**（有線機は `mount=1`＝列挙はできている）。
- 有線 8BitDo（`2dc8:5200` "8BitDo Retro Keyboard"）を PC 直結し sysfs `report_descriptor`（root 不要）と usbhid-dump stream を取得。
- 記述子・wire レポートとも **ドングルと同形式**（RID 0x0C NKRO）。解析器は本来対応可。

### 根本原因

**TinyUSB ホスト HID の既定は Boot protocol**。
- ドングルは非準拠で Boot 指定を無視し RID 0x0C NKRO を送出 → だから動いていた。
- 有線 8BitDo は Boot に素直に従い、**Report ID 無し 8B Boot** を送出 → RID 付き NKRO 前提の解析と不整合で全 fail。

### 対策

`tuh_hid_set_default_protocol(HID_PROTOCOL_REPORT)` ＋ mount 時 `tuh_hid_set_protocol(REPORT)` で **Report protocol を明示強制**。実機: 有線機が `hid_proto=1(report)`、RID 0x0C NKRO を送出、`rep` 連続増加・打鍵追従。**ドングル/有線とも NKRO 経路で動作（per-device 切替不要）**。仕様書を **v0.4** へ（改訂履歴・リスク表・§25 に根拠追記）。

---

## 2026-05-17 — LED エラーロジック修正 (b)(c)(d)（commit `1debf8b`）

物理 LED（WS2812/GP16）は未実装だが、状態ロジックに設計上の問題があった（一度の失敗で ERROR 永久ラッチ／非対象 report も誤エラー化）。

- (d) `hostparse_feed` を三値化: `OK` / `IGNORED`(非対象＝正常, 仕様 7.3) / `ERROR`(Keyboard RID だが構造不正のみ, 仕様 15)。
- (b) 成功 report で ERROR ラッチ解除。
- (c) デバウンス: 連続 ERROR ≥16 かつ 750ms OK 無しのときだけ ERROR。
- 効果: 起動時 protocol 交渉の過渡は `ign` に分類され、誤エラーが消える。

---

## 2026-05-17 — PC / PS5 エンドツーエンド検証（T1・T2 完了）

ユーザーが現行 PS5 ファーム（コード変更なし、`1debf8b` 時点のビルド）で実機検証を実施し、いずれも良好と確認。

- **T1 PC エンドツーエンド**: USB-C を PC 接続し汎用 USB キーボードとして認識。8BitDo（ドングル/有線）からエディタへ実打鍵できることを確認。→ 合格（ユーザー確認）。
- **T2 PS5 実機**: PS5 接続でキーボード認識・テキスト入力。→ 合格（ユーザー確認）。
- ※ 本記録は実測ログ採取ではなくユーザーの実機確認による受け入れ。詳細キャプチャは未採取。
- 含意: 仕様書 20「完成条件」のうち 1–3 は R13/ホスト/ビルドで既達、4–9 を T1/T2 が充足。**v1.0 完成条件を満たす**（T3–T7 は v1.0 後の品質・運用項目）。

---

## 現在のステータス

- 入力経路（R13 除去後）はドングル/有線とも実機検証済み（NKRO→6 キー Boot）。
- PC / PS5 エンドツーエンドもユーザー実機確認により合格（T1/T2 完了、v1.0 完成条件充足）。
- ビルド（PS5/Debug）OK。仕様書 v0.4。Git はローカルコミットのみ（リモート無し）。
- ドキュメント整理: 仕様書をルートから `docs/SPEC.md` へ移動・短名化（2026-05-17、内容変更なし）。

### 残タスク

未了タスクは [`03-remaining-work.md`](./03-remaining-work.md)（SSoT）で管理する。本ログには重複させない。完了タスクはここに日付・commit と共に経緯を追記してから SSoT 表から除く。

---

## 教訓（次に同種をやる人へ）

- この基板は USB ホスト用途では **R13 除去が前提**。回路図とテスターで必ず確認。
- 設計判断は推測でなく実機ダンプで確定する（Report ID/形式/protocol）。
- TinyUSB ホストの HID 既定は **Boot**。NKRO 等を使うなら Report protocol を明示。
- Pico SDK + Pico-PIO-USB の FetchContent は **init 後 add_subdirectory** が要点。
- `-D` の CMake 変数はコンパイラ定義に**自動では届かない**。`target_compile_definitions`。
- WSL の CDC は DTR を上げないと TinyUSB が送出しない（pyserial `dtr=True`/screen）。
