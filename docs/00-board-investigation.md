# 00 — 基板調査記録 (Waveshare RP2350-USB-A)

仕様書 0.1 / 13.1 / 22.3 の着手前確認に対応する実測・一次情報記録。

## 1. RP2350 シリコンステッピング

- 状態: **[USER] 未確認**
- 確認方法: チップ表面刻印を読む、または BOOTSEL 後の `INFO_UF2.TXT` / `picotool info` の bootrom 版数。
- 背景: RP2350-E9 erratum は A2 未修正、A3 で HW 修正、A4 = A3 HW 修正＋bootrom SW 修正。2024 launch〜2025/07 までの流通は A2 のみ、以降 A4。手元個体が A2 の場合 PIO 入力安定性を重点検証。
- 記入欄: ステッピング = ____ / 入手時期 = ____ / 購入元 = ____

## 2. USB-A ホストポートの D+/D- 終端（R13 問題）— 確定

### 結論

**USB-A ホスト動作には基板の R13（1.5KΩ）除去が必要。** 一次情報（Waveshare 公式回路図）と
独立した第一者実機レポート（qsantos.fr, 2025-11-21）が一致。

### 公式回路図（`https://files.waveshare.com/wiki/RP2350-USB-A/RP2350-USB-A.pdf`）からの読み取り

USB-A ホストコネクタ = `USB1`（designator `J1`）。

| 信号 | 経路 |
|---|---|
| VBUS | VSYS から供給 |
| DATA+ | コモンモードチョーク → net `DB_P` → R12(27R 直列) → **GPIO12** |
| DATA- | コモンモードチョーク → net `DB_N` → R11(27R 直列) → **GPIO13** |
| **R13** | **3V3 → GPIO12(=D+)。値表記 "1.5K"（実装あり）** |
| R10 | 3V3 → GPIO13(=D-)。値表記 **"NC/1.5K"（非実装）** |

- R13 は USB full-speed **device** モード用の D+ 1.5K プルアップ。USB **host** モードでは
  常時「FS デバイス接続」状態を強制し、デバイス検出・ホットプラグ・Low-Speed 検出を阻害する。
- D- 側の対応プルアップ R10 は最初から非実装（NC）。すなわち基板は素のままだと
  「device 用 D+ プルアップだけ載っている」状態で、ホストとして正しく動作しない。
- 仕様書 13.1 の「基板設計側で D+/D- 終端が吸収される可能性が高い」は **誤り**。
- 本問題は RP2350-E9 erratum とは無関係（qsantos.fr 著者明言。回路設計の問題）。

### ファームウェアへの含意（確定値）

- **D+ = GPIO12 / D- = GPIO13**（連番）。Pico-PIO-USB: `PIO_USB_DP_PIN_DEFAULT=12`、DM=13。
- `#define CFG_TUH_RPI_PIO_USB 1`、標準 `tuh_init()` / `tuh_task()`。

### 必要なハードウェア改造

1. **必須: R13（基板上 pin 6 に最も近い抵抗, 1.5K）を desolder（除去）。**
2. 任意（qsantos.fr の enhanced fix）: D+/D- → GND に 15KΩ プルダウンを各 1 本追加。
   R10 が NC のため必須ではないが、ライン安定化に有効。

### 残存する確認事項（[USER]）

- 回路図の値表記は「実装意図」を示す（R13="1.5K" → 実装、R10="NC/1.5K" → 非実装）。
  ただし基板リビジョン差の可能性があるため、**desolder 前に実機 R13 が物理的に実装されているか目視確認**すること。
- 改造前の非破壊テスト（仕様書 17.0 / 本計画 Phase 0 step6）:
  有線 USB キーボードを USB-A に挿し、ホスト列挙が失敗することを再現 → R13 除去後に成功することを確認。

## 3. システムクロック 240MHz での PIO USB Host 初期化

- 状態: Phase 2 ビルド後に実機確認予定。
- 根拠: 240MHz は 48MHz の整数倍（240/48=5）で FS PIO 分周が整数となり最安定。
  デフォルト 150MHz は不適。

## 参照

- Waveshare 公式回路図 PDF（参考URL 23, 本リポジトリ仕様書）
- qsantos.fr "Fixing the RP2350-USB-A not working as USB host" (2025-11-21)
- RP2350-E9 erratum: Raspberry Pi PCN / datasheet, CNX Software, Hackaday(2024-2025)
