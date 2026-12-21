// Copyright 2026 Contents Creation (@Contents-Creation)
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// ブレッドボード試験用:状態LEDの代わりにRP2040-Zero本体のRGB LED(GP16)を光らせる
#undef WS2812_DI_PIN
#define WS2812_DI_PIN GP16

// ブレッドボードの配線は GP26=左右・GP27=上下(基板とは逆)
#undef STICK_X_PIN
#undef STICK_Y_PIN
#define STICK_X_PIN GP26
#define STICK_Y_PIN GP27
