// Copyright 2026 Contents Creation (@Contents-Creation)
// SPDX-License-Identifier: GPL-2.0-or-later
// 本体への保存
//  - 調整値(中心・範囲)は個体ごと。初期化しても消さない
//  - 好みの設定(モード・遊び・感度・反転・WASDのキー・LEDの明るさ)は初期化で戻す
//  - 版番号を付けて、ファームを更新しても引き継ぐ
#include "stkb_0.h"
#include "eeconfig.h"
#include "eeprom.h"
#ifdef VIA_ENABLE
#    include "via.h"
#endif

_Static_assert(sizeof(stkb_settings_t) == EECONFIG_KB_DATA_SIZE, "保存データの大きさがEECONFIG_KB_DATA_SIZEと合わない");
_Static_assert(sizeof(stkb_calib_t) == 16, "stkb_calib_t");
_Static_assert(sizeof(stkb_prefs_t) == 32, "stkb_prefs_t");
_Static_assert(sizeof(stkb_profiles_t) == STKB_PROFILE_EEPROM_SIZE, "stkb_profiles_t");

#define PROFILE_ADDR ((void *)(uintptr_t)(TOTAL_EEPROM_BYTE_COUNT - STKB_PROFILE_EEPROM_SIZE))
_Static_assert(DYNAMIC_KEYMAP_EEPROM_MAX_ADDR == TOTAL_EEPROM_BYTE_COUNT - 1 - STKB_PROFILE_EEPROM_SIZE, "config.hのDYNAMIC_KEYMAP_EEPROM_MAX_ADDRを、プロファイルの保存場所のすぐ前にする");

#define SAVE_DELAY_MS 1000

static stkb_settings_t s;
static stkb_profiles_t prof;
static bool            prof_fresh = false;
static bool            loaded     = false;
static bool            storage_ok = false;
static bool            dirty      = false;
static uint16_t        dirty_ms;

static void calib_defaults(stkb_calib_t *c) {
    memset(c, 0, sizeof(*c));
    c->version = CALIB_VERSION;
    c->valid   = 0;
}

static void prefs_defaults(stkb_prefs_t *p) {
    memset(p, 0, sizeof(*p));
    p->version        = PREFS_VERSION;
    p->mode           = STICK_MODE_ANALOG;
    p->deadzone       = STICK_DEADZONE_DEFAULT;
    p->sensitivity    = STICK_SENSITIVITY_DEFAULT;
    p->invert         = 0;
    p->wasd_on        = STICK_WASD_ON_DEFAULT;
    p->wasd_off       = STICK_WASD_OFF_DEFAULT;
    p->led_brightness = STATUS_LED_BRIGHTNESS_DEFAULT;
    memcpy(p->wasd_keys_v1, (uint8_t[]){KC_W, KC_A, KC_S, KC_D}, 4);
    p->wasd_keys[0]   = KC_W;
    p->wasd_keys[1]   = KC_A;
    p->wasd_keys[2]   = KC_S;
    p->wasd_keys[3]   = KC_D;
}

// プロファイルの初期値(色:2=オレンジ 3=紫 4=水色。1はスティックの使い方で変える。色合いは0〜255)
static const uint8_t default_hue[PROFILE_COUNT] = {150, 20, 198, 132};

static void prefs_to_profile(const stkb_prefs_t *p, stkb_profile_t *q) {
    q->mode = p->mode; q->deadzone = p->deadzone; q->sensitivity = p->sensitivity; q->invert = p->invert;
    q->wasd_on = p->wasd_on; q->wasd_off = p->wasd_off;
    memcpy(q->wasd_keys, p->wasd_keys, sizeof(q->wasd_keys));
}

static void profile_to_prefs(const stkb_profile_t *q, stkb_prefs_t *p) {
    p->mode = q->mode; p->deadzone = q->deadzone; p->sensitivity = q->sensitivity; p->invert = q->invert;
    p->wasd_on = q->wasd_on; p->wasd_off = q->wasd_off;
    memcpy(p->wasd_keys, q->wasd_keys, sizeof(p->wasd_keys));
    for (int i = 0; i < 4; i++) p->wasd_keys_v1[i] = p->wasd_keys[i] <= KC_EXSEL ? (uint8_t)p->wasd_keys[i] : KC_NO;
}

// 全プロファイルのスティックの設定は p から写す
static void profiles_defaults(const stkb_prefs_t *p) {
    memset(&prof, 0, sizeof(prof));
    prof.magic     = PROFILE_MAGIC;
    prof.version   = PROFILE_VERSION;
    prof.active    = 0;
    prof.cycle     = 0x0F; // 4つとも使う
    prof.method    = PROFILE_SWITCH_KEY; // 初期は切替キーを割り当てたときだけ(何も割り当てていないので、本体では切り替わらない。v0.9.6から)
    prof.combo[0]  = 13; // 同時押しを選んだときの初期値:小指のShift・Ctrl・Alt(K13〜K15)
    prof.combo[1]  = 14;
    prof.combo[2]  = 15;
    prof.hold_key  = 0;
    prof.hold_time = 10; // 1秒
    for (int i = 0; i < PROFILE_COUNT; i++) {
        prefs_to_profile(p, &prof.p[i]);
        prof.p[i].lamp_mode = i == 0 ? LAMP_BY_STICK : LAMP_FIXED;
        prof.p[i].hue       = default_hue[i];
        prof.p[i].sat       = 255;
    }
}

static void profiles_save(void) {
    eeprom_update_block(&prof, PROFILE_ADDR, sizeof(prof));
}

static bool is_basic_key(uint16_t kc) {
    return kc >= KC_A && kc <= KC_RIGHT_GUI;
}

// WASDに使えるキー:基本のキー(修飾キー・メディアキー含む)、修飾+キー、マクロ、設定無し
bool settings_wasd_key_ok(uint16_t kc) {
    if (kc == KC_NO || is_basic_key(kc)) return true;
    if (IS_QK_MODS(kc)) return is_basic_key(QK_MODS_GET_BASIC_KEYCODE(kc));
    if (IS_QK_MACRO(kc)) return kc - QK_MACRO < 16;
    return false;
}

// 壊れた値・範囲外の値を直す
static void prefs_sanitize(stkb_prefs_t *p) {
    stkb_prefs_t d;
    prefs_defaults(&d);
    if (p->mode >= STICK_MODE_COUNT) p->mode = d.mode;
    if (p->deadzone > 50) p->deadzone = d.deadzone;
    if (p->sensitivity < 50 || p->sensitivity > 250) p->sensitivity = d.sensitivity;
    p->invert &= (INVERT_X | INVERT_Y);
    if (p->wasd_on < 10 || p->wasd_on > 95) p->wasd_on = d.wasd_on;
    if (p->wasd_off < 5 || p->wasd_off >= p->wasd_on) p->wasd_off = (p->wasd_on > d.wasd_off) ? d.wasd_off : p->wasd_on / 2;
    for (int i = 0; i < 4; i++) {
        if (!settings_wasd_key_ok(p->wasd_keys[i])) p->wasd_keys[i] = d.wasd_keys[i];
    }
}

static bool calib_sane(const stkb_calib_t *c) {
    for (int a = 0; a < 2; a++) {
        if (c->center[a] < 200 || c->center[a] > 3895) return false;
        if (c->span_pos[a] < 100 || c->span_pos[a] > 2048) return false;
        if (c->span_neg[a] < 100 || c->span_neg[a] > 2048) return false;
    }
    return true;
}

void settings_load(void) {
    if (loaded) return;
    loaded = true;

    eeconfig_read_kb_datablock(&s, 0, sizeof(s)); // 無効なら0で埋まる
    storage_ok = eeconfig_is_kb_datablock_valid() && s.magic == SETTINGS_MAGIC && s.layout == SETTINGS_LAYOUT;
    if (!storage_ok) {
        memset(&s, 0, sizeof(s));
        s.magic  = SETTINGS_MAGIC;
        s.layout = SETTINGS_LAYOUT;
        calib_defaults(&s.calib);
        prefs_defaults(&s.prefs);
        return;
    }

    // 調整値:版が違う(知らない形)か値がおかしければ、未調整として扱う
    if (s.calib.version != CALIB_VERSION || (s.calib.valid && !calib_sane(&s.calib))) {
        calib_defaults(&s.calib);
    }

    // 好みの設定:古い版からの引き継ぎ。新しい版を作ったら、ここに足した項目の初期値を入れる
    if (s.prefs.version == 0 || s.prefs.version > PREFS_VERSION) {
        prefs_defaults(&s.prefs);
    }
    // 例:if (s.prefs.version < 3) { s.prefs.new_item = 初期値; }
    if (s.prefs.version < 2) { // 版1:WASDのキーは1バイト → 2バイトへ
        for (int i = 0; i < 4; i++) s.prefs.wasd_keys[i] = s.prefs.wasd_keys_v1[i];
        memset(s.prefs.reserved, 0, sizeof(s.prefs.reserved));
    }
    s.prefs.version = PREFS_VERSION;
    prefs_sanitize(&s.prefs);

    // プロファイル:なければ(v0.8から書き込んだ最初の1回)今の設定を全部に写して作る
    eeprom_read_block(&prof, PROFILE_ADDR, sizeof(prof));
    if (prof.magic == PROFILE_MAGIC && prof.version == 1) { // 版1:「数」→ 1からその数までオン
        prof.cycle   = prof.cycle >= 1 && prof.cycle <= PROFILE_COUNT ? (1 << prof.cycle) - 1 : 0x0F;
        prof.version = PROFILE_VERSION;
        profiles_save();
    }
    if (prof.magic != PROFILE_MAGIC || prof.version != PROFILE_VERSION) {
        profiles_defaults(&s.prefs);
        prof_fresh = true;
        profiles_save();
    }
    if (prof.active >= PROFILE_COUNT) prof.active = 0;
    prof.cycle &= 0x0F;
    if (!prof.cycle) prof.cycle = 0x0F;
    if (prof.method > PROFILE_SWITCH_HOLD) prof.method = PROFILE_SWITCH_KEY;
    for (int i = 0; i < 3; i++) if (prof.combo[i] > MATRIX_COLS) prof.combo[i] = 0;
    if (prof.hold_key > MATRIX_COLS) prof.hold_key = 0;
    if (prof.hold_time < 3 || prof.hold_time > 30) prof.hold_time = 10;
    for (int i = 0; i < PROFILE_COUNT; i++) {
        if (prof.p[i].lamp_mode > LAMP_FIXED) prof.p[i].lamp_mode = LAMP_FIXED;
        // スティックの設定の範囲外の値は、作業用に入れたとき prefs_sanitize で直す
    }
    // 作業用は使っているプロファイルの中身にそろえる(古いファームで作業用だけ変わっていたら、そちらを優先)
    prefs_to_profile(&s.prefs, &prof.p[prof.active]);
}

bool settings_profiles_fresh(void) {
    return prof_fresh;
}

stkb_profiles_t *settings_profiles(void) {
    return &prof;
}

void settings_profile_select(uint8_t n) {
    if (n >= PROFILE_COUNT) return;
    prefs_to_profile(&s.prefs, &prof.p[prof.active]);
    prof.active = n;
    profile_to_prefs(&prof.p[n], &s.prefs);
    prefs_sanitize(&s.prefs);
    settings_save_now();
}

void settings_profile_copy(uint8_t to) {
    if (to >= PROFILE_COUNT || to == prof.active) return;
    prefs_to_profile(&s.prefs, &prof.p[prof.active]);
    prof.p[to] = prof.p[prof.active];
    settings_save_now();
}

bool settings_storage_ok(void) {
    return storage_ok;
}

stkb_calib_t *settings_calib(void) {
    return &s.calib;
}

stkb_prefs_t *settings_prefs(void) {
    return &s.prefs;
}

void settings_save_now(void) {
    s.magic  = SETTINGS_MAGIC;
    s.layout = SETTINGS_LAYOUT;
    eeconfig_update_kb_datablock(&s, 0, sizeof(s)); // 変わったバイトだけ書かれる
    prefs_to_profile(&s.prefs, &prof.p[prof.active]);
    profiles_save();
    dirty = false;
}

void settings_save_later(void) {
    dirty    = true;
    dirty_ms = timer_read();
}

void settings_task(void) {
    if (dirty && timer_elapsed(dirty_ms) >= SAVE_DELAY_MS) settings_save_now();
}

void settings_reset_prefs(void) {
    prefs_defaults(&s.prefs);
    profiles_defaults(&s.prefs);
    settings_save_now();
}

/* QMKの初期化(EEPROMを消す)から呼ばれる。RAMにある調整値は書き戻して残す */
void eeconfig_init_kb_datablock(void) {
    stkb_calib_t keep = s.calib;
    memset(&s, 0, sizeof(s));
    s.calib = keep;
    if (s.calib.version != CALIB_VERSION) calib_defaults(&s.calib);
    prefs_defaults(&s.prefs);
    profiles_defaults(&s.prefs);
    settings_save_now();
    stkb_settings_changed();
}

#ifdef VIA_ENABLE
/* VIAは「ビルド日時」で保存データを判定するので、そのままだとファームを書き込むたびにキー割り当てが初期値に戻る。
 * 自前の保存データ(目印と並びの版)が正しく読めたときは、VIAのデータも有効として扱って引き継ぐ */
void via_init_kb(void) {
    if (storage_ok) via_eeprom_set_valid(true);
}
#endif
