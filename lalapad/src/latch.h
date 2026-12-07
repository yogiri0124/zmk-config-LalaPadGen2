/*
 * 固定の behavior（behavior_latch.c）を、ほかのモジュールからやめる。
 */

#pragma once

#include <zephyr/sys/util_macro.h>

#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_LATCH)
/* 固定と、次のキーまでの待ちを、すべてやめる（システムワークキューから呼ぶ） */
void latch_clear_all(void);
#else
static inline void latch_clear_all(void) {}
#endif
