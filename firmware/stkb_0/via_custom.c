// Copyright 2026 Contents Creation (@Contents-Creation)
// SPDX-License-Identifier: GPL-2.0-or-later
// 設定画面・VIAとのやりとり(VIAの「カスタム値」命令、チャンネル0)
//   data = [命令, チャンネル, 値の番号, 値...]。2バイトの値は [上位, 下位]
//   値の番号の一覧は README.md の「設定ツールと本体のやりとり」と、VIA定義JSON(firmware/stkb-0_via-definition.json)にそろえる
#include "stkb_0.h"

#ifdef VIA_ENABLE
#    include "via.h"
#    include "eeconfig.h"
#    include "raw_hid.h"

enum stkb_value_id {
    id_stkb_mode        = 1,  // 0=アナログ 1=WASD 2=マウス(v0.9.2から)
    id_stkb_deadzone    = 2,  // 遊び %(0〜50)
    id_stkb_sensitivity = 3,  // 感度 %(50〜250。v0.8.3までは200まで)
    id_stkb_invert_x    = 4,  // 0/1
    id_stkb_invert_y    = 5,  // 0/1
    id_stkb_wasd_on     = 6,  // %(10〜95)
    id_stkb_wasd_off    = 7,  // %(5〜90、押す値より小さく)
    id_stkb_led         = 8,  // LEDの明るさ 0〜255
    id_stkb_key_up      = 9,  // WASDのキー(2バイトのキーコード。基本のキーだけ)
    id_stkb_key_left    = 10,
    id_stkb_key_down    = 11,
    id_stkb_key_right   = 12,
    id_stkb_calib       = 20, // 調整:1=始める 2=保存して終える 3=やめる 4=調整値を消す
    id_stkb_calib_state = 21, // 読むだけ:調整の状態(文字列)
    id_stkb_reset       = 30, // 1=初期化(キー割り当てと好みの設定を戻す。調整値は残す)
    id_stkb_bootloader  = 31, // 1=書き込みモードへ
    id_stkb_live        = 40, // 読むだけ:スティックのライブ値(設定画面用)
    id_stkb_key_notify  = 41, // 書くだけ:1=押されているキーを、変わるたびに本体から知らせる(3秒ごとに書き直さないと止まる) 0=止める(v0.9.5から)
    // プロファイル(v0.9から)。56・59は使っているプロファイルの値
    id_stkb_profile      = 50, // 使っているプロファイル 0〜3(書くと切り替わる)
    id_stkb_prof_cycle   = 51, // 切り替えで使うプロファイル(bit0〜3、1〜15)
    id_stkb_prof_method  = 52, // 切り替え方 0=キーだけ 1=同時押し 2=長押し
    id_stkb_prof_combo1  = 53, // 同時押しのキー(列+1、0=使わない)
    id_stkb_prof_combo2  = 54,
    id_stkb_prof_combo3  = 55,
    id_stkb_prof_holdkey = 56, // 長押しのキー(列+1、0=使わない)
    id_stkb_prof_holdtim = 57, // 長押しの時間(0.1秒単位、3〜30)
    id_stkb_lamp_mode    = 58, // ランプ 0=スティックの使い方で変える 1=プロファイルの色
    id_stkb_lamp_color   = 59, // プロファイルの色 [色合い, 鮮やかさ](VIAの color と同じ形)
    id_stkb_prof_copy    = 60, // 書くだけ:使っているプロファイルを、値の番号(0〜3)のプロファイルに写す
    id_stkb_prof_lamp1   = 61, // 61〜64:プロファイル1〜4のランプ [決め方, 色合い, 鮮やかさ, スティックの使い方(読むだけ)](設定画面用)
    id_stkb_prof_lamp4   = 64,
    id_stkb_prof_use1    = 65, // 65〜68:プロファイル1〜4を切り替えで使うか 0/1(51の1bitずつ。VIAのメニュー用)
    id_stkb_prof_use4    = 68,
};

static bool     bootloader_pending = false;
static uint16_t bootloader_ms;
static const char *calib_msg = NULL; // 直前の調整の結果

// 押されているキーの知らせ(設定画面の図で、押したキーを沈ませる。パソコンに何も送らないキーも分かるように)
//   [0xEE, 'K', 押されているキー(bit0=K1〜bit16=K17)の上位・中位・下位]
//   0xEE はVIAの命令にない番号なので、VIAの返事と見分けられる。頼まれたときだけ送るので、VIAなどには届かない
#    define KEY_NOTIFY_ID 0xEE
#    define KEY_NOTIFY_TIMEOUT 3000
static bool     notify_on = false;
static uint32_t notify_until;
static uint32_t notify_last;

static uint8_t clamp8(int v, int lo, int hi) {
    return v < lo ? lo : v > hi ? hi : v;
}

static void put16(uint8_t *p, int16_t v) {
    p[0] = (uint16_t)v >> 8;
    p[1] = (uint16_t)v & 0xFF;
}

// 文字列(UTF-8、最後に0)。入りきらないときは文字の途中で切らない
static void put_str(uint8_t *p, uint8_t room, const char *s) {
    uint8_t n = 0;
    while (s[n] && n + 1 < room) n++;
    if (s[n]) {
        while (n > 0 && ((uint8_t)s[n] & 0xC0) == 0x80) n--; // 続きのバイトなら文字の先頭まで戻る
    }
    for (uint8_t i = 0; i < n; i++) p[i] = s[i];
    p[n] = 0;
}

static void get_value(uint8_t id, uint8_t *v, uint8_t room) {
    const stkb_prefs_t *p = settings_prefs();
    switch (id) {
        case id_stkb_mode: v[0] = stick_get_mode(); break;
        case id_stkb_deadzone: v[0] = p->deadzone; break;
        case id_stkb_sensitivity: v[0] = p->sensitivity; break;
        case id_stkb_invert_x: v[0] = !!(p->invert & INVERT_X); break;
        case id_stkb_invert_y: v[0] = !!(p->invert & INVERT_Y); break;
        case id_stkb_wasd_on: v[0] = p->wasd_on; break;
        case id_stkb_wasd_off: v[0] = p->wasd_off; break;
        case id_stkb_led: v[0] = p->led_brightness; break;
        case id_stkb_key_up:
        case id_stkb_key_left:
        case id_stkb_key_down:
        case id_stkb_key_right: put16(v, p->wasd_keys[id - id_stkb_key_up]); break;
        case id_stkb_calib: v[0] = 0; break;
        case id_stkb_calib_state:
            if (stick_calibrating()) {
                put_str(v, room, "調整中:端まで回す");
            } else if (calib_msg) {
                put_str(v, room, calib_msg);
            } else {
                put_str(v, room, settings_calib()->valid ? "調整済み" : "未調整");
            }
            break;
        case id_stkb_live: {
            // [raw X(2) raw Y(2) 出力X(2) 出力Y(2) モード(1) 状態(1)] 状態:bit0=調整済み bit1=調整中
            put16(&v[0], stick_get_raw(0));
            put16(&v[2], stick_get_raw(1));
            put16(&v[4], stick_get_out(0));
            put16(&v[6], stick_get_out(1));
            v[8] = stick_get_mode();
            v[9] = (settings_calib()->valid ? 1 : 0) | (stick_calibrating() ? 2 : 0);
            v[10] = settings_profiles()->active; // v0.9から
            put16(&v[11], stick_get_pos(0));     // v0.9.8から:倒した位置(遊びをかける前)
            put16(&v[13], stick_get_pos(1));
            break;
        }
        case id_stkb_profile: v[0] = settings_profiles()->active; break;
        case id_stkb_prof_lamp1 ... id_stkb_prof_lamp4: {
            const stkb_profile_t *q = &settings_profiles()->p[id - id_stkb_prof_lamp1];
            v[0] = q->lamp_mode;
            v[1] = q->hue;
            v[2] = q->sat;
            v[3] = id - id_stkb_prof_lamp1 == settings_profiles()->active ? stick_get_mode() : q->mode;
            break;
        }
        case id_stkb_prof_cycle: v[0] = settings_profiles()->cycle; break;
        case id_stkb_prof_use1 ... id_stkb_prof_use4: v[0] = !!(settings_profiles()->cycle & (1 << (id - id_stkb_prof_use1))); break;
        case id_stkb_prof_method: v[0] = settings_profiles()->method; break;
        case id_stkb_prof_combo1:
        case id_stkb_prof_combo2:
        case id_stkb_prof_combo3: v[0] = settings_profiles()->combo[id - id_stkb_prof_combo1]; break;
        case id_stkb_prof_holdkey: v[0] = settings_profiles()->hold_key; break;
        case id_stkb_prof_holdtim: v[0] = settings_profiles()->hold_time; break;
        case id_stkb_lamp_mode: v[0] = settings_profiles()->p[settings_profiles()->active].lamp_mode; break;
        case id_stkb_lamp_color: {
            const stkb_profile_t *q = &settings_profiles()->p[settings_profiles()->active];
            v[0] = q->hue;
            v[1] = q->sat;
            break;
        }
        default: break;
    }
}

static bool set_value(uint8_t id, const uint8_t *v) {
    stkb_prefs_t *p = settings_prefs();
    switch (id) {
        case id_stkb_mode:
            stick_set_mode(v[0] < STICK_MODE_COUNT ? v[0] : STICK_MODE_ANALOG); // 保存もされる
            status_led_update();
            return true;
        case id_stkb_deadzone: p->deadzone = clamp8(v[0], 0, 50); break;
        case id_stkb_sensitivity: p->sensitivity = clamp8(v[0], 50, 250); break;
        case id_stkb_invert_x: p->invert = v[0] ? (p->invert | INVERT_X) : (p->invert & ~INVERT_X); break;
        case id_stkb_invert_y: p->invert = v[0] ? (p->invert | INVERT_Y) : (p->invert & ~INVERT_Y); break;
        case id_stkb_wasd_on:
            p->wasd_on = clamp8(v[0], 10, 95);
            if (p->wasd_off >= p->wasd_on) p->wasd_off = p->wasd_on - 5;
            break;
        case id_stkb_wasd_off: p->wasd_off = clamp8(v[0], 5, p->wasd_on - 5); break;
        case id_stkb_led: p->led_brightness = v[0]; break;
        case id_stkb_key_up:
        case id_stkb_key_left:
        case id_stkb_key_down:
        case id_stkb_key_right: {
            uint16_t kc = (v[0] << 8) | v[1];
            if (!settings_wasd_key_ok(kc)) return true; // 使えないキーは受け付けない
            p->wasd_keys[id - id_stkb_key_up] = kc;
            // 古いファームに戻したときのために、1バイトの方にも入れておく(基本のキーだけ)
            p->wasd_keys_v1[id - id_stkb_key_up] = kc <= KC_EXSEL ? (uint8_t)kc : KC_NO;
            break;
        }
        case id_stkb_calib:
            switch (v[0]) {
                case 1: calib_msg = NULL; stick_calib_begin(); break;
                case 2: calib_msg = stick_calib_end(true) ? "保存しました" : "失敗:回し足りない"; break;
                case 3: stick_calib_end(false); calib_msg = NULL; break;
                case 4: stick_calib_clear(); calib_msg = NULL; break;
            }
            status_led_update();
            return true;
        case id_stkb_reset:
            if (v[0] == 1) {
                eeconfig_init(); // キー割り当て・好みの設定を初期値に(調整値は settings.c で残す)
                calib_msg = NULL;
            }
            return true;
        case id_stkb_profile:
            profile_select(v[0] < PROFILE_COUNT ? v[0] : 0); // 保存もされる
            return true;
        case id_stkb_prof_cycle:
            if (v[0] & 0x0F) settings_profiles()->cycle = v[0] & 0x0F; // 全部オフにはしない
            break;
        case id_stkb_prof_use1 ... id_stkb_prof_use4: {
            stkb_profiles_t *pr  = settings_profiles();
            uint8_t          bit = 1 << (id - id_stkb_prof_use1);
            uint8_t          c   = v[0] ? (pr->cycle | bit) : (pr->cycle & ~bit);
            if (c) pr->cycle = c;
            break;
        }
        case id_stkb_prof_method: settings_profiles()->method = v[0] <= PROFILE_SWITCH_HOLD ? v[0] : PROFILE_SWITCH_KEY; break;
        case id_stkb_prof_combo1:
        case id_stkb_prof_combo2:
        case id_stkb_prof_combo3: settings_profiles()->combo[id - id_stkb_prof_combo1] = v[0] <= MATRIX_COLS ? v[0] : 0; break;
        case id_stkb_prof_holdkey: settings_profiles()->hold_key = v[0] <= MATRIX_COLS ? v[0] : 0; break;
        case id_stkb_prof_holdtim: settings_profiles()->hold_time = clamp8(v[0], 3, 30); break;
        case id_stkb_lamp_mode: settings_profiles()->p[settings_profiles()->active].lamp_mode = v[0] ? LAMP_FIXED : LAMP_BY_STICK; break;
        case id_stkb_lamp_color: {
            stkb_profile_t *q = &settings_profiles()->p[settings_profiles()->active];
            q->hue = v[0];
            q->sat = v[1];
            break;
        }
        case id_stkb_prof_lamp1 ... id_stkb_prof_lamp4: {
            stkb_profile_t *q = &settings_profiles()->p[id - id_stkb_prof_lamp1];
            q->lamp_mode = v[0] ? LAMP_FIXED : LAMP_BY_STICK;
            q->hue       = v[1];
            q->sat       = v[2];
            break;
        }
        case id_stkb_prof_copy:
            profile_copy_to(v[0]);
            return true;
        case id_stkb_key_notify:
            notify_on = v[0] == 1;
            if (notify_on) {
                notify_until = timer_read32() + KEY_NOTIFY_TIMEOUT;
                notify_last  = UINT32_MAX; // 始めたときは今の状態をすぐ送る
            }
            return true;
        case id_stkb_bootloader:
            if (v[0] == 1) {
                // 返事を送り終えてから入る
                bootloader_pending = true;
                bootloader_ms      = timer_read();
                status_led_boot_enter();
            }
            return true;
        default: return false;
    }
    settings_save_later();
    stkb_settings_changed();
    return true;
}

void via_custom_value_command_kb(uint8_t *data, uint8_t length) {
    uint8_t *command_id = &data[0];
    uint8_t *channel_id = &data[1];
    uint8_t *value_id   = &data[2];
    uint8_t *value_data = &data[3];

    if (*channel_id != id_custom_channel) {
        *command_id = id_unhandled;
        return;
    }
    switch (*command_id) {
        case id_custom_set_value:
            if (!set_value(*value_id, value_data)) *command_id = id_unhandled;
            break;
        case id_custom_get_value:
            get_value(*value_id, value_data, length - 3);
            break;
        case id_custom_save:
            settings_save_now();
            break;
        default:
            *command_id = id_unhandled;
            break;
    }
}

static void key_notify_task(void) {
    if (!notify_on) return;
    if (timer_expired32(timer_read32(), notify_until)) { // 設定画面が閉じられた
        notify_on = false;
        return;
    }
    uint32_t m = matrix_get_row(0) & ((1UL << MATRIX_COLS) - 1);
    if (m == notify_last) return;
    notify_last = m;
    uint8_t d[32] /* VIAと同じ32バイト */ = {KEY_NOTIFY_ID, 'K', (m >> 16) & 0xFF, (m >> 8) & 0xFF, m & 0xFF};
    raw_hid_send(d, sizeof(d));
}

void via_custom_task(void) {
    key_notify_task();
    if (bootloader_pending && timer_elapsed(bootloader_ms) >= 200) {
        status_led_off();
        bootloader_jump();
    }
}

#else
void via_custom_task(void) {}
#endif
