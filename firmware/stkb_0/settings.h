// Copyright 2026 Contents Creation (@Contents-Creation)
// SPDX-License-Identifier: GPL-2.0-or-later
// 本体への保存(QMKのkbデータブロック=wear levelingでフラッシュに保存)
#pragma once
#include <stdint.h>
#include <stdbool.h>

#define SETTINGS_MAGIC 0x4B53 // 目印 "SK"
// 保存場所の並びの版。キー配置(VIA)の保存場所が変わる変更をしたら上げる
// (EECONFIG_KB_DATA_SIZE、DYNAMIC_KEYMAP_LAYER_COUNT、マクロの容量など)。上げるとキー割り当ては初期値に戻る
#define SETTINGS_LAYOUT 1
#define CALIB_VERSION 1 // 調整値の版
#define PREFS_VERSION 2 // 好みの設定の版(項目を足したら上げて、settings.cで引き継ぎ処理を書く)。2=WASDのキーを2バイトに(同時押し・マクロ)

#define INVERT_X 0x01
#define INVERT_Y 0x02

// 調整値(個体ごと)。初期化しても消さない
typedef struct __attribute__((packed)) {
    uint8_t version;
    uint8_t valid;       // 1=出荷前の調整済み
    int16_t center[2];   // 中心(12bitの値)X,Y
    int16_t span_pos[2]; // 中心から+側の端まで
    int16_t span_neg[2]; // 中心から-側の端まで
    uint8_t reserved[2];
} stkb_calib_t; // 16バイト

// 好みの設定。初期化で戻す
typedef struct __attribute__((packed)) {
    uint8_t version;
    uint8_t mode;           // STICK_MODE_ANALOG / STICK_MODE_WASD
    uint8_t deadzone;       // 遊び(%)
    uint8_t sensitivity;    // 感度(%、100=標準)
    uint8_t invert;         // INVERT_X / INVERT_Y
    uint8_t wasd_on;        // WASD:押す倒し具合(%)
    uint8_t wasd_off;       // WASD:離す倒し具合(%)
    uint8_t led_brightness; // 状態LEDの明るさ(0〜255)
    uint8_t wasd_keys_v1[4]; // 版1のWASDのキー(1バイト)。版2では wasd_keys を使う(引き継ぎ用に残す)
    uint16_t wasd_keys[4];   // WASDで押すキー:上・左・下・右。基本のキー/修飾+キー/マクロ/設定無し
    uint8_t reserved[12];
} stkb_prefs_t; // 32バイト

typedef struct __attribute__((packed)) {
    uint16_t     magic;
    uint8_t      layout;
    uint8_t      reserved;
    stkb_calib_t calib;
    stkb_prefs_t prefs;
    uint8_t      reserved2[12];
} stkb_settings_t; // 64バイト(EECONFIG_KB_DATA_SIZE)

/* ---- プロファイル(v0.9から) ----
 * 本体の保存領域の末尾(マクロ領域の最後の STKB_PROFILE_EEPROM_SIZE バイト)に置く。
 * キー割り当て・マクロの保存場所は動かないので、v0.8から書き込んでも今の設定は消えない。
 * 使っているプロファイルのスティックの設定は、今までどおり stkb_prefs_t(作業用)にあり、保存のときにプロファイルの方へも写す */
#define PROFILE_COUNT 4
#define PROFILE_MAGIC 0x5250 // 目印 "PR"
#define PROFILE_VERSION 2 // 2=切り替えで使うプロファイルを「数」から「1つずつオン・オフ」に

enum { PROFILE_SWITCH_KEY = 0, PROFILE_SWITCH_COMBO = 1, PROFILE_SWITCH_HOLD = 2 };
enum { LAMP_BY_STICK = 0, LAMP_FIXED = 1 };

typedef struct __attribute__((packed)) {
    uint8_t  mode, deadzone, sensitivity, invert, wasd_on, wasd_off; // スティックの設定(stkb_prefs_t と同じ意味)
    uint16_t wasd_keys[4];
    uint8_t  lamp_mode; // LAMP_BY_STICK=スティックの使い方で変える LAMP_FIXED=プロファイルの色
    uint8_t  hue, sat;  // プロファイルの色(0〜255)。明るさは共通の led_brightness
    uint8_t  reserved[3];
} stkb_profile_t; // 20バイト

typedef struct __attribute__((packed)) {
    uint16_t       magic;
    uint8_t        version;
    uint8_t        active;    // 使っているプロファイル(0〜3)
    uint8_t        cycle;     // 切り替えで使うプロファイル(bit0〜3=プロファイル1〜4。版1では「数」だった)
    uint8_t        method;    // PROFILE_SWITCH_*(キーに割り当てる切替キーは、どの方法でも使える)
    uint8_t        combo[3];  // 同時押しのキー(列+1、0=使わない)
    uint8_t        hold_key;  // 長押しのキー(列+1、0=使わない)
    uint8_t        hold_time; // 長押しの時間(0.1秒単位)
    uint8_t        reserved[5];
    stkb_profile_t p[PROFILE_COUNT];
    uint8_t        reserved2[32];
} stkb_profiles_t; // 128バイト

#define STKB_PROFILE_EEPROM_SIZE 128

void settings_load(void);       // 起動時(keyboard_pre_init_kb)
void settings_task(void);       // 止まってから保存する処理
void settings_save_later(void); // 変更したら呼ぶ(1秒動きがなければ保存)
void settings_save_now(void);
void settings_reset_prefs(void); // 好みの設定だけ初期値に戻す(調整値は残す)
bool settings_storage_ok(void);  // 起動時に保存データが正しく読めたか
bool settings_wasd_key_ok(uint16_t kc); // WASDに使えるキーか

stkb_calib_t *settings_calib(void);
stkb_prefs_t *settings_prefs(void);
stkb_profiles_t *settings_profiles(void);
bool settings_profiles_fresh(void);      // 起動時にプロファイルがなかった(v0.8から書き込んだ最初の1回)
void settings_profile_select(uint8_t n); // プロファイルを切り替える(スティックの設定を入れ替えて保存)
void settings_profile_copy(uint8_t to);  // 使っているプロファイルのスティックとランプの設定を写す(キーは呼ぶ側で)
