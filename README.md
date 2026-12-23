# STKB-0

**Stick and Keys** — 左手用の入力デバイス「STKB-0」のファームウェアと設定ツールです。

STKB-0 は、12個のキー（横3列×縦4段）、小指側の3キー、親指側のキー（T2）、押し込みのできるアナログスティック、状態ランプを1つにまとめた左手用のデバイスです。パソコンにつなぐと、キーボードとゲームパッドとして使えます。

- 作者：Contents Creation
- ライセンス：GPL-2.0-or-later（[ライセンス](#ライセンス)）

English summary is at the [end of this page](#english).

---

## 設定ツール

キーの割り当て、スティックの使い方、マクロ、プロファイルは、ブラウザの設定ツールで変えられます。変えた内容は、すぐ本体に保存されます。

**https://contents-creation.github.io/stkb-0/**

- パソコンの **Google Chrome** か **Microsoft Edge** で開いてください（WebHID を使うため、ほかのブラウザやスマートフォンでは使えません）。
- 本体なしで画面を見るときは、URLの末尾に `#demo` を付けてください。
- インターネットにつながっていなくても使えます。`config-tool/stkb-0_config.html` をダウンロードして、Chrome か Edge で開いてください（このファイル1つで動きます）。
- Linux では、WebHID で本体にアクセスするための権限の設定（udev ルール）が必要です。

既製の [VIA](https://usevia.app) でも、キーの割り当てとスティックの設定を変えられます。VIA の「Design」タブで `firmware/stkb-0_via-definition.json` を読み込んでください。

## 本体の使い方

| 場所 | 初期のキー |
|---|---|
| 12キー（上の段から左→右） | `1` `2` `3` / `4` `5` `6` / `7` `8` `9` / `0` `-` `=` |
| 小指側（上から） | Shift / Ctrl / Alt |
| 親指側（T2） | Tab |
| スティックの押し込み | Z |

スティックは、設定ツールで3つの使い方から選べます。

| モード | 動き | ランプの色 |
|---|---|---|
| ゲームパッドモード | ゲームパッドのスティック（X軸・Y軸）として入力します | 青 |
| キーボードモード | 倒した方向に設定したキー（初期は W / A / S / D）を入力します | 緑 |
| マウスモード | 倒した方向にマウスのカーソルを動かします | 紫 |

ゲームパッドを使えない機器やソフトでは、キーボードモードを使ってください。

## ファームウェアの書き込み

できあがったファームウェアは `firmware/stkb-0_fw-via.uf2` です。

1. 本体を **書き込みモード** にします（どちらかの方法で）。
   - 設定ツールの歯車 → 「情報」 → 「更新モードにする」
   - **K1（左上）・K12（右下）・T2 の3つを押したまま** USB ケーブルを挿し、そのまま5秒押し続ける（待っている間はランプが白く点滅し、書き込みモードに入る直前に赤く光ります。途中で離すと普通に起動します）
2. パソコンに「RPI-RP2」というドライブが出ます。
3. `stkb-0_fw-via.uf2` をそのドライブにコピーします。コピーが終わると、本体が自動で再起動します。

ファームウェアを書き込んでも、キーの割り当てや設定は消えません。

## ソースからビルドする

ファームウェアは [QMK](https://qmk.fm) で作っています。

1. QMK の環境を用意します（[QMK の手順](https://docs.qmk.fm/newbs_getting_started)。Windows は QMK MSYS）。
2. `firmware/stkb_0/` を、`qmk_firmware/keyboards/stkb_0/` にコピーします。
3. 次のコマンドでビルドします。

   ```
   qmk compile -kb stkb_0 -km via
   ```

4. できた `stkb_0_via.uf2` を、上の手順で書き込みます。

設定ツールはビルド不要です（HTMLファイル1つ、外部の読み込みなし）。画面の文章に新しい文字を足したときは、`config-tool/stkb-0_font-subset.py` で埋め込みの書体を作り直します（使い方はファイルの先頭に書いてあります）。

## ファイル

```
config-tool/
  stkb-0_config.html            設定ツール(HTMLファイル1つ)
  stkb-0_font-subset.py         設定ツールに埋め込む書体を作り直す道具
firmware/
  stkb-0_fw-via.uf2             ファームウェア(書き込み用)
  stkb-0_via-definition.json    VIA 用の定義ファイル
  stkb-0_fw-breadboard.uf2      開発用(ブレッドボードでの試験用)
  stkb_0/                       ファームウェアのソース(QMK のキーボード)
    keyboard.json               名前・USB・ピン・キーの配置
    config.h                    スティック・ランプ・書き込みモードの設定
    stkb_0.c / stkb_0.h         起動時の処理、書き込みモード、プロファイルの切り替え
    stick.c                     スティックの読み取りと出力
    status_led.c                状態ランプ
    settings.c / settings.h     本体への保存
    via_custom.c                設定ツール・VIA とのやりとり
    keymaps/via/                出荷用(VIA 有効)
    keymaps/default/            初期のキー配置
    keymaps/breadboard/         開発用
```

## 設定ツールと本体のやりとり（開発者向け）

設定ツールと本体は、VIA と同じ Raw HID（usage page `0xFF60`、32バイト）でやりとりします。キーの割り当てとマクロは VIA の標準の命令、STKB-0 独自の設定は VIA の「カスタム値」命令（set `0x07` / get `0x08` / save `0x09`、チャンネル `0`）を使います。

`data = [命令, 0, 値の番号, 値...]`。2バイトの値は `[上位, 下位]` の順です。値を変えると約1秒後に本体へ保存されます。

| 番号 | 中身 | 値 |
|---|---|---|
| 1 | スティックのモード | 0=ゲームパッド 1=キーボード 2=マウス |
| 2 | 反応しない範囲 | %（0〜50） |
| 3 | 感度 | %（50〜250） |
| 4 / 5 | 左右反転 / 上下反転 | 0 / 1 |
| 6 / 7 | キーボードモードの入力位置 / 解除位置 | %（10〜95 / 5〜入力位置−5） |
| 8 | ランプの明るさ | 0〜255 |
| 9〜12 | キーボードモードのキー（上・左・下・右） | キーコード（2バイト） |
| 20 | スティックの調整（書くだけ） | 1=始める 2=保存して終える 3=やめる 4=調整値を消す |
| 21 | 調整の状態（読むだけ） | 文字列（UTF-8） |
| 30 | 初期化（書くだけ） | 1=キー割り当てと設定を初期値に（スティックの調整値は残る） |
| 31 | 書き込みモードへ（書くだけ） | 1 |
| 40 | ライブ値（読むだけ） | rawX, rawY, 出力X, 出力Y（各2バイト）、モード、状態、使っているプロファイル、倒した位置X, Y（各2バイト。反応しない範囲をかける前。v0.9.8から） |
| 41 | 押されているキーの知らせ（書くだけ） | 1=始める（3秒書き直さないと止まる） 0=止める。本体から `[0xEE, 'K', 上位, 中位, 下位]`（bit0=K1〜bit16=K17）が届く |
| 50 | 使っているプロファイル | 0〜3 |
| 51 | 切り替えで使うプロファイル | bit0〜3 = プロファイル1〜4 |
| 52 | プロファイルの切り替え方 | 0=キーに割り当てたときだけ 1=同時押し 2=長押し |
| 53〜55 | 同時押しのキー | 列+1（1=K1〜17=K17）、0=使わない |
| 56 / 57 | 長押しのキー / 時間 | 列+1 / 0.1秒単位（3〜30） |
| 58 / 59 | 使っているプロファイルのランプ | 0=モードの色 1=プロファイルの色 / [色合い, 鮮やかさ] |
| 60 | プロファイルのコピー（書くだけ） | 写す先（0〜3） |
| 61〜64 | プロファイル1〜4のランプ | [決め方, 色合い, 鮮やかさ, スティックのモード] |
| 65〜68 | プロファイル1〜4を切り替えで使う | 0 / 1 |

## 不具合・質問

GitHub の [Issues](https://github.com/Contents-Creation/stkb-0/issues) にお寄せください。

## ライセンス

Copyright (c) 2026 Contents Creation

ファームウェアと設定ツールは、**GNU General Public License v2.0 以降（GPL-2.0-or-later）** で公開しています。全文は [LICENSE](LICENSE) にあります。ファームウェアは [QMK Firmware](https://github.com/qmk/qmk_firmware)（GPL-2.0-or-later）の上で動きます。

設定ツールには、書体 [Noto Sans JP](https://fonts.google.com/noto/specimen/Noto+Sans+JP)（Copyright 2014-2021 Adobe, with Reserved Font Name 'Source'）の一部を埋め込んでいます。この書体は [SIL Open Font License 1.1](https://openfontlicense.org) で配布されています。

---

## English

**STKB-0** ("Stick and Keys") is a left-hand input device by Contents Creation: 12 keys (3 columns × 4 rows), 3 pinky keys, a thumb key (T2), an analog stick with push button, and a status lamp. It works as a keyboard and a gamepad.

- **Config tool**: https://contents-creation.github.io/stkb-0/ (Chrome or Edge on a computer; uses WebHID). Add `#demo` to the URL to try it without the device. You can also download `config-tool/stkb-0_config.html` and open it locally. VIA also works with `firmware/stkb-0_via-definition.json`.
- **Stick modes**: gamepad (blue), keyboard — tilt to press keys, W/A/S/D by default (green), mouse (purple).
- **Flashing**: enter bootloader mode from the config tool (gear → Info → update mode), or hold K1 (top left), K12 (bottom right) and T2 while plugging in the USB cable, and keep holding for 5 seconds. Copy `firmware/stkb-0_fw-via.uf2` to the `RPI-RP2` drive. Your settings are kept.
- **Build**: copy `firmware/stkb_0/` to `qmk_firmware/keyboards/stkb_0/` and run `qmk compile -kb stkb_0 -km via`.
- **Issues**: please use [GitHub Issues](https://github.com/Contents-Creation/stkb-0/issues).
- **License**: GPL-2.0-or-later. Copyright (c) 2026 Contents Creation. The config tool embeds a subset of Noto Sans JP (SIL Open Font License 1.1).
