# CLAUDE.md — ps5-kbd-bridge

RP2350-USB-A 上の C ファームウェア。8BitDo（2.4G ドングル＝主対象／有線＝任意）の
USB HID を受け、PS5 へ単一 USB HID Boot Keyboard として再出力する。
概要・手順は `README.md`、設計の確定文言は `ps5_hid_keyboard_bridge_spec.md`、
経緯・実測は `docs/`（索引 `docs/README.md`）。本ファイルは重複させず、作業規則のみ。

## 応答・記述

- ユーザーへの応答、コード/ドキュメントのコメントは日本語。技術語・識別子は原語。
- 仕様書はリポジトリの真実。版はファイル名でなく本文 `Version:` と改訂履歴で管理（改名しない）。
- 設計に影響する変更・実験は `docs/02-development-log.md` に時系列で追記する。

## ビルド／生成物

```sh
mise trust ./mise.toml && mise install              # cmake3.31.12/ninja1.13.2/gcc-arm14.2.Rel1
mise exec -- cmake -G Ninja -B build -S .            # PS5モード(HID単独)
mise exec -- ninja -C build                          # -> build/ps5_kbd_bridge.uf2
mise exec -- cmake -G Ninja -B build-debug -S . -DBRIDGE_DEBUG=1   # Debug(HID+CDC)
mise exec -- ninja -C build-debug                    # -> build-debug/ps5_kbd_bridge.uf2
```

- 必ず `mise exec --` 経由（固定ツールチェーンを使う）。
- 依存は **CMake FetchContent で tag ピン**。**git submodule を導入しない**
  （Pico SDK 2.1.1 / Pico-PIO-USB 0.7.2、TinyUSB は SDK 同梱。`docs/01-pinned-versions.md`）。
- 変更後は PS5・Debug **両ビルド**が警告なく通り `.uf2`(family `0xe48bff57`) が出ることを確認。

## 絶対に守る規則（do / don't）

- **R13 はハードウェア前提**。USB ホスト不動作の相談に対し「ソフト/ピン設定で回避」と
  答えない（電気的に不可。`docs/00-board-investigation.md`）。
- **ホスト HID は Report protocol を強制**（`tuh_hid_set_default_protocol` ＋ mount 時
  `tuh_hid_set_protocol`）。TinyUSB 既定 Boot に戻さない（有線 8BitDo が壊れる）。
- **SDK/TinyUSB/Pico-PIO-USB のソースを手編集しない**。必要な差分は CMake 側で吸収。
- **`tinyusb_board` をリンクしない**（サンプル BSP。`BOARD_TUH_RHPORT` 未定義で不能）。
- Pico-PIO-USB は `pico_sdk_init()` **後**に `add_subdirectory`、`PICO_PIO_USB_PATH` は
  init 前に設定。FetchContent は取得のみ（順序を崩さない）。
- 新しいコンパイル時フラグは CMake の `-D` だけでなく `target_compile_definitions` で
  伝播させる（`-D` 単体ではプリプロセッサに届かない。`BRIDGE_DEBUG` で実害例あり）。
- PS5 ビルドで CDC/stdio を有効化しない（複合化で PS5 誤認識。Debug 専用）。
- `git config user.email` を変更しない。

## デバッグ／検証

- Debug ファームは USB-C 側に CDC ログ（`[host] ... rep=.. err=.. ign=..` / `[hb]`）。
- WSL から CDC を読むには **DTR アサートが必要**。`screen /dev/ttyACM0` か
  pyserial（`s.dtr=True`）。素の `cat` は出力されないことがある。
- 実機受け渡しは usbipd-win（`usbipd attach --wsl --busid <id>`、初回 bind は管理者）。
  attach 中は Windows 側で基板をキーボードとして使えない（PC 実機テスト時は detach）。
- 設計判断は推測でなく実機ダンプで確定（Report ID/形式/protocol）。

## Git

- このリポジトリは **ローカルコミットのみ**。リモート作成・push をしない。
  アカウントは既定（AtefAndrus）。コミットはユーザー依頼時のみ。

## コード地図

- `src/main.c` … 起動(240MHz先行)・host=core1/device=core0・LED状態・Debugログ
- `src/host_parser.{c,h}` … Report Descriptor 走査→6KRO/NKRO 振り分け、先着6キー
- `src/usb_descriptors.c` … Device 記述子（Boot KB、Debug時+CDC）
- `src/tusb_config.h` … TinyUSB 構成
- `CMakeLists.txt` / `pico_sdk_import.cmake` … ビルド・FetchContent ピン

## 既知の未確定

- 物理 LED（WS2812/GP16）未実装（状態ロジックのみ）。VID/PID 暫定（仕様書 22.1）。
- 入手個体は RP2350 **A2**（E9 未修正）。長時間連続入力の安定性は要ソーク。
