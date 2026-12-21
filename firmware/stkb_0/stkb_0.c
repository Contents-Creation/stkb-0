// Copyright 2026 Contents Creation (@Contents-Creation)
// SPDX-License-Identifier: GPL-2.0-or-later
#include "stkb_0.h"
#ifdef DYNAMIC_KEYMAP_ENABLE
#    include "dynamic_keymap.h"
#endif

/* ---- 書き込みモード ----
 * K1+K12+T2の3つを押したままUSBを挿し、さらに5秒押し続けたら書き込みモード(RPI-RP2ドライブ)。
 * 待っている間は状態LEDを点滅。途中で1つでも離したら取りやめて普通に起動する。
 * 判定は起動時だけ。設定は消さない。 */
static bool bootmagic_keys_held(void) {
    matrix_row_t row = matrix_get_row(BOOTMAGIC_ROW);
    return (row & ((matrix_row_t)1 << BOOTMAGIC_COLUMN)) && (row & ((matrix_row_t)1 << BOOTMAGIC_COLUMN_2)) && (row & ((matrix_row_t)1 << BOOTMAGIC_COLUMN_3));
}

static bool bootmagic_any_held(void) {
    matrix_row_t row = matrix_get_row(BOOTMAGIC_ROW);
    return row & (((matrix_row_t)1 << BOOTMAGIC_COLUMN) | ((matrix_row_t)1 << BOOTMAGIC_COLUMN_2) | ((matrix_row_t)1 << BOOTMAGIC_COLUMN_3));
}

void bootmagic_reset_eeprom(void) {}

void bootmagic_scan(void) {
    // チャタリング対策があるので2回読む
    matrix_scan();
    wait_ms(BOOTMAGIC_DEBOUNCE_MS);
    matrix_scan();
    if (!bootmagic_keys_held()) return;

    status_led_init();
    uint32_t start = timer_read32();
    while (timer_elapsed32(start) < BOOTMAGIC_HOLD_MS) {
        matrix_scan();
        if (!bootmagic_keys_held()) {
            // 取りやめ:残りのキーが離されるまで待つ(起動直後に「1」などが打たれないように)
            status_led_off();
            while (bootmagic_any_held()) {
                matrix_scan();
                wait_ms(10);
            }
            return;
        }
        status_led_boot_blink((timer_elapsed32(start) / BOOTMAGIC_BLINK_MS) % 2 == 0);
        wait_ms(10);
    }

    // 書き込みモードへ:一瞬だけ赤く光らせてから入る
    status_led_boot_enter();
    wait_ms(300);
    status_led_off();
    bootmagic_reset_eeprom();
    bootloader_jump();
}

static bool started = false;

/* ---- プロファイル ----
 * キー割り当てはレイヤー0〜3(プロファイル1〜4)。スティックの設定とランプは settings.c が入れ替える */
void profile_select(uint8_t n) {
    if (n >= PROFILE_COUNT) return;
    if (n != settings_profiles()->active) settings_profile_select(n);
    layer_move(n);
    stick_apply_prefs();
    status_led_update();
}

void profile_next(void) {
    // オンのプロファイルを順に回る(飛ばしてもよい。例:1→2→4→1)
    const stkb_profiles_t *pr = settings_profiles();
    for (uint8_t i = 1; i < PROFILE_COUNT; i++) {
        uint8_t n = (pr->active + i) % PROFILE_COUNT;
        if (pr->cycle & (1 << n)) {
            profile_select(n);
            return;
        }
    }
}

void profile_prev(void) {
    // 逆の順に回る
    const stkb_profiles_t *pr = settings_profiles();
    for (uint8_t i = 1; i < PROFILE_COUNT; i++) {
        uint8_t n = (pr->active + PROFILE_COUNT - i) % PROFILE_COUNT;
        if (pr->cycle & (1 << n)) {
            profile_select(n);
            return;
        }
    }
}

// 使っているプロファイルを別のプロファイルに写す(キー割り当て・スティック・ランプ)
void profile_copy_to(uint8_t to) {
    uint8_t from = settings_profiles()->active;
    if (to >= PROFILE_COUNT || to == from) return;
#ifdef DYNAMIC_KEYMAP_ENABLE
    for (uint8_t c = 0; c < MATRIX_COLS; c++) dynamic_keymap_set_keycode(to, 0, c, dynamic_keymap_get_keycode(from, 0, c));
#endif
    settings_profile_copy(to);
}

/* 同時押し:キーの入力は待たずにそのまま送り、全部そろった瞬間に切り替える(ふだんの入力が遅れないように)
 * 長押し(v0.9.4から):押した瞬間には送らない。決めた時間より前に離したら「押して離した」として送り、
 *   時間を超えたら切り替えだけをする(キーは送らない。前は押した瞬間に送っていたので、長押しの間にリピートがかかった) */
static uint32_t    held_mask  = 0; // 押されているキー(列ごと)
static bool        combo_done = false;
static uint16_t    hold_start;
static bool        hold_wait   = false; // 長押しのキーを押していて、まだ決まっていない
static bool        hold_replay = false; // 短く押したキーを送り直している最中
static keyrecord_t hold_rec;            // 押したときの記録(送り直す用)

static void profile_switch_on_key(keyrecord_t *record) {
    const stkb_profiles_t *pr  = settings_profiles();
    uint8_t                col = record->event.key.col;
    if (col >= 32) return;
    if (record->event.pressed) {
        held_mask |= (uint32_t)1 << col;
    } else {
        held_mask &= ~((uint32_t)1 << col);
    }
    if (pr->method == PROFILE_SWITCH_COMBO) {
        uint32_t need = 0;
        uint8_t  n    = 0;
        for (int i = 0; i < 3; i++) {
            if (pr->combo[i]) {
                need |= (uint32_t)1 << (pr->combo[i] - 1);
                n++;
            }
        }
        if (n >= 2 && (held_mask & need) == need) {
            if (!combo_done && record->event.pressed) {
                combo_done = true; // 全部そろった瞬間に1回だけ
                profile_next();
            }
        } else {
            combo_done = false;
        }
    }
}

// 長押しのキー:false を返したら、そのキーはここで止める
static bool profile_hold_on_key(keyrecord_t *record) {
    const stkb_profiles_t *pr = settings_profiles();
    if (hold_replay || pr->method != PROFILE_SWITCH_HOLD || !pr->hold_key || record->event.key.col != pr->hold_key - 1) return true;
    if (record->event.pressed) {
        hold_rec   = *record;
        hold_start = timer_read();
        hold_wait  = true;
        return false; // まだ送らない
    }
    if (!hold_wait) return false; // 長押しで切り替えたあと:離したことも送らない
    hold_wait   = false;          // 時間より前に離した:押したことを送ってから、離したことを送る
    hold_replay = true;
    process_record(&hold_rec);
    hold_replay = false;
    wait_ms(TAP_CODE_DELAY);
    return true;
}

static void profile_hold_task(void) {
    if (!hold_wait) return;
    const stkb_profiles_t *pr = settings_profiles();
    if (pr->method != PROFILE_SWITCH_HOLD) {
        hold_wait = false;
        return;
    }
    if (timer_elapsed(hold_start) >= pr->hold_time * 100) {
        hold_wait = false;
        profile_next();
    }
}

// 保存した設定を読む(EEPROMの準備ができた直後。VIAや書き込みモードより前)
void keyboard_pre_init_kb(void) {
    settings_load();
    keyboard_pre_init_user();
}

void keyboard_post_init_kb(void) {
    status_led_init();
#ifdef DYNAMIC_KEYMAP_ENABLE
    // v0.8から書き込んだ最初の1回:プロファイル2〜4のキー割り当てを、今のプロファイル1と同じにする
    if (settings_profiles_fresh()) {
        for (uint8_t l = 1; l < PROFILE_COUNT; l++)
            for (uint8_t c = 0; c < MATRIX_COLS; c++) dynamic_keymap_set_keycode(l, 0, c, dynamic_keymap_get_keycode(0, 0, c));
    }
#endif
    layer_move(settings_profiles()->active);
    stick_init();
    status_led_update();
    started = true;
    keyboard_post_init_user();
}

void stkb_settings_changed(void) {
    if (!started) return; // 起動中はkeyboard_post_init_kbでまとめて反映する
    layer_move(settings_profiles()->active); // 初期化でプロファイル1に戻ることがある
    stick_apply_prefs();
    status_led_update();
}

void housekeeping_task_kb(void) {
    stick_task();
    profile_hold_task();
    settings_task();
    status_led_task();
    via_custom_task();
    housekeeping_task_user();
}

bool process_record_kb(uint16_t keycode, keyrecord_t *record) {
    if (!process_record_user(keycode, record)) return false;
    if (!profile_hold_on_key(record)) return false;
    profile_switch_on_key(record);
    switch (keycode) {
        case PF_NEXT:
            if (record->event.pressed) profile_next();
            return false;
        case PF_PREV:
            if (record->event.pressed) profile_prev();
            return false;
        case PF_1 ... PF_4:
            if (record->event.pressed) profile_select(keycode - PF_1);
            return false;
        case SK_MODE:
            if (record->event.pressed) {
                stick_set_mode((stick_get_mode() + 1) % STICK_MODE_COUNT);
                status_led_update();
            }
            return false;
    }
    return true;
}
