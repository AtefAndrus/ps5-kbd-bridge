# PS5 HID Keyboard Bridge for 8BitDo Retro Mechanical Keyboard 仕様書

Version: 0.4  
作成日: 2026-05-16  
改訂日: 2026-05-17  
対象基板: Waveshare RP2350-USB-A

---

## 0. 改訂履歴

| Version | 日付 | 変更概要 |
|---|---|---|
| 0.1 | 2026-05-16 | 初版 |
| 0.2 | 2026-05-16 | 技術レビュー反映。クロック規定の追加、Report ID対応の必須化、NKRO入力解析の扱い見直し、ツールチェーンのバージョン固定、RP2350ステッピング確認、デバイス側コントロール転送処理の明記、遅延境界条件の明記、問題定義の中立化、実測工程の前置き。 |
| 0.3 | 2026-05-16 | 一次情報検証反映。**基板の USB-A ホスト終端の前提を訂正（R13 = D+ の 1.5KΩ device 用プルアップが実装されておりホスト不動作。除去必須。公式回路図で確定）**。クロック規定を「48MHz 整数分周」基準へ精緻化。リスク表に R13・composite 列挙 descriptor 失敗を追加。BOM にはんだ工具を追加。実装着手前確認・初期開発順序に R13 除去/ホスト終端確認を前置。ファイル名をバージョン非依存化（版は本欄で管理）。 |
| 0.4 | 2026-05-17 | 実機検証反映。R13 除去で USB ホスト復活を実証。8BitDo はドングル/有線とも RID 0x0C NKRO を送出。**ホスト HID を Report protocol 強制**しないと、Boot を素直に従う有線 8BitDo が Report ID 無し Boot を送り解析不整合になる点を追加（8.2/リスク/25）。両機 NKRO 経路で動作確認。 |
| —（配置） | 2026-05-17 | 内容変更なし。ファイルをルートから `docs/SPEC.md` へ移動・短名化（docs 一貫化）。版番号は据え置き。 |

### 0.1 実装着手前の必須確認事項（v0.2追記）

本仕様の成否は出力側（PS5へクリーンなBoot Keyboardを見せる部分）ではなく、入力側（8BitDoドングルのHIDを正しく読む部分）に依存する。出力側はPS5に標準キーボードとして認識される見込みが高く平易だが、入力側の解釈を誤ると「キーが入らない」「修飾キーが効かない」といった不動作に陥る。したがって、実装着手前に以下を必ず実施する。

0. **（v0.3 追記・最優先）基板の USB-A ホスト終端を確認・修正する。** Waveshare RP2350-USB-A は
   D+（GPIO12）に USB device 用 1.5KΩ プルアップ抵抗 R13 が実装されており、このままでは USB ホスト
   として正しく動作しない（13.1 参照）。実機で R13 実装を目視確認し、改造前に「有線 USB キーボードが
   USB-A でホスト列挙に失敗する」ことを非破壊で再現したうえで R13 を除去する。
1. 対象8BitDo 2.4GHzドングルのReport Descriptorおよび実HIDレポートをダンプし、(a) Report IDの有無、(b) 6KRO（Boot互換配列）形式かNKROビットマップ形式か、(c) 修飾キーの配置を確定する。
2. システムクロック240MHz設定でPIO USB Hostが初期化できることを単体確認する。
3. 入手したRP2350のシリコンステッピングを確認する。

上記0が全機能の物理的前提（未修正だと入力側を一切読めない）。上記1の結果が8章（入力HID解析仕様）の確定前提となる。

---

## 1. 目的

8BitDo Retro Mechanical Keyboard / 2.4GHzドングルをPS5へ直接接続した際に、PS5側で正しくUSB HIDキーボードとして扱われない問題（マウス誤認識、非対応表示、キー誤読などを含む。具体的な原因は実測で特定する）を回避する。

本デバイスは、8BitDo側のUSB HID入力を一度RP2350で受け取り、PS5側には**単純なUSB HID Boot Keyboard**として再出力する。

スコープは「PS5のシステムレベルのテキスト・チャット入力」および「キーボード入力に対応したタイトルでのキーボード利用」とする。コントローラ専用タイトルをキーボードで操作することは、PS5コントローラ認証を伴う別系統の課題であり、本仕様の対象外とする（18章参照）。

---

## 2. 基本方針

- Bluetoothは対象外とする
- 8BitDo 2.4GHz USBドングルを主対象とする
- PS5側には複合HIDではなく、単一のBoot Keyboardとして見せる
- Mouse、Consumer Control、Gamepad、Vendor-defined HIDは出力しない
- CDC SerialはPS5モードでは無効化する
- 初期版では6KROまで対応する
- NKRO入力の解析可否は実測結果に従う（8.1参照）。PS5側へのNKRO出力は初期版では非対応とする

---

## 3. システム構成

```text
8BitDo Retro Mechanical Keyboard
        ↓
8BitDo 2.4GHz USBドングル
        ↓
RP2350-USB-A の USB-Aポート
        ↓
RP2350 / PIO USB Host
        ↓
RP2350 Native USB Device
        ↓
RP2350-USB-A の USB-Cポート
        ↓
PS5
```

---

## 4. 使用ハードウェア

### 4.1 メイン基板

| 項目 | 内容 |
|---|---|
| 基板 | Waveshare RP2350-USB-A |
| MCU | RP2350A |
| CPU | Dual-core Arm Cortex-M33 / Hazard3 RISC-V |
| クロック上限 | 最大150MHz（デフォルト）。本機では後述の理由により240MHzへ固定 |
| SRAM | 520KB |
| Flash | 2MB |
| USB-C | RP2350ネイティブUSB側。PS5接続用 |
| USB-A | PIO経由USBポート。8BitDoドングル接続用 |
| GPIO | 15本引き出し |
| PIO | 12ステートマシン |
| 開発方式 | UF2ドラッグ&ドロップ書き込み、C/C++想定 |

### 4.2 USBポートの役割

| ポート | 役割 |
|---|---|
| USB-C | PS5またはPCに接続するUSBデバイス側 |
| USB-A | 8BitDo 2.4GHzドングルを接続するUSBホスト側 |

USB-C側はRP2350のネイティブUSBを使う。  
USB-A側はGPIO経由のPIO USB Hostとして使う。

### 4.3 システムクロック規定（v0.2追記）

Pico-PIO-USBはPIOでUSB信号を生成する都合上、システムクロックがPIOのUSBサンプルクロック（Full-Speed 48MHz / Low-Speed 6MHz）へ割り切れる必要がある（v0.3精緻化）。240MHzは48MHzの整数倍（240/48=5）で分周器が整数となりフラクショナル分周不要のため最も安定する。RP2350のデフォルトである150MHzは48MHzの整数倍でなく、PIO USB Hostは初期化・通信に失敗する。120MHzは慣例上用いられる代替値（RP2040のPico-PIO-USB既定）。

- 本機はPS5モード・Debugモードともにシステムクロックを **240MHz** に固定する。
- 240MHzはRP2350の定格上限（150MHz）を超えるが、PIO USBの動作要件（48MHz整数分周）を満たし広く実績のある設定値である。120MHzへの切り下げも選択可能だが、入力遅延の観点から240MHzを既定とする。
- クロック設定はUSBスタック初期化より前に確定させる（14.2参照）。

---

## 5. 対象機器

### 5.1 入力側

| 対象 | 優先度 | 備考 |
|---|---:|---|
| 8BitDo Retro Mechanical Keyboard 2.4GHzドングル | 必須 | 主対象 |
| 通常のUSB有線キーボード | 必須 | 検証用 |
| 8BitDo有線USB接続 | 任意 | ケーブル接続時に使えるか確認 |
| Bluetooth接続 | 対象外 | BLE HID実装が必要になり過剰 |

### 5.2 出力側

| 対象 | 優先度 | 備考 |
|---|---:|---|
| PC | 必須 | 開発・動作検証用 |
| PS5 | 必須 | 最終対象 |
| PS4 | 任意 | 追加検証対象 |
| Switch / Xbox | 対象外 | 仕様外 |

### 5.3 運用・検証の前提条件（v0.2追記）

8BitDo 2.4GHzドングルを入力源とする場合、以下を前提とする。これらが満たされない場合の不動作は本機の責任範囲外とする。

- 8BitDoキーボードのモードスイッチが「2.4」に設定されていること。
- 8BitDoキーボードとドングルがペアリング済みであること。
- ドングルがUSB-Aポートに正しく挿入されていること。

---

## 6. USBロール仕様

### 6.1 USB-A側

| 項目 | 仕様 |
|---|---|
| 役割 | USB Host |
| 実装 | Pico-PIO-USB / TinyUSB Host |
| 接続対象 | 8BitDo 2.4GHzドングル、USBキーボード |
| 対応速度 | Low Speed / Full Speed想定 |
| 対応クラス | USB HID |
| 対応デバイス数 | 1台 |
| USB Hub | 初期版では非対応 |
| 複合HID入力 | 読める範囲で対応。Report ID prefixを解釈し、Keyboard Usageを含むレポートのみ抽出する |
| マウス入力 | 読み取りはしても出力しない |
| Consumer Control | 初期版では無視、後続版で一部変換可 |
| Report Descriptor解析 | 必須。全HID Interfaceを列挙し、Report IDを含む構造を正しく解釈する |

### 6.2 USB-C側

| 項目 | 仕様 |
|---|---|
| 役割 | USB Device |
| 接続先 | PS5またはPC |
| USB Class | HID |
| HID Subclass | Boot Interface |
| HID Protocol | Keyboard |
| Interface数 | 1 |
| Endpoint | Interrupt IN 1本 |
| 出力Report | 8バイト Boot Keyboard Report |
| Report ID | 原則なし |
| コントロール転送処理 | SET_PROTOCOL(Boot) / SET_IDLE / SET_REPORT(LED) を受理する（22.1参照） |
| CDC Serial | PS5モードでは無効 |
| Mouse | 無効 |
| Gamepad | 無効 |
| Vendor-defined HID | 無効 |
| NKRO | 無効（出力側） |

LED出力レポート（Caps/Num/Scroll Lock）はホストからコントロール転送で送られるため、専用のInterrupt OUT Endpointは不要。コントロール転送(SET_REPORT)で受理する。

---

## 7. HID出力仕様

PS5側へは、以下のBoot Keyboard Reportのみを送信する。

```text
Byte 0: Modifier
Byte 1: Reserved
Byte 2: Keycode 1
Byte 3: Keycode 2
Byte 4: Keycode 3
Byte 5: Keycode 4
Byte 6: Keycode 5
Byte 7: Keycode 6
```

### 7.1 Modifierビット

| Bit | 意味 |
|---:|---|
| 0 | Left Ctrl |
| 1 | Left Shift |
| 2 | Left Alt |
| 3 | Left GUI |
| 4 | Right Ctrl |
| 5 | Right Shift |
| 6 | Right Alt |
| 7 | Right GUI |

### 7.2 同時押し

| 項目 | 仕様 |
|---|---|
| 最大通常キー | 6キー |
| Modifier | 8キー分 |
| NKRO | 非対応（出力側） |
| 6キー超過時 | 保持中の先着6キーを維持し、超過分の新規キーは破棄する |
| ErrorRollOver | 初期版では送らない |

6キー超過時の挙動は「保持中キー維持・新規超過分破棄」に一意化する（v0.2）。テキスト入力用途では押し外れの体感が安定するため。

### 7.3 出力しないUsage

| Usage | 扱い |
|---|---|
| Mouse | 破棄 |
| Consumer Control | 初期版では破棄 |
| System Control | 破棄 |
| Vendor-defined | 破棄 |
| Gamepad | 破棄 |

---

## 8. 入力HID解析仕様

### 8.1 初期対応

| 入力形式 | 対応 |
|---|---|
| HID Boot Keyboard形式 | 必須 |
| Report ID付きKeyboard Report | 必須（v0.2で「可能なら対応」から格上げ） |
| NKROビットマップ形式 | 条件付き（下記8.3参照） |
| Consumer Control Report | 後続対応 |
| マウスReport | 無視 |
| Vendor-defined Report | 無視 |

### 8.2 8BitDoドングル対策

8BitDoドングルが複合HIDとして列挙される可能性、およびReport ID付きでレポートを送出する実測事実があるため、以下の方針にする。

1. HID Interfaceをすべて列挙する
2. Report Descriptorを取得する
3. Keyboard Usage Page / Usageを含むReportを探す
4. Report ID prefixを正しく解釈し、対象レポートのみを抽出する
5. Keyboard Usageのみ抽出する
6. PS5側へBoot Keyboard形式で再構成して送る

実測例では当該ドングルのキーボードレポートはReport ID=1を先頭に持つ構造であった。Report IDを解釈せず8バイトBootレポートとして扱うと全フィールドが1バイトずれ、修飾キー・キーコードを誤読する。この誤読は他のブリッジ系プロジェクトで報告される不動作（キー未検出、修飾キー無効）と一致する典型的失敗モードであり、Report ID解釈を必須とする根拠である。

### 8.3 NKRO入力解析の扱い（v0.2追記）

対象ドングルのキーボードレポートが6KRO（Boot互換のキーコード配列）形式か、NKROビットマップ形式かは機種・ファーム・モードに依存し、実測でのみ確定できる。

- 0.1節の実測（Report Descriptor / 実レポートのダンプ）で **6KRO形式と確認できた場合に限り**、NKROビットマップ入力解析を後続版へ繰り延べてよい。
- 実測で **NKROビットマップ形式であった場合**、NKROビットマップ入力解析を初期版の必須項目とする（主対象が当該ドングルであるため、これを欠くと初期版が主目的を達成できない）。
- いずれの場合も、PS5側への出力は8章7節のとおり6キーBoot Keyboard形式に丸めて送る。出力側のNKRO対応は初期版では行わない。

---

## 9. キーマッピング仕様

### 9.1 基本方針

USB HID Usage IDをそのままPS5側へ転送する。  
文字配列変換、JIS/US変換、OS依存変換は初期版では行わない。

```text
入力: USB HID Keyboard Usage
出力: USB HID Keyboard Usage
```

### 9.2 初期必須キー

| 種別 | キー |
|---|---|
| 英数字 | A-Z, 1-0 |
| 制御 | Enter, Esc, Backspace, Tab, Space |
| Modifier | Ctrl, Shift, Alt, GUI |
| 記号 | `-`, `=`, `[`, `]`, `\`, `;`, `'`, `,`, `.`, `/`, Grave |
| ナビゲーション | Arrow, Home, End, PageUp, PageDown |
| ファンクション | F1-F12 |

### 9.3 後続対応候補

| 機能 | 方針 |
|---|---|
| 音量キー | Consumer Controlから通常キーへ割当可能にする |
| メディアキー | 初期版では非対応 |
| マクロキー | Reportが取れれば任意キーへ割当 |
| 日本語入力切替 | 任意のHID Usageへマップ |
| キー入れ替え | 設定ファイルまたは固定テーブルで対応 |

---

## 10. 動作モード

### 10.1 PS5モード

| 項目 | 仕様 |
|---|---|
| USB-C出力 | HID Boot Keyboardのみ |
| CDCログ | 無効 |
| システムクロック | 240MHz固定 |
| RGB LED | 状態表示のみ |
| 用途 | PS5実接続 |

### 10.2 Debugモード

| 項目 | 仕様 |
|---|---|
| USB-C出力 | CDC + 任意でHID |
| CDCログ | 有効 |
| システムクロック | 240MHz固定 |
| 用途 | PCでHID Report確認、Report Descriptorダンプ |
| PS5接続 | 非推奨 |

PS5モードではCDCを出さない。  
複合USBデバイス化すると、PS5側の分類が不安定になる可能性があるため。

---

## 11. LED状態表示

RP2350-USB-AのRGB LEDを状態表示に使う。

| 状態 | 表示 |
|---|---|
| 起動中 | ゆっくり点滅 |
| USB-A未接続 | 低速点滅 |
| USB-Aデバイス列挙成功 | 常灯 |
| HID Keyboard検出 | 短点滅 |
| PS5/PC側USB接続完了 | 常灯 |
| エラー | 高速点滅 |

色指定は実装時に決める。  
PS5モードではLED制御がUSB動作に影響しないよう、低頻度更新にする。

---

## 12. 電源仕様

| 項目 | 仕様 |
|---|---|
| 電源入力 | USB-C、PS5またはPCから5V |
| USB-A VBUS | 基板上のVSYS系から供給 |
| 外部電源 | 不使用 |
| USB-A接続対象 | 低消費電力HID機器のみ |
| USBハブ | 初期版では禁止 |
| 高消費電力機器 | 禁止 |

8BitDo 2.4GHzドングル程度の低消費電力機器を想定する。  
USBメモリ、無線LANドングル、USBハブ、LED付き高消費電力キーボードなどは仕様外。

---

## 13. ケース・物理仕様

| 項目 | 仕様 |
|---|---|
| ケース | 推奨 |
| USB-C | PS5側へ露出 |
| USB-A | 8BitDoドングル差込口として露出 |
| ボタン | BOOT / RESETを押せる構造が望ましい |
| 絶縁 | 基板裏面ショート防止必須 |
| 固定 | USB-Aドングル挿抜時に基板へ過大な力がかからない構造 |

裸基板でも検証は可能。  
ただし、PS5常用前提ならケース化する。

### 13.1 RP2350シリコンステッピング確認（v0.2追記）

RP2350-E9エラッタ（GPIO入力が約2Vでラッチし得る問題）はPIOで動作するプログラムにも影響し得る。本エラッタはA3でハードウェア修正済み、A4はA3のHW修正＋bootrom SW修正である。市場流通の実態は、2024年launch〜2025年7月頃まではA2（未修正）のみ、以降A4が出荷（A3は単体小売SKUとして広く流通していない）。手元個体は購入時期次第でA2の可能性が高い。

- 入手したボードのRP2350ステッピングを確認する。
- 可能ならA4個体を用いる。A2個体の場合はUSB-A側PIO USB入力の安定性（列挙の安定性、長時間連続入力時のビット誤り）を重点的に検証する。

### 13.2 USB-Aホスト終端：R13除去（v0.3・重要／一次情報で確定）

> v0.2 までの「基板設計側でD+/D-終端が吸収される可能性が高い」という記述は **誤り**。撤回する。

Waveshare公式回路図で確定した事実:

- USB-Aコネクタ（`USB1`/`J1`）の **D+ は GPIO12、D- は GPIO13**（各27Ω直列：R12/R11）。
- **D+（GPIO12）に 3V3 への 1.5KΩ プルアップ抵抗 R13 が実装されている**（回路図表記 "1.5K"）。
  これは USB full-speed **device** モード用のプルアップであり、USB **host** モードでは
  「常時FSデバイス接続」を強制してデバイス検出・ホットプラグ・Low-Speed検出を阻害する。
- D-側の対応プルアップ R10 は元から非実装（回路図表記 "NC/1.5K"）。
- 本問題は RP2350-E9 エラッタとは無関係（回路設計の問題。13.1とは別件）。

必須対処:

- **R13（基板上 pin 6 に最も近い抵抗, 1.5KΩ）を desolder（除去）する。**
- 任意で D+/D- → GND に 15KΩ プルダウンを各1本追加（D-側R10がNCのため必須ではない）。
- 除去前に、実機でR13実装を目視し、有線USBキーボードがUSB-Aでホスト列挙に失敗することを
  非破壊で再現すること（破壊作業前の確認。17.0／0.1節0参照）。

出典: Waveshare RP2350-USB-A 公式回路図（参考URL 23）、および同一基板の第一者実機レポート
（qsantos.fr "Fixing the RP2350-USB-A not working as USB host", 2025-11-21）。

---

## 14. ファームウェア仕様

### 14.1 開発環境

| 項目 | 仕様 |
|---|---|
| 言語 | C/C++ |
| SDK | Pico SDK 2.x系（バージョン固定。下記参照） |
| USB Device | TinyUSB（バージョン固定） |
| USB Host | TinyUSB Host + Pico-PIO-USB（バージョン固定） |
| 書き込み | UF2 |
| MicroPython | 対象外 |

RP2350向けのPIO USBホストは、Pico SDK・TinyUSB・Pico-PIO-USBのバージョン組み合わせに依存して安定性が変動することが報告されている。したがって以下を必須とする。

- RP2350で動作確認した Pico SDK / TinyUSB / Pico-PIO-USB の特定コミットハッシュ（またはリリースタグ）を記録し、ビルド構成で固定する。
- 検証済み構成を無断で更新しない。更新する場合は再検証を行い、改訂履歴に記録する。

### 14.2 起動処理

1. クロック初期化（システムクロックを240MHzへ設定。USBスタック初期化より前に確定）
2. GPIO / LED初期化
3. USB-C側TinyUSB Device初期化
4. USB-A側PIO USB Host初期化
5. HID Hostタスク開始
6. HID Device送信タスク開始
7. メインループで入力Reportを変換・送信

### 14.3 メインループ

```text
while true:
    USB Device task
    USB Host task

    if host HID report received:
        parse input report      # Report ID prefixを解釈する
        extract keyboard usages  # 6KRO / NKROビットマップを実測結果に従い処理
        build boot keyboard report
        send to PS5/PC

    update LED status
```

---

## 15. エラー処理

| エラー | 処理 |
|---|---|
| USB-Aデバイス未接続 | 無入力Reportを維持 |
| HIDではないデバイス | 無視、LEDエラー |
| Keyboard Usageなし | 無視、LEDエラー |
| Report Descriptor解析失敗 | Boot Protocol要求を試す |
| Report ID解釈不能 | 当該レポートを破棄し、LEDエラー |
| 6キー超過 | 6キーへ丸める（保持中先着6キー維持） |
| USB-C未接続 | USB-A入力は読み続ける |
| PS5側Suspend | 入力送信を停止 |
| USB-A切断 | 全キーリリースReportを送信 |

切断時は必ず全キーリリースReportを送る。  
これをしないと、PS5側でキーが押しっぱなしになる可能性がある。

---

## 16. 性能目標

| 項目 | 目標 |
|---|---|
| 起動時間 | 2秒以内 |
| 入力遅延 | 10ms以下目標（ブリッジ内部のみ。下記注記参照） |
| HID Poll間隔 | 1〜10ms |
| 同時押し | Modifier + 通常6キー |
| 連続稼働 | 8時間以上 |
| USB-A再接続 | 自動復帰 |
| PS5再接続 | USB再列挙で復帰 |

入力遅延目標はブリッジ内部（USB-Aホストポーリング＋変換処理＋USB-Cデバイスポーリング）の遅延を対象とする。8BitDo 2.4GHz無線リンク区間のポーリング・再送遅延は本目標に含まない。実効的な体感遅延は無線リンク区間の遅延が上流に加算される。

ゲーム操作用としての低遅延を保証する仕様ではない。  
主目的はPS5のテキスト入力、チャット入力、対応タイトルでのキーボード入力。

---

## 17. 検証仕様

### 17.0 前提（v0.2追記）

17.1・17.2の検証に先立ち、0.1節の実測（Report Descriptorダンプ・クロック確認・ステッピング確認）を完了していること。8BitDo検証時はモードスイッチ「2.4」・ペアリング済みであること（5.3参照）。

### 17.1 PC検証

| 試験 | 合格条件 |
|---|---|
| USB-CをPCへ接続 | Generic HID Keyboardとして認識 |
| 固定キー送信 | メモ帳等に入力される |
| 通常USBキーボード接続 | 入力がPCへ転送される |
| 8BitDoドングル接続 | キー入力がPCへ転送される |
| 修飾キー（Ctrl/Shift/Alt/GUI） | 単独および組み合わせで正しく転送される |
| キーリリース | 押しっぱなしが発生しない |
| 6キー同時押し | 最大6キーまで送信 |
| USB-A抜き差し | 自動復帰 |

### 17.2 PS5検証

| 試験 | 合格条件 |
|---|---|
| PS5へUSB-C接続 | キーボードとして認識 |
| マウス扱いされない | PS5上でキーボード入力可能 |
| テキスト入力欄 | 文字入力できる |
| Enter / Backspace / 矢印 | 正しく動作 |
| 修飾キー | 正しく動作 |
| 8BitDoドングル抜き差し | 復帰する |
| PS5スリープ復帰 | 再接続後に動作する |

---

## 18. 非対応仕様

初期版では以下を非対応とする。これらはスコープ判断であり、欠陥ではない。

- Bluetooth接続
- BLE HID
- USB Hub
- 複数キーボード同時接続
- マウス変換
- ゲームパッド変換
- NKRO出力
- Consumer Control出力
- メディアキー出力
- PS5コントローラー認証
- 対人ゲーム向け入力変換
- マクロ連射
- キー入力の自動化

コントローラ専用タイトルをキーボードで操作する用途は、PS5コントローラ認証を伴うコントローラエミュレーションが必要であり、本仕様のアーキテクチャ（HID Boot Keyboard提示）では原理的に達成できない。これは意図的なスコープ外である。

---

## 19. リスク

| リスク | 内容 | 対策 |
|---|---|---|
| **基板D+プルアップ R13（最重要）** | R13(1.5KΩ)がD+を device 用にプルアップしておりUSBホスト不動作（検出/ホットプラグ/LS不可） | **R13除去（13.2）**。着手前確認の最優先項目（0.1節0）。E9とは別件 |
| ドングルがcomposite/動的列挙 | RP2350 PIOホストでdescriptor読取り失敗の報告あり（例: 8BitDo Wireless Adapter 2） | 全IF列挙＋Report Descriptor解析＋Report ID解釈（8.2）、Phase 0実測で確定 |
| HIDホスト既定がBoot protocol | Bootを素直に従う機（有線8BitDo）がReport ID無しBootを送り、RID付きNKRO前提の解析と不整合（全fail） | ホストで Report protocol を明示強制（`tuh_hid_set_default_protocol`／mount時 `tuh_hid_set_protocol(REPORT)`）。実機で両機NKRO動作確認（8.2） |
| 8BitDoドングルがReport ID付き/特殊HID | Report ID誤処理でキー誤読 | Report ID解釈を必須化（8.2） |
| ドングルがNKRO形式で送出 | 6KRO前提では入力取得不能 | 実測で形式確定、NKRO形式なら入力解析を初期必須化（8.3） |
| PS5がDescriptorを嫌う | 認識しない可能性 | Boot Keyboard単独に絞る |
| CDCを出すと複合扱い | PS5側誤認識の可能性 | PS5モードではCDC無効 |
| PIO USB on RP2350の安定性 | SDK/ライブラリのバージョン依存で動作変動 | 検証済みバージョンをコミット固定（14.1） |
| RP2350-E9エラッタ | A2個体でPIO入力が不安定化し得る | ステッピング確認、A4推奨、A2は重点検証（13.1） |
| クロック不適合 | 150MHzではPIO USB初期化失敗 | 240MHz固定（4.3） |
| 電源過負荷 | USB-Aに高消費電力機器を挿す | ドングル専用と明記 |
| キー押しっぱなし | 切断時Report未送信 | 切断時に全リリース送信 |

---

## 20. 完成条件

v1.0の完成条件は以下。

1. RP2350-USB-A単体で動作する
2. システムクロック240MHzでPIO USB Hostが初期化できる
3. USB-Aに8BitDo 2.4GHzドングルを挿してキー入力を取得できる（Report ID解釈を含む）
4. USB-C側でPCにGeneric HID Boot Keyboardとして認識される
5. PS5へ接続してマウス扱いされない
6. PS5のテキスト入力欄で文字入力できる
7. Enter、Backspace、Esc、矢印、Modifierが動作する
8. キー押しっぱなしが発生しない
9. PS5モードでCDCや余計なHID Interfaceを出さない

---

## 21. 最小BOM

| 部品 | 数量 | 備考 |
|---|---:|---|
| Waveshare RP2350-USB-A | 1 | メイン基板。可能ならA4ステッピング個体 |
| USB-Cデータケーブル | 1 | PS5接続用。充電専用不可 |
| 8BitDo 2.4GHzドングル | 1 | 入力側 |
| ケース | 1 | 推奨 |
| PC | 1 | 開発・書き込み・Report Descriptorダンプ用 |
| はんだごて＋関連工具 | 1式 | **必須**。R13（D+ プルアップ）除去のため（13.2）|
| 15KΩ チップ抵抗 | 0〜2 | 任意。D+/D- → GND プルダウン追加用（enhanced fix, 13.2）|

USB-A breakout・ユニバーサル基板は不要（基板側にUSB-AポートとPIO USB用配線がある）。  
ただし v0.2 までの「抵抗不要」は誤り。**R13 除去のはんだ作業が前提工程**として必要（13.2）。

---

## 22. 実装メモ

### 22.1 PS5モードのUSB Descriptor方針

- HID Keyboard Interfaceのみ
- Boot Interface Subclass
- Keyboard Protocol
- Interrupt IN Endpointのみ
- Report IDなし
- Report Descriptorは8バイトBoot Keyboardに限定
- CDC Serialは無効
- Mouse、Consumer Control、Gamepadは出さない
- SET_PROTOCOL(Boot Protocol)要求を受理する
- SET_IDLE要求を受理する
- SET_REPORT(LED出力レポート: Caps/Num/Scroll Lock)をコントロール転送で受理し、初期版では無視する（将来ホスト側へ転送可）
- VID/PID方針: 汎用キーボードとして矛盾のない値を用いる。PS5のキーボード認識はクラスベースで動作する想定だが、決め事として実装時に固定値を定義し記録する

### 22.2 Debugモードの扱い

DebugモードではCDCログを有効化してよい。  
Report Descriptorおよび実HIDレポートのダンプはDebugモードのCDC出力で行う。  
ただし、PS5試験時は必ずPS5モードに切り替える。

### 22.3 初期開発順序

0. （v0.3・最優先）基板の R13（D+ 1.5KΩ プルアップ）を確認・除去し、USB-A がホストとして
   動作する状態にする（13.2）。未修正だと以降の入力側工程が一切成立しない。
1. 対象8BitDo 2.4GHzドングルのReport Descriptorおよび実HIDレポートをダンプし、Report IDの有無・6KRO/NKRO形式・修飾キー配置を確定する（8章確定の前提。DebugモードのCDC出力、またはPCのUSB解析ツールで取得。R13除去前でもPCへドングル直挿しでのダンプは可能）
2. システムクロック240MHzでPIO USB Hostが初期化できることを単体確認する
3. USB-C側からPCへ固定キーを送る
4. PCでGeneric Keyboardとして認識されることを確認する
5. USB-A側で通常USBキーボードのHID Reportを読む
6. 読み取ったキーをUSB-C側へ再送信する
7. 8BitDo 2.4GHzドングルで同じ試験を行う（Report ID解釈を含む）
8. PS5で認識確認する
9. キー押しっぱなし対策、再接続対策を入れる

---

## 23. 参考URL

- Waveshare RP2350-USB-A Wiki  
  https://www.waveshare.com/wiki/RP2350-USB-A

- Waveshare RP2350-USB-A Schematic  
  https://files.waveshare.com/wiki/RP2350-USB-A/RP2350-USB-A.pdf

- 千石電商 RP2350-USB-A 商品ページ  
  https://www.sengoku.co.jp/mod/sgk_cart/detail.php?code=EEHD-6NMS

- Pico-PIO-USB  
  https://github.com/sekigon-gonnoc/Pico-PIO-USB

- TinyUSB Documentation  
  https://docs.tinyusb.org/

- 8BitDo Retro Mechanical Keyboard  
  https://www.8bitdo.com/retro-mechanical-keyboard/

- PlayStation公式: PS5でキーボードとマウスを使う  
  https://www.playstation.com/ja-jp/support/hardware/keyboard-mouse-ps5/

---

## 24. v0.2変更の技術的根拠

| 変更項目 | 根拠 |
|---|---|
| システムクロック240MHz固定（4.3, 10, 14.2） | Pico-PIO-USBはビットバンギングの制約上、システムクロックが120MHzまたは240MHzでないと動作しない。RP2350デフォルトの150MHzでは初期化に失敗する。 |
| Report ID対応の必須化（6.1, 8.1, 8.2） | 当該8BitDo 2.4GHzドングルの実測Report DescriptorはReport ID=1付きのキーボードレポート構造。Report ID未処理だと全フィールドが1バイトずれ、他プロジェクトで報告される不動作（キー未検出・修飾キー無効）と同一の失敗に至る。 |
| NKRO入力解析の条件付き化（8.3） | 当該キーボードはNKRO機。2.4Gドングルの送出形式が6KROかNKROかは実測でのみ確定可能。NKRO形式の場合に初期版で解析しないと主目的を達成できないため、実測結果に従う扱いとした。 |
| ツールチェーンのバージョン固定（14.1, 19） | RP2350向けPIO USBホストはSDK/TinyUSB/Pico-PIO-USBのバージョン組み合わせに依存して安定性が変動する報告がある。検証済み構成のコミット固定で再現性を確保する。 |
| RP2350ステッピング確認（13.1, 19, 21） | E9エラッタはPIO入力に影響し得る。A3でHW修正済みだが市場にA2/A4が混在し得るため、入手個体の確認を必須化。 |
| デバイス側コントロール転送処理の明記（6.2, 22.1） | 標準Bootキーボードが処理するSET_PROTOCOL/SET_IDLE/SET_REPORT(LED)の方針が未定義だったため明記。LEDはInterrupt OUT不要でコントロール転送で受理。 |
| 遅延境界条件の明記（16） | 10ms目標がブリッジ内部のみを指すのか不明確だった。無線リンク区間の遅延は別途上流に加算されるため境界を明示。 |
| 問題定義の中立化・スコープ明記（1, 18） | 「マウス扱い」と原因を断定していたが実測前で確定不能。原因特定は実測に委ね、達成可能スコープ（テキスト/チャット入力＋対応タイトル）を明示。 |

---

## 25. v0.3変更の技術的根拠

| 変更項目 | 根拠 |
|---|---|
| 基板USB-Aホスト終端の前提訂正・R13除去必須化（13.1→13.2, 0.1, 19, 21, 22.3） | Waveshare公式回路図で、USB-Aコネクタ D+（GPIO12）に3V3への1.5KΩプルアップR13が実装、D-側R10はNC、と確定。これはdevice用FSプルアップでありhostモードを阻害する。同一基板の第一者実機レポート（qsantos.fr, 2025-11-21）と一致。v0.2の「基板が終端を吸収する見込み」は誤りのため撤回し、R13除去を全機能の物理前提として最優先化。E9とは無関係と明記。 |
| クロック規定の精緻化（4.3） | 「120/240MHzでなければ動作しない」は簡略化。要件はPIOのUSBサンプルクロック（FS 48MHz/LS 6MHz）への整数分周。240MHzは48MHzの整数倍で最安定、150MHz既定は不適、120MHzは慣例的代替、と精密化。 |
| composite列挙リスクの追加（8.2, 19） | 8BitDo Wireless Adapter 2等のcomposite/動的列挙デバイスでRP2350 PIOホストのdescriptor読取り失敗報告（CircuitPython #10760）。Report ID必須化の根拠を補強し新規リスクとして明示。 |
| BOMの訂正（21） | R13除去のはんだ作業が前提のため「抵抗・工具不要」を訂正。はんだ工具を必須、15KΩを任意で追加。 |
| ファイル名のバージョン非依存化（本書） | 版管理は本文Version欄＋改訂履歴＋gitで行う方針。ファイル名から版番号を除去。 |
| 固定バージョンのビルド検証（14.1関連） | gcc-arm 14.2.Rel1 / cmake 3.31.12 / Pico SDK 2.1.1 / Pico-PIO-USB 0.7.2 / TinyUSB(SDK同梱) でRP2350向けUF2ビルド通過を確認（実機動作確認は0.1節0以降）。詳細は 01-pinned-versions.md。 |

### v0.4 追加根拠

| 変更項目 | 根拠 |
|---|---|
| R13 除去の実機実証（13.2, 0.1, 22.3） | Debug+CDC で除去前 `host_mounted=0` → 除去後 8BitDo を列挙し NKRO 解析・打鍵追従。R13 が原因と確定、240MHz/PIO/配線健全も裏付け（00-board-investigation.md）。 |
| Report protocol 強制（8.2, リスク） | TinyUSB ホスト HID 既定は Boot。ドングルは Boot 指定を無視し RID 0x0C NKRO 送出（動作）、有線 8BitDo は Boot に従い RID 無し Boot 送出 → RID 付き NKRO 前提解析と不整合で全 fail。Report protocol を明示強制し記述子どおりの送出に統一、ドングル/有線とも NKRO 経路で動作確認（00-dongle-investigation.md）。NKRO 出力は引き続き対象外（6 キー Boot へ丸め: 7.2/8.3）。 |
