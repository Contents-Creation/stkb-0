# スティック(アナログ入力)
ANALOG_DRIVER_REQUIRED = yes
JOYSTICK_ENABLE = yes
JOYSTICK_DRIVER = digital   # 軸は自前で計算して渡す(仮想軸)

# マウス(v0.9.2から。スティックを「マウスとして」使うときのカーソルと、クリックのキー)
MOUSEKEY_ENABLE = yes

# 状態LED(SK6812MINI-E、WS2812方式、RP2040のPIOで制御)
WS2812_DRIVER_REQUIRED = yes
WS2812_DRIVER = vendor

SRC += stick.c status_led.c settings.c via_custom.c
