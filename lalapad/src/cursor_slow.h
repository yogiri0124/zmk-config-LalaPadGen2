/*
 * カーソル低速の状態（behavior_cursor_slow.c が管理し、input_processor_cursor_slow.c が参照する）。
 */

#pragma once

#include <stdbool.h>

#include <zephyr/sys/util_macro.h>

/* 低速がオンなら true（押している間・入れ切り・次のキーまで のどれかが有効） */
bool cursor_slow_is_active(void);

#if IS_ENABLED(CONFIG_ZMK_CURSOR_SLOW)
/* 入れ切り・次のキーまで の低速をやめる（押している間の分は、キーを離すまで続く。どのスレッドから呼んでもよい） */
void cursor_slow_clear(void);
#else
static inline void cursor_slow_clear(void) {}
#endif
