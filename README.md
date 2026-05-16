# PS5 HID Keyboard Bridge (RP2350-USB-A)

8BitDo 2.4GHz ドングル等の USB HID キーボード入力を RP2350 で受け、PS5 へ
**単一の USB HID Boot Keyboard** として再出力するブリッジファームウェア。

仕様: [`ps5_hid_keyboard_bridge_spec.md`](./ps5_hid_keyboard_bridge_spec.md)

---

## 重要: ハードウェア前提（必読）

> **Waveshare RP2350-USB-A は素のままでは USB ホストとして動作しない。**

公式回路図で確定済み（[`docs/00-board-investigation.md`](./docs/00-board-investigation.md)）:

- USB-A コネクタ D+ (GPIO12) に **USB device 用 1.5KΩ プルアップ R13 が実装**されている。
- このプルアップが USB ホスト動作（デバイス検出・ホットプラグ・LS 検出）を阻害する。
- 対処: **R13（基板上 pin 6 に最も近い抵抗）を desolder（除去）** する。
  任意で D+/D- → GND に 15KΩ プルダウンを追加（D- 側 R10 は元から非実装）。
- これは RP2350-E9 erratum とは無関係（回路設計の問題）。

desolder 前に「実機 R13 が実装されているか目視」「有線 USB KB がホスト列挙に失敗するか」を
必ず確認すること（破壊作業の前に非破壊で再現）。

---

## 開発環境（WSL2 + Windows）

ボードは Windows 側 USB に挿さる。WSL2 からは `usbipd-win` で受け渡す。

- **USB-A 側（基板 ↔ 8BitDo ドングル）**: 基板内で完結。PC を経由しない。
- **USB-C 側（基板 ↔ PC/PS5）**: PC/PS5 が見るのはこちら。

### ツールチェーン（mise 管理）

```sh
mise install        # cmake 3.31.12 / ninja 1.13.2 / gcc-arm-none-eabi 14.2.Rel1
```

固定バージョンの根拠は [`docs/01-pinned-versions.md`](./docs/01-pinned-versions.md)。
Pico SDK / Pico-PIO-USB は CMake FetchContent で tag ピン留め（submodule 不使用、`build/_deps` へ自動取得）。

### ビルド

```sh
mise exec -- cmake -G Ninja -B build -S .     # 初回は SDK 等を取得（要ネット）
mise exec -- ninja -C build                   # build/ps5_kbd_bridge.uf2 生成
```

Debug モード（CDC ログ + Report Descriptor ダンプ用）:

```sh
mise exec -- cmake -G Ninja -B build-debug -S . -DBRIDGE_DEBUG=1
mise exec -- ninja -C build-debug
```

### 書き込み（UF2）

BOOTSEL ボタンを押しながら USB-C 接続 → RP2350 ドライブが出現。

- 案A（推奨）: Windows 側に出る RP2350 ドライブへ `.uf2` をドラッグ。
  WSL からは Windows パスへコピー: `cp build/ps5_kbd_bridge.uf2 /mnt/c/Users/<you>/...`
- 案B（WSL 完結）: `usbipd attach` で BOOTSEL マスストレージを WSL へ → mount → `cp`。
  本環境のカスタムカーネル（`usbMassStrageSupported`）は案B が可能。

### シリアルデバッグ（Debug モード）

```sh
# Windows 管理者で一度だけ:  usbipd bind --busid <id>
usbipd.exe attach --wsl --busid <id>          # WSL から実行可
tio /dev/ttyACM0                              # CDC ログ
```

---

## 着手前調査（Phase 0 / 仕様書 0.1・22.3）

実装の成否は入力側（ドングルの HID をどう読むか）に依存する。スキャフォールド/ビルド前に確定:

1. **8BitDo ドングルの HID ダンプ**（ファーム不要）。
   ドングルを **PC へ直挿し** → `usbipd bind`(管理者, 一度) → `usbipd attach --wsl` →
   WSL で Report Descriptor / 実レポートを取得し、Report ID 有無・6KRO/NKRO・
   修飾キー配置を確定。→ [`docs/00-dongle-investigation.md`](./docs/00-dongle-investigation.md)
2. RP2350 ステッピング確認 → [`docs/00-board-investigation.md`](./docs/00-board-investigation.md)
3. R13 確認・非破壊ホスト列挙テスト（上記「ハードウェア前提」）

Phase 0 の実測結果が `src/host_parser.c` の 6KRO/NKRO 分岐と
`tuh_hid_mount_cb`（`src/main.c`）のレイアウト構築の確定根拠となる。

---

## 構成

| パス | 役割 |
|---|---|
| `CMakeLists.txt` / `pico_sdk_import.cmake` | ビルド構成・依存 FetchContent ピン |
| `mise.toml` | ホストツール固定 |
| `src/main.c` | 起動処理・メインループ（host=core1 / device=core0）|
| `src/tusb_config.h` | TinyUSB 構成（Boot KB device / HID host / CDC=Debug）|
| `src/usb_descriptors.c` | USB Device 記述子（単一 Boot Keyboard）|
| `src/host_parser.{c,h}` | 入力 HID → Boot Keyboard 化（Report ID/6KRO/NKRO）|
| `docs/` | 調査記録・固定バージョン |

`src/` の解析・LED 周りには Phase 0 確定待ちの `TODO` を明示している。
