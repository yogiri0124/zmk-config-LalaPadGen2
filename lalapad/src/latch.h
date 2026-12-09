/*
 * 固定の behavior（behavior_latch.c）を、ほかのモジュールからやめる。
 */

#pragma once

#include <stdint.h>

#include <zephyr/sys/util_macro.h>

#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_LATCH)
/* 固定と、次のキーまでの待ち、続けて打つ間だけのオンを、すべてやめる（システムワークキューから呼ぶ） */
void latch_clear_all(void);
/* 続けて打つ間だけのオン（&word。Num Word など）を、すべて終える（システムワークキューから呼ぶ） */
void latch_end_words(void);
/* キーマップのキー（位置 position）の「押す」を、キーマップが処理し終えた。続けて打つ間だけのオンを、ここで
 * 続けるか終えるか決める（keymap_tail.c の listener から呼ぶ。システムワークキュー） */
void latch_position_resolved(uint32_t position);
#else
static inline void latch_clear_all(void) {}
static inline void latch_end_words(void) {}
#endif
