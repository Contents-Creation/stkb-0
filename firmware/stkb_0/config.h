// Copyright 2026 Contents Creation (@Contents-Creation)
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

/* ---- ADC ---- */
#define ADC_RESOLUTION 12            // RP2040の12bitをそのまま使う

/* ---- スティック ---- */
#define STICK_X_PIN GP27             // ADC1(基板では左右がこちら。12-14の実機確認で、GP26=上下と分かった)
#define STICK_Y_PIN GP26             // ADC0
#define STICK_INVERT_X false         // 実機で向きを見て合わせる
#define STICK_INVERT_Y false
#define STICK_RANGE_MIN 600          // 未調整のときの範囲(12bitの値で中心から±600)。動かすと自動で広がる
#define STICK_CENTER_TOLERANCE 250   // 調整済みのとき:挿した瞬間に測った中心が保存値からこれ以上ずれていたら保存値を使う
#define STICK_CALIB_SPAN_START 100   // 調整を始めたときの範囲(回すと広がる)
#define STICK_CALIB_SPAN_MIN 300     // 調整でこれより狭い範囲しか取れなければ保存しない(回し方が足りない)
#define STICK_CALIB_MARGIN 3         // 調整で取れた範囲を何%内側にするか(端で確実に100%になるように)

/* ---- 好みの設定の初期値(本体に保存され、設定画面で変えられる。初期化でこの値に戻る) ---- */
#define STICK_DEADZONE_DEFAULT 15    // 遊び(%)。Alpsの復帰精度±5°対策
#define STICK_SENSITIVITY_DEFAULT 100 // 感度(%)
#define STICK_WASD_ON_DEFAULT 45     // WASD:この倒し具合(%)で押す
#define STICK_WASD_OFF_DEFAULT 33    // WASD:ここまで戻ったら離す
#define STICK_MOUSE_SPEED 1600       // マウス:端まで倒したときのカーソルの速さ(感度100%で、1秒あたりの点の数)
#define STICK_MOUSE_INTERVAL 8       // マウス:カーソルを送る間隔(ms)

/* ---- ゲームパッド ---- */
#define JOYSTICK_AXIS_COUNT 2
#define JOYSTICK_BUTTON_COUNT 8
#define JOYSTICK_AXIS_RESOLUTION 10  // -511〜511

/* ---- 状態LED ---- */
#define WS2812_DI_PIN GP14
#define WS2812_LED_COUNT 1
#define WS2812_PIO_USE_PIO1
#define STATUS_LED_BRIGHTNESS_DEFAULT 40 // 0〜255(控えめ)
#define STATUS_LED_REFRESH_MS 1000      // 今の色を送り直す間隔(ミリ秒)

/* ---- 書き込みモード:K1+K12+T2を押したままUSBを挿し、5秒押し続ける(設定は消さない) ---- */
#define BOOTMAGIC_ROW 0
#define BOOTMAGIC_COLUMN 0           // K1
#define BOOTMAGIC_COLUMN_2 11        // K12
#define BOOTMAGIC_COLUMN_3 15        // K16(T2)
#define BOOTMAGIC_HOLD_MS 5000       // 押し続ける時間
#define BOOTMAGIC_BLINK_MS 250       // 待っている間の点滅の速さ
#define BOOTMAGIC_DEBOUNCE_MS 10

/* ---- 本体への保存(wear leveling) ---- */
#define EECONFIG_KB_DATA_SIZE 64          // settings.hのstkb_settings_tと同じ大きさ
#define EECONFIG_KB_DATA_VERSION 0x53544B30 // 固定("STK0")。中身の版はsettings.hで管理する

/* ---- プロファイル(v0.9から):保存領域の末尾128バイトを使う(settings.h)。マクロの容量はその分減る ---- */
#define DYNAMIC_KEYMAP_LAYER_COUNT 4      // 4つのプロファイル=レイヤー0〜3
#define DYNAMIC_KEYMAP_EEPROM_MAX_ADDR 3967 // 保存領域4096バイト − 1 − 128(STKB_PROFILE_EEPROM_SIZE)。数式はQMKの道具が読めないので数で書く

/* ---- マクロ(VIAのマクロ。設定画面の「マクロ」で作る) ----
 * ゲームは速すぎる入力を取りこぼすことがあるので、キーを押して離すまでと、手順と手順の間を少しあける。
 * 値は仮(実機で決める)。記録したマクロは、記録した間隔(待つ)がこれに足される */
#define TAP_CODE_DELAY 10                 // キーを押してから離すまで(ms)
#define DYNAMIC_KEYMAP_MACRO_DELAY 10     // マクロの手順と手順の間(ms)

/* ---- ファームの版(設定画面に表示する。0x00MMmmpp = 版 MM.mm.pp)。keyboard.jsonのdevice_versionとそろえる ---- */
#define VIA_FIRMWARE_VERSION 0x00000909   // v0.9.9
