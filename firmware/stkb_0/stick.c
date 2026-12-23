// Copyright 2026 Contents Creation (@Contents-Creation)
// SPDX-License-Identifier: GPL-2.0-or-later
// スティック:ADC読み取り → ノイズ取り → 中心 → 範囲 → 出力
//   アナログ:好みの反転 → 遊び → 感度 → ゲームパッドの軸
//   WASD  :倒した量と向きそのもので判定(遊び・感度・好みの反転は使わない。方向ごとのキーで決まるため)
//   マウス:好みの反転 → 遊び → 倒した量をカーソルの速さに(感度は速さにかける)
#include "stkb_0.h"
#include "analog.h"
#include "joystick.h"
#include "host.h"
#include "mousekey.h"
#ifdef DYNAMIC_KEYMAP_ENABLE
#    include "dynamic_keymap.h"
#endif
#include <math.h>

joystick_config_t joystick_axes[JOYSTICK_AXIS_COUNT] = {
    JOYSTICK_AXIS_VIRTUAL, // X
    JOYSTICK_AXIS_VIRTUAL, // Y
};

#define FULL 1000 // 倒し具合の最大(パーミル)

static uint8_t     mode = STICK_MODE_ANALOG;
static const pin_t pins[2] = {STICK_X_PIN, STICK_Y_PIN};
static const bool  hw_invert[2] = {STICK_INVERT_X, STICK_INVERT_Y}; // 基板の向き(固定)
static bool        uinvert[2];               // 好みの反転(アナログのときだけ使う)
static int32_t     deadzone;                 // パーミル
static int32_t     sensitivity;              // %
static int32_t     wasd_on, wasd_off;        // パーミル
static uint16_t    key_up, key_left, key_down, key_right;
static bool        calibrating = false;
static int32_t     center[2];
static int32_t     span_pos[2], span_neg[2]; // 中心から最大まで(12bitの値)。動かすと広がる
static int32_t     filt16[2];                // 平滑化した値×16
static int32_t     raw_last[2];
static int16_t     out[2];                   // 出力 -1000〜1000(上・左がマイナス)。WASDのときは倒した量そのもの
static int16_t     pos[2];                   // 倒した位置 -1000〜1000(好みの反転のあと、遊びをかける前。設定画面の表示用)
static int8_t      wasd_dir = -1;            // -1=なし, 0=上 から時計回りに0〜7
static uint16_t    last_ms;
static float       mouse_acc[2];             // マウス:1点に満たない動きをためておく
static uint16_t    mouse_ms;

static int32_t read_avg(pin_t pin) {
    uint32_t sum = 0;
    for (int i = 0; i < 4; i++) sum += analogReadPin(pin);
    return sum / 4;
}

static int32_t measure_center(int a) {
    uint32_t sum = 0;
    for (int i = 0; i < 32; i++) {
        sum += read_avg(pins[a]);
        wait_us(200);
    }
    return sum / 32;
}

static void wasd_set_dir(int8_t d);

/* 保存された好みの設定を反映する(起動時・設定が変わったとき) */
void stick_apply_prefs(void) {
    const stkb_prefs_t *p = settings_prefs();
    wasd_set_dir(-1); // キーが変わるかもしれないので、押しているWASDを離す
    uinvert[0]  = !!(p->invert & INVERT_X);
    uinvert[1]  = !!(p->invert & INVERT_Y);
    deadzone    = p->deadzone * 10;
    sensitivity = p->sensitivity;
    wasd_on     = p->wasd_on * 10;
    wasd_off    = p->wasd_off * 10;
    key_up      = p->wasd_keys[0];
    key_left    = p->wasd_keys[1];
    key_down    = p->wasd_keys[2];
    key_right   = p->wasd_keys[3];
    stick_set_mode(p->mode);
}

/* 中心と範囲:調整済みなら保存値を使う。
 * 挿したときにもう一度中心を測り、保存値に近ければ測った値(その日の状態に合わせる)、
 * 大きくずれていれば(挿すときにスティックに触っていたなど)保存値を使う */
void stick_init(void) {
    const stkb_calib_t *c = settings_calib();
    for (int a = 0; a < 2; a++) {
        int32_t m = measure_center(a);
        if (c->valid) {
            int32_t diff = m - c->center[a];
            if (diff < 0) diff = -diff;
            center[a]   = diff <= STICK_CENTER_TOLERANCE ? m : c->center[a];
            span_pos[a] = c->span_pos[a];
            span_neg[a] = c->span_neg[a];
        } else {
            center[a]   = m;
            span_pos[a] = STICK_RANGE_MIN;
            span_neg[a] = STICK_RANGE_MIN;
        }
        filt16[a] = center[a] * 16;
    }
    stick_apply_prefs();
}

/* ---- 調整(出荷前):設定画面から使う予定 ----
 * 始める:手を離した状態で中心を測り、範囲を小さくする → スティックを端まで何周か回す → 終える(保存) */
void stick_calib_begin(void) {
    for (int a = 0; a < 2; a++) {
        center[a]   = measure_center(a);
        filt16[a]   = center[a] * 16;
        span_pos[a] = STICK_CALIB_SPAN_START;
        span_neg[a] = STICK_CALIB_SPAN_START;
    }
    calibrating = true;
}

bool stick_calib_end(bool save) {
    calibrating = false;
    if (!save) {
        stick_init(); // やめたときは元に戻す
        return true;
    }
    stkb_calib_t c = *settings_calib();
    c.version = CALIB_VERSION;
    c.valid   = 1;
    for (int a = 0; a < 2; a++) {
        // 範囲は少しだけ内側にする(端まで倒せば確実に100%になるように)
        c.center[a]   = center[a];
        c.span_pos[a] = span_pos[a] * (100 - STICK_CALIB_MARGIN) / 100;
        c.span_neg[a] = span_neg[a] * (100 - STICK_CALIB_MARGIN) / 100;
        if (c.span_pos[a] < STICK_CALIB_SPAN_MIN || c.span_neg[a] < STICK_CALIB_SPAN_MIN) {
            stick_init(); // 回し方が足りない:保存しない
            return false;
        }
    }
    *settings_calib() = c;
    settings_save_now();
    stick_init();
    return true;
}

bool stick_calibrating(void) {
    return calibrating;
}

/* 調整値を消す(未調整に戻す)。初期化では消えないので、これは調整し直すとき用 */
void stick_calib_clear(void) {
    settings_calib()->valid = 0;
    settings_save_now();
    stick_init();
}

/* ---- WASD ---- */
// 方向(上=0から時計回り)ごとに押すキー。押すキーは設定で変えられる
static void dir_keys(int8_t d, uint16_t k[2]) {
    static const uint8_t v[8] = {1, 1, 0, 2, 2, 2, 0, 1};  // 0=なし 1=上 2=下
    static const uint8_t h[8] = {0, 2, 2, 2, 0, 1, 1, 1};  // 0=なし 1=左 2=右
    k[0] = v[d] == 1 ? key_up : v[d] == 2 ? key_down : KC_NO;
    k[1] = h[d] == 1 ? key_left : h[d] == 2 ? key_right : KC_NO;
}

static bool dir_has(int8_t d, uint16_t kc) {
    if (d < 0 || kc == KC_NO) return false;
    uint16_t k[2];
    dir_keys(d, k);
    return k[0] == kc || k[1] == kc;
}

// 修飾+キー(Ctrl+W など)の修飾キー部分(8bitの形)
static uint8_t key_mods(uint16_t kc) {
    if (!IS_QK_MODS(kc)) return 0;
    uint8_t m = QK_MODS_GET_MODS(kc);
    return (m & 0x10) ? (uint8_t)((m & 0x0F) << 4) : (m & 0x0F);
}

static uint8_t dir_mods(int8_t d) {
    if (d < 0) return 0;
    uint16_t k[2];
    dir_keys(d, k);
    return key_mods(k[0]) | key_mods(k[1]);
}

// マクロは倒したときに1回送る(離すときは何もしない)
static void key_press(uint16_t kc) {
    if (IS_QK_MACRO(kc)) {
#ifdef DYNAMIC_KEYMAP_ENABLE
        dynamic_keymap_macro_send(kc - QK_MACRO);
#endif
        return;
    }
    register_code(IS_QK_MODS(kc) ? QK_MODS_GET_BASIC_KEYCODE(kc) : kc);
}

static void key_release(uint16_t kc) {
    if (IS_QK_MACRO(kc)) return;
    unregister_code(IS_QK_MODS(kc) ? QK_MODS_GET_BASIC_KEYCODE(kc) : kc);
}

// 修飾キーは2方向で同じものを使うことがある(斜めで Ctrl+W と Ctrl+A など)ので、まとめて押す/離す
static void wasd_set_dir(int8_t d) {
    if (d == wasd_dir) return;
    uint16_t k[2];
    uint8_t  old_m = dir_mods(wasd_dir), new_m = dir_mods(d);
    if (wasd_dir >= 0) {
        dir_keys(wasd_dir, k);
        for (int i = 0; i < 2; i++) {
            if (k[i] != KC_NO && !dir_has(d, k[i])) key_release(k[i]);
        }
    }
    if (old_m & ~new_m) unregister_mods(old_m & ~new_m);
    if (new_m & ~old_m) register_mods(new_m & ~old_m);
    int8_t prev = wasd_dir;
    wasd_dir    = d; // マクロを送っている間に呼ばれても二重にならないよう、先に変える
    if (d >= 0) {
        dir_keys(d, k);
        for (int i = 0; i < 2; i++) {
            if (k[i] != KC_NO && !dir_has(prev, k[i])) key_press(k[i]);
        }
    }
}

static void wasd_update(float mag) {
    if (wasd_dir < 0 && mag < wasd_on) return;
    if (wasd_dir >= 0 && mag < wasd_off) {
        wasd_set_dir(-1);
        return;
    }
    // 角度:上=0°、時計回り(out は倒した向きそのもの)
    float deg = atan2f((float)out[0], (float)-out[1]) * (180.0f / (float)M_PI);
    if (deg < 0) deg += 360.0f;
    if (wasd_dir >= 0) {
        // 今の方向から ±(22.5+8)° 以内なら変えない(境目でパタパタしないように)
        float diff = fabsf(deg - wasd_dir * 45.0f);
        if (diff > 180.0f) diff = 360.0f - diff;
        if (diff <= 30.5f) return;
    }
    wasd_set_dir((int8_t)((int)((deg + 22.5f) / 45.0f) % 8));
}

/* マウス:倒した量に合わせてカーソルを動かす。少し倒したときはゆっくり(細かく合わせられるように) */
static void mouse_update(const int32_t *n, float mag) {
    uint16_t dt = timer_elapsed(mouse_ms);
    if (dt < STICK_MOUSE_INTERVAL) return;
    mouse_ms = timer_read();
    if (dt > 50) dt = 50; // 久しぶりに呼ばれたときに飛ばないように
    float u = 0;
    if (mag > deadzone) {
        u = (mag - deadzone) / (FULL - deadzone);
        if (u > 1) u = 1;
    }
    if (u <= 0) {
        mouse_acc[0] = mouse_acc[1] = 0;
        return;
    }
    float speed = (float)STICK_MOUSE_SPEED * sensitivity / 100 * (0.25f * u + 0.75f * u * u); // 点/秒
    int8_t d[2];
    for (int a = 0; a < 2; a++) {
        mouse_acc[a] += n[a] / mag * speed * dt / 1000.0f;
        if (mouse_acc[a] > 127) mouse_acc[a] = 127;
        if (mouse_acc[a] < -127) mouse_acc[a] = -127;
        d[a] = (int8_t)mouse_acc[a];
        mouse_acc[a] -= d[a];
    }
    if (d[0] || d[1]) {
        report_mouse_t r = mousekey_get_report(); // クリックのキーを押したままでも離れないように、ボタンの状態は合わせる
        r.x = d[0];
        r.y = d[1];
        host_mouse_send(&r);
    }
}

/* ---- メイン処理(約1msごと) ---- */
void stick_task(void) {
    if (timer_elapsed(last_ms) < 1) return;
    last_ms = timer_read();

    int32_t n[2];
    for (int a = 0; a < 2; a++) {
        int32_t raw = read_avg(pins[a]);
        raw_last[a] = raw;
        filt16[a] += (raw * 16 - filt16[a]) / 4;
        int32_t v = filt16[a] / 16 - center[a];
        if (hw_invert[a]) v = -v; // 範囲は基板の向きで覚える(好みの反転を切り替えても範囲がずれないように)
        if (v > span_pos[a]) span_pos[a] = v;
        if (-v > span_neg[a]) span_neg[a] = -v;
        n[a] = v >= 0 ? v * FULL / span_pos[a] : v * FULL / span_neg[a];
    }

    float mag = sqrtf((float)(n[0] * n[0] + n[1] * n[1]));
    if (mode == STICK_MODE_WASD) {
        // 倒した量と向きそのもの(入力位置・解除位置はこの量で判定する)
        for (int a = 0; a < 2; a++) out[a] = pos[a] = (int16_t)(n[a] > FULL ? FULL : n[a] < -FULL ? -FULL : n[a]);
        if (!calibrating) wasd_update(mag);
    } else {
        for (int a = 0; a < 2; a++) if (uinvert[a]) n[a] = -n[a];
        for (int a = 0; a < 2; a++) pos[a] = (int16_t)(n[a] > FULL ? FULL : n[a] < -FULL ? -FULL : n[a]);

        // 遊び(円形)。遊びの外側を0〜100%に引き伸ばす
        float om = 0;
        if (mag <= deadzone) {
            out[0] = out[1] = 0;
        } else {
            om = (mag - deadzone) * FULL / (FULL - deadzone);
            if (mode != STICK_MODE_MOUSE) om = om * sensitivity / 100; // 感度:100%より上なら少し倒しただけで端まで届く(マウスは速さにかける)
            if (om > FULL) om = FULL;
            for (int a = 0; a < 2; a++) {
                float o = n[a] * om / mag;
                if (o > FULL) o = FULL;
                if (o < -FULL) o = -FULL;
                out[a] = (int16_t)o;
            }
        }

        if (mode == STICK_MODE_MOUSE) {
            if (!calibrating) mouse_update(n, mag);
        } else if (!calibrating) { // 調整中は出力しない
            joystick_set_axis(0, (int32_t)out[0] * JOYSTICK_MAX_VALUE / FULL);
            joystick_set_axis(1, (int32_t)out[1] * JOYSTICK_MAX_VALUE / FULL);
            joystick_flush();
        }
    }

#ifdef CONSOLE_ENABLE
    static uint16_t last_print;
    if (timer_elapsed(last_print) >= 500) {
        last_print = timer_read();
        uprintf("raw x=%4d y=%4d | center %4d,%4d | range x -%d +%d  y -%d +%d | out %5d,%5d | %s | calib %s%s\n",
                (int)raw_last[0], (int)raw_last[1], (int)center[0], (int)center[1],
                (int)span_neg[0], (int)span_pos[0], (int)span_neg[1], (int)span_pos[1],
                (int)out[0], (int)out[1], mode == STICK_MODE_ANALOG ? "analog" : mode == STICK_MODE_WASD ? "wasd" : "mouse",
                settings_calib()->valid ? "saved" : "none", calibrating ? " (calibrating)" : "");
    }
#endif
}

void stick_set_mode(uint8_t m) {
    if (m == mode) return;
    if (mode == STICK_MODE_WASD) wasd_set_dir(-1);
    if (calibrating) {
        // 調整中は出力しない
    } else if (mode == STICK_MODE_ANALOG) {
        joystick_set_axis(0, 0);
        joystick_set_axis(1, 0);
        joystick_flush();
    }
    mouse_acc[0] = mouse_acc[1] = 0;
    mode = m;
    if (settings_prefs()->mode != m) {
        settings_prefs()->mode = m; // モードは保存して、次に挿したときも同じにする
        settings_save_later();
    }
}

uint8_t stick_get_mode(void) {
    return mode;
}

int16_t stick_get_raw(uint8_t a) {
    return raw_last[a];
}

int16_t stick_get_out(uint8_t a) {
    return out[a];
}

int16_t stick_get_pos(uint8_t a) {
    return pos[a];
}
