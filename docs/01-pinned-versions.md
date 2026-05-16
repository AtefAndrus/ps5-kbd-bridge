# 01 — 固定バージョン記録（仕様書 14.1 対応）

仕様書 14.1「RP2350 で動作確認した特定コミット/タグを記録しビルド構成で固定する」に対応。

> **検証ステータス**: 下表は *候補ピン*。仕様書 14.1 が要求する「RP2350 実機動作確認済み」状態は
> Phase 2 ビルド成功 ＋ Phase 0 実機ホスト列挙テスト合格をもって確定する。それまでは
> `tentative`。バージョン変更時は再検証し本ファイルと仕様書改訂履歴へ記録する。

## ホストビルドツール（mise 管理 / `mise.toml`）

| ツール | 固定バージョン | 根拠 |
|---|---|---|
| `cmake` | `3.31.12` | Pico SDK 2.x は CMake >=3.13。CMake 4.x の policy/互換削除を避けるため 3.x 最終系（3.31.12）に固定 |
| `ninja` | `1.13.2` | 最新安定 |
| `gcc-arm-none-eabi` | `14.2.Rel1` | Pico SDK 2.x で実績。`12.2.Rel1` は SDK ビルド不具合報告（raspberrypi/pico-sdk#1416）のため回避。13.x/14.x が安全 |

## ソース依存（CMake FetchContent 管理 / `CMakeLists.txt` の `GIT_TAG`）

| 依存 | 固定 | コミット/タグ | 状態 |
|---|---|---|---|
| Pico SDK | tag | `2.1.1` | tentative（RP2350＋Pico-PIO-USB の実績が厚い保守的既定。`2.2.0` は再検証用アップグレード候補）|
| Pico-PIO-USB | tag | `0.7.2` | tentative（main HEAD `675543bcc9baa8170f868ab7ba316d418dbcf41f` を代替候補として記録）|
| TinyUSB | — | Pico SDK `2.1.1` 同梱（`lib/tinyusb` サブモジュール）に追従 | 個別ピンしない |

### 補足

- TinyUSB は Pico SDK 同梱（`<PICO_SDK_PATH>/lib/tinyusb`、SDK のサブモジュール）。
  FetchContent で Pico SDK 取得時に **サブモジュール（最低 `lib/tinyusb`）も取得**すること
  （未取得だと SDK が "USB support will be unavailable" を出す。Context7 / pico-sdk `src/rp2_common/tinyusb/CMakeLists.txt` で確認）。
- Pico-PIO-USB は TinyUSB が `hw/mcu/raspberry_pi/Pico-PIO-USB` で参照、または `PICO_PIO_USB_PATH` /
  `PICO_PIO_USB_FETCH_FROM_GIT` で指定。`#define CFG_TUH_RPI_PIO_USB 1` で host を有効化。
- RP2350 既知の注意: 旧 SDK では `tinyusb/.../raspberrypi/pio_usb/hcd_pio_usb.c` の早期 `return`
  除去が必要との報告あり。2.1.1/2.2.0 で要否を Phase 2 で確認し、必要なら CMake パッチで吸収（手編集しない）。
- クロック: `set_sys_clock_khz(240000, true)` を stdio/USB スタック初期化より前に実行（仕様書 4.3/14.2）。

## 変更履歴

| 日付 | 変更 | 検証 |
|---|---|---|
| 2026-05-16 | 初版（候補ピン設定） | tentative（Phase 2/実機未） |
| 2026-05-16 | ビルド検証通過 | **build-verified**（gcc-arm 14.2.Rel1 / cmake 3.31.12 / ninja 1.13.2 / Pico SDK 2.1.1 / Pico-PIO-USB 0.7.2 / TinyUSB=SDK同梱 で `ps5_kbd_bridge.uf2`(RP2350 ARM-S, family 0xe48bff57) 生成）。実機ホスト動作確認は Phase 0(R13除去/ドングル)後に実施 → その時点で `verified` 昇格 |

### Phase 2 ビルドで判明した統合上の注意（再現用）

- Pico-PIO-USB の `CMakeLists.txt` は `pico_generate_pio_header` を使うため
  `pico_sdk_init()` **後**に `add_subdirectory` する（FetchContent は取得のみ＝Populate）。
- `PICO_PIO_USB_PATH` を `pico_sdk_init()` 前に設定し、`tinyusb_host` の INTERFACE に
  `pico_pio_usb` をリンクして hcd_pio_usb.c の include を解決。
- `tinyusb_board`（TinyUSB サンプル BSP `hw/bsp/.../family.c`）はリンクしない。
  `BOARD_TUH_RHPORT` 未定義でビルド不能。自前 init のため不要。
- 旧 SDK で報告のあった `hcd_pio_usb.c` の早期 `return` 除去は **2.1.1 では不要**（無改変でビルド通過）。
- `picotool` は SDK が configure 時に自動ビルド（mise/手動導入不要）。
