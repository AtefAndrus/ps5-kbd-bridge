# docs/ — 調査・実験・固定情報の索引

本プロジェクトの設計判断は実機実測に強く依存する。ここはその一次記録。仕様そのものは [`SPEC.md`](./SPEC.md)。

| ファイル | 種別 | 内容 |
|---|---|---|
| [`SPEC.md`](./SPEC.md) | 仕様書 | 設計の確定文言（真実ソース）。版は本文 Version で管理 |
| [`03-remaining-work.md`](./03-remaining-work.md) | **残作業 SSoT** | 未了タスクの唯一の真実。やること・状態・受け入れ条件はここだけで管理 |
| [`02-development-log.md`](./02-development-log.md) | 経緯ログ | 着手〜現在の時系列ナラティブ（判断・実験・根拠）。**経緯を読むならここ** |
| [`00-board-investigation.md`](./00-board-investigation.md) | 実測リファレンス | RP2350 ステッピング（A2）、**R13 = D+ プルアップ問題**（公式回路図、除去前/後の実測）、WS2812/GP16 |
| [`00-dongle-investigation.md`](./00-dongle-investigation.md) | 実測リファレンス | 8BitDo の HID 解析（ドングル `2dc8:5201` / 有線 `2dc8:5200`）、Report ID 0x0C NKRO、Report protocol 強制の根拠 |
| [`01-pinned-versions.md`](./01-pinned-versions.md) | 固定情報 | ツールチェーン／依存の固定版（仕様書 14.1）とビルド統合上の注意 |

## 読み方

- **確定仕様（何を作るか）** → `SPEC.md`
- **これから何をやるか（残タスク）** → `03-remaining-work.md`（SSoT）
- **何が起きたか／なぜこの設計か** を知りたい → `02-development-log.md`
- **R13 をどう同定・除去するか** → `00-board-investigation.md`
- **8BitDo のレポート形式・解析の根拠** → `00-dongle-investigation.md`
- **ビルドが通る版の組み合わせ・統合の罠** → `01-pinned-versions.md`

> ファイル名先頭の番号は歴史的経緯（`00-` が 2 つ）で連番ではない。
> ソースコメントからの参照互換のため改名していない。新規読者は上表の順で読めばよい。

## 用語

- **R13**: USB-A コネクタ D+(GPIO12)→3V3 の 1.5KΩ プルアップ。device 用。ホスト動作には除去必須。
- **NKRO bitmap**: 8BitDo が Report ID 0x0C で送る `[id][modifier][120bit bitmap]` 形式。
- **Report/Boot protocol**: HID の 2 モード。TinyUSB ホスト既定は Boot。本機は Report を強制。
- **Debug ビルド**: `-DBRIDGE_DEBUG=1`。USB-C 側に CDC ログを生やす検証用。
