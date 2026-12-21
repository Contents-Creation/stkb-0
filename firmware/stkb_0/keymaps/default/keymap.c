// Copyright 2026 Contents Creation (@Contents-Creation)
// SPDX-License-Identifier: GPL-2.0-or-later
#include QMK_KEYBOARD_H
#include "stkb_0.h"

// K1〜K12 / 小指側3つ(上から) / T2 / スティック押し込み
// 初期配置(v0.6):小指=Shift・Ctrl・Alt、T2=Tab、押し込み=Z。スティックのモード切替(SK_MODE)は初期では置かない(設定画面・VIAで切り替える)
#define STKB_DEFAULT_LAYOUT LAYOUT( \
        /* 12キー(3列×4段):ホットバー1の初期キー 1〜0・-・=(日本語配列では = の位置は「^」) */ \
        KC_1, KC_2,    KC_3, \
        KC_4, KC_5,    KC_6, \
        KC_7, KC_8,    KC_9, \
        KC_0, KC_MINS, KC_EQL, \
        /* 小指側(上から) */ \
        KC_LSFT, KC_LCTL, KC_LALT, \
        /* 親指 T2 */ \
        KC_TAB, \
        /* スティック押し込み */ \
        KC_Z \
    )

const uint16_t PROGMEM keymaps[][MATRIX_ROWS][MATRIX_COLS] = {
    // プロファイル1〜4(レイヤー0〜3)。初期値は4つとも同じ
    [0] = STKB_DEFAULT_LAYOUT,
    [1] = STKB_DEFAULT_LAYOUT,
    [2] = STKB_DEFAULT_LAYOUT,
    [3] = STKB_DEFAULT_LAYOUT
};
