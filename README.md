# PS5 HID Keyboard Bridge (RP2350-USB-A)

8BitDo Retro Mechanical Keyboard（2.4GHz ドングル／有線）の USB HID 入力を Waveshare RP2350-USB-A で受け、PS5 へ **単一の USB HID Boot Keyboard** として再出力するブリッジファームウェア。PS5 のテキスト・チャット入力、およびキーボード対応タイトルでの利用を目的とする。

```
[8BitDo KB] --2.4G/有線--> [8BitDo ドングル/本体]
        --USB--> [RP2350-USB-A: USB-A=PIO Host] --変換--> [USB-C=Device] --USB--> [PS5/PC]
```

- 詳細仕様: [`ps5_hid_keyboard_bridge_spec.md`](./ps5_hid_keyboard_bridge_spec.md)
- 経緯・実験記録: [`docs/`](./docs/README.md)

---

## ステータス

検証済み（実機 OK）:

| 項目 | 状態 |
|---|---|
| ビルド（PS5 / Debug） | OK（RP2350 ARM-S UF2 生成）|
| USB ホスト（要 R13 除去）| 実機 OK |
| 8BitDo 2.4G ドングル | 実機 OK（NKRO→6 キー Boot 変換・修飾キー）|
| 8BitDo 有線（本体直結）| 実機 OK（Report protocol 強制で NKRO）|
| 240MHz / PIO USB host | 実機 OK |
| PC エンドツーエンド | 実機 OK（ユーザー確認, 2026-05-17）|
| PS5 実機 | 実機 OK（ユーザー確認, 2026-05-17）|

仕様書 20 の **v1.0 完成条件は達成済み**。未了タスク（LED 実装・VID/PID 確定・ソーク 等）は [`docs/03-remaining-work.md`](./docs/03-remaining-work.md) が唯一の真実（SSoT）。本 README には複製しない。

スコープ: 2.4G ドングルが主対象（必須）。有線 8BitDo は任意対象だが現状動作。コントローラ専用タイトルの操作は対象外（仕様書 18）。

---

## 1. ハードウェア

### 必要なもの

| 部品 | 備考 |
|---|---|
| Waveshare RP2350-USB-A | メイン基板（RP2350A）|
| 8BitDo Retro Mechanical Keyboard ＋ 2.4G ドングル | 入力側 |
| USB-C データケーブル | PS5/PC 接続用（充電専用不可）|
| はんだごて等 | **R13 除去に必須**（下記）|
| PC | ビルド・書き込み・デバッグ用 |

### ⚠ 必須の基板改造: R13 の除去

> **Waveshare RP2350-USB-A は素のままでは USB ホストとして動作しない。**

公式回路図で確定（詳細: [`docs/00-board-investigation.md`](./docs/00-board-investigation.md)）。 USB-A コネクタの D+（GPIO12）に USB device 用 **1.5KΩ プルアップ R13** が実装されており、 USB ホストのデバイス検出・ホットプラグ・Low-Speed 検出を阻害する（D- 側 R10 は元から非実装）。 RP2350-E9 erratum とは無関係（回路設計の問題）。

手順:

1. **同定（無通電・テスター）**: USB-A コネクタの D+ ピン ↔ 3V3 間抵抗を測る。
   - `≈1.5KΩ` → R13 実装あり。除去が必要。
   - `開放（>100KΩ）` → 未実装。**除去不要**（基板リビジョン差。ここで終了）。
   - データ線直列の R11/R12（≈27Ω）は**外さない**。値で判別する。
2. **非破壊で不動作を再現**（任意だが推奨）: Debug ファーム＋CDC ログ（後述）で、 USB-A にキーボードを挿しても `host_mounted=0` のまま＝列挙しないことを確認。
3. **除去**: R13（D+↔3V3 の 1.5KΩ）を desolder。破壊的で可（二度と使わない）。両パッドにはんだを盛ってブリッジ→こてで温めスライドして落とす等。
4. **確認**: D+↔3V3 が開放、D+↔GPIO12 が ≈27Ω（データ線健全）、隣接ブリッジ無し。
5. 任意（安定化）: D+/D- → GND に 15KΩ プルダウンを各 1 本追加。

---

## 2. ツールチェーンと依存

ホストツールは [mise](https://mise.jdx.dev/) で固定管理（根拠: [`docs/01-pinned-versions.md`](./docs/01-pinned-versions.md)）。

```sh
mise trust ./mise.toml
mise install      # cmake 3.31.12 / ninja 1.13.2 / gcc-arm-none-eabi 14.2.Rel1
```

Pico SDK / Pico-PIO-USB は **CMake FetchContent で tag ピン留め**（git submodule 不使用、 `build/_deps/` へ自動取得）。TinyUSB は Pico SDK 同梱。picotool は SDK が自動ビルド。初回 configure はネット接続が必要。

---

## 3. ビルド

```sh
# PS5 モード（HID 単独。PS5/本番用）
mise exec -- cmake -G Ninja -B build -S .
mise exec -- ninja -C build                 # -> build/ps5_kbd_bridge.uf2

# Debug モード（HID + CDC ログ。検証・調査用）
mise exec -- cmake -G Ninja -B build-debug -S . -DBRIDGE_DEBUG=1
mise exec -- ninja -C build-debug            # -> build-debug/ps5_kbd_bridge.uf2
```

`PICO_SDK_PATH` を環境に設定すれば既存ローカル SDK を優先利用可（未設定時は FetchContent）。

---

## 4. 書き込み（UF2）

1. 基板の BOOT ボタンを押しながら USB-C を PC に接続 → `RP2350` マスストレージが出現
2. 生成された `.uf2` をそのドライブへコピー（ドラッグ）→ 自動で再起動
   - 取り違え防止のため、PS5 用と Debug 用は別名で扱うとよい

PS5 接続時は必ず **PS5 モード**（HID 単独）。Debug モードは複合（HID+CDC）で PS5 非推奨。

---

## 5. 使い方

1. R13 除去済みの基板に PS5 ファームを書き込む
2. 8BitDo キーボードのモードスイッチを **2.4**（ドングル）または **有線**位置にする
   - 2.4G: ペアリング済みドングルを基板の **USB-A** に挿す
   - 有線: 8BitDo 本体をデータ対応 USB-C ケーブルで基板の **USB-A** に挿す
3. 基板の **USB-C** を PS5（または PC）に接続
4. PS5 のテキスト欄等で入力。USB-A 抜き差し時は自動復帰

入力は USB HID Usage をそのまま転送（配列/JIS-US 変換なし、仕様書 9）。同時押しは最大 6 キー＋修飾（仕様書 7.2）。

---

## 6. デバッグ（Debug モード）

Debug ファームは USB-C 側に CDC を生やし、ホスト列挙・解析状況をログ出力する。

- ログ書式: `[host] mount=.. itf_proto=.. hid_proto=..(0=boot,1=report) layouts=.. rid0=.. fmt0=.. umount=.. err=.. ign=.. rep=.. mod=.. k=..`
  - `rep` が増え `k`/`mod` が打鍵に追従 → 正常
  - `err` 増加 → 真の解釈不能 / `ign` 増加 → 非対象 report（正常に破棄）
- 2 秒ごとに `[hb] t=.. host_mounted=.. rep=..` の生存ログ
- CDC を開くには **DTR アサートが必要**（`screen`/`tio`/`minicom`、または pyserial で `dtr=True`）。単純な `cat /dev/ttyACM0` では出力されないことがある。

---

## 7. 開発環境メモ（WSL2 + Windows の場合）

本リポジトリは WSL2 上で開発し、基板は Windows 側 USB に挿す構成を想定（任意）。

- USB-A 側（基板↔8BitDo）は基板内で完結し PC を経由しない（WSL/Windows と無関係）
- USB-C 側（基板↔PC）の受け渡しは [`usbipd-win`](https://github.com/dorssel/usbipd-win)
  - 初回のみ管理者で `usbipd bind --busid <id>`、以後 `usbipd attach --wsl --busid <id>`
  - Debug CDC は `/dev/ttyACM0` に出る
  - 書き込みは Windows 側に出る `RP2350` ドライブへドラッグが最も確実
  - usbipd で attach 中は Windows 自身は基板をキーボードとして使えない（PC 実機テスト時は `detach`）
- BOOTSEL マスストレージを WSL へ渡すにはカーネルの USB mass storage 対応が必要

---

## 8. 構成

| パス | 役割 |
|---|---|
| `CMakeLists.txt`, `pico_sdk_import.cmake` | ビルド構成・FetchContent ピン |
| `mise.toml` | ホストツール固定 |
| `src/main.c` | 起動処理・メインループ（host=core1 / device=core0）・LED 状態 |
| `src/tusb_config.h` | TinyUSB 構成（Boot KB device / HID host / Debug 時 CDC）|
| `src/usb_descriptors.c` | USB Device 記述子（単一 Boot Keyboard、Debug 時 +CDC）|
| `src/host_parser.{c,h}` | 入力 HID → Boot Keyboard 化（Report ID/6KRO/NKRO）|
| `ps5_hid_keyboard_bridge_spec.md` | 仕様書（版は本文 Version で管理）|
| `docs/` | 調査記録・固定バージョン・開発ログ（[索引](./docs/README.md)）|

---

## 9. 対象外（スコープ）

- NKRO 出力（入力 NKRO は 6 キー Boot に丸めて出力）
- USB Hub・複数キーボード同時・Bluetooth・マウス/ゲームパッド変換・PS5 コントローラ認証（仕様書 18）

未実装・未確定・実機未検証の項目（LED 物理駆動、VID/PID 確定、A2 ソーク 等）は [`docs/03-remaining-work.md`](./docs/03-remaining-work.md)（SSoT）を参照。
