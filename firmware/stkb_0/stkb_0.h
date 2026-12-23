// Copyright 2026 Contents Creation (@Contents-Creation)
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "quantum.h"
#include "settings.h"

enum stkb_keycodes {
    SK_MODE = QK_KB_0,   // スティックモード切替(アナログ→WASD→マウス→アナログ)
    PF_NEXT,             // 次のプロファイルへ(使うプロファイルの数の中で回る)
    PF_1,                // プロファイル1へ
    PF_2,
    PF_3,
    PF_4,
    PF_PREV,             // 前のプロファイルへ(v0.9.3から。QK_KB_6)
};

void profile_select(uint8_t n); // プロファイルを切り替える(キー割り当て・スティック・ランプ)
void profile_next(void);
void profile_prev(void);
void profile_copy_to(uint8_t to);

enum stick_mode { STICK_MODE_ANALOG = 0, STICK_MODE_WASD = 1, STICK_MODE_MOUSE = 2, STICK_MODE_COUNT };

void    stick_init(void);
void    stick_task(void);
void    stick_set_mode(uint8_t mode);
uint8_t stick_get_mode(void);
void    stick_apply_prefs(void);
void    stick_calib_begin(void);
bool    stick_calib_end(bool save);
bool    stick_calibrating(void);
void    stick_calib_clear(void);
int16_t stick_get_raw(uint8_t a); // ADCの値(12bit)
int16_t stick_get_out(uint8_t a); // 遊び処理後 -1000〜1000
int16_t stick_get_pos(uint8_t a); // 倒した位置(遊びをかける前) -1000〜1000

void stkb_settings_changed(void); // 保存された設定が変わったら呼ぶ(スティックとLEDに反映)

void status_led_init(void);
void status_led_update(void);
void status_led_off(void);
void status_led_boot_blink(bool on);
void status_led_boot_enter(void);
void status_led_task(void);
void status_led_update_color(void);

void via_custom_task(void);
