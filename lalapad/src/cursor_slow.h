/*
 * カーソル低速の状態（input_processor_cursor_slow.c）。オンにするのは、トラックパッドのモードのキー
 * （behavior_tp.c。cursor-slow を書いたモード）。
 */

#pragma once

#include <stdbool.h>

#include <zephyr/sys/util_macro.h>

#if IS_ENABLED(CONFIG_ZMK_CURSOR_SLOW)
/* 低速を押した（on）／離した。押している数を数え、1 つでも押していれば低速（どのスレッドから呼んでもよい） */
void cursor_slow_hold(bool on);
#else
/* 入力処理（zmk,input-processor-cursor-slow）がないビルド: 遅くするところがないので、何もしない */
static inline void cursor_slow_hold(bool on) {}
#endif
