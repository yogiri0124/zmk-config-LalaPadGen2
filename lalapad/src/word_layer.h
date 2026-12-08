/*
 * 打っている間だけ続くレイヤー（behavior_word_layer.c。Num Word）を、ほかのモジュールから終える。
 */

#pragma once

#include <stdint.h>

#include <zephyr/sys/util_macro.h>

#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_WORD_LAYER)
/* 有効な Num Word などをすべて終えて、そのレイヤーを解除する（システムワークキューから呼ぶ） */
void word_layer_finish_all(void);
/* キーマップのキー（位置 position）の「押す」を、キーマップが処理し終えた。位置だけで見る定義のレイヤーは、ここで
 * 続けるか解除するか決める（word_layer_tail.c の listener から呼ぶ。システムワークキュー） */
void word_layer_position_resolved(uint32_t position);
#else
static inline void word_layer_finish_all(void) {}
#endif
