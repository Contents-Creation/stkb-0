// Copyright 2026 Contents Creation (@Contents-Creation)
// SPDX-License-Identifier: GPL-2.0-or-later
#include "stkb_0.h"
#include "ws2812.h"

// 明るさは保存された設定(0〜255)
#define SCALE(c) ((uint8_t)(((uint16_t)(c) * settings_prefs()->led_brightness) / 255))

static bool led_ready = false;
static bool led_hold  = false; // 書き込みモード直前の赤は、送り直しで上書きしない

// 書き込みモードの待ち時間と通常起動の両方から呼ばれるので、初期化は1回だけ
void status_led_init(void) {
    if (led_ready) return;
    ws2812_init();
    led_ready = true;
}

static void set_color(uint8_t r, uint8_t g, uint8_t b) {
    ws2812_set_color(0, SCALE(r), SCALE(g), SCALE(b));
    ws2812_flush();
}

void status_led_off(void) {
    set_color(0, 0, 0);
}

// 書き込みモード待ち:白の点滅(色は販売前に決める)
void status_led_boot_blink(bool on) {
    if (on) set_color(255, 255, 255);
    else    set_color(0, 0, 0);
}

// 書き込みモード直前:赤
void status_led_boot_enter(void) {
    led_hold = true;
    set_color(255, 0, 0);
}

// 調整中は点滅。それ以外は、今の色を一定の間隔で送り直す(ランプの表示を保つため)
void status_led_task(void) {
    static uint16_t last, refresh;
    static bool     blinking = false, on = false;
    if (led_hold) return;
    if (!stick_calibrating()) {
        if (blinking) {
            blinking = false;
            status_led_update();
            refresh = timer_read();
        } else if (timer_elapsed(refresh) >= STATUS_LED_REFRESH_MS) {
            refresh = timer_read();
            status_led_update_color();
        }
        return;
    }
    blinking = true;
    if (timer_elapsed(last) < 300) return;
    last = timer_read();
    on   = !on;
    if (on) status_led_update_color();
    else    status_led_off();
}

void status_led_update(void) {
    if (stick_calibrating()) return; // 点滅はstatus_led_taskで
    status_led_update_color();
}

// 色合い・鮮やかさ(0〜255)からRGBへ(明るさは最大。共通の明るさは set_color でかける)
static void hs_to_rgb(uint8_t h, uint8_t s, uint8_t *r, uint8_t *g, uint8_t *b) {
    uint16_t region = h / 43, rem = (h - region * 43) * 6;
    uint8_t  p = (255 * (255 - s)) >> 8;
    uint8_t  q = (255 * (255 - ((s * rem) >> 8))) >> 8;
    uint8_t  t = (255 * (255 - ((s * (255 - rem)) >> 8))) >> 8;
    switch (region) {
        case 0: *r = 255; *g = t; *b = p; break;
        case 1: *r = q; *g = 255; *b = p; break;
        case 2: *r = p; *g = 255; *b = t; break;
        case 3: *r = p; *g = q; *b = 255; break;
        case 4: *r = t; *g = p; *b = 255; break;
        default: *r = 255; *g = p; *b = q; break;
    }
}

void status_led_update_color(void) {
    const stkb_profiles_t *pr = settings_profiles();
    const stkb_profile_t  *p  = &pr->p[pr->active];
    if (p->lamp_mode == LAMP_FIXED) {
        uint8_t r, g, b;
        hs_to_rgb(p->hue, p->sat, &r, &g, &b);
        set_color(r, g, b); // プロファイルの色
    } else if (stick_get_mode() == STICK_MODE_ANALOG) {
        set_color(0, 80, 255);    // 青:アナログ
    } else if (stick_get_mode() == STICK_MODE_WASD) {
        set_color(0, 255, 60);    // 緑:WASD
    } else {
        set_color(150, 0, 255);   // 紫:マウス
    }
}
