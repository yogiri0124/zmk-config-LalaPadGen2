/*
 * スクロールスナップのオン・オフの状態（input_processor_scroll_snap_gate.c）。オンにするのは、トラックパッドの
 * モードのキー（behavior_tp.c。scroll-snap を書いたモード）。
 */

#pragma once

#include <stdbool.h>

#include <zephyr/device.h>
#include <zephyr/sys/util_macro.h>

#if IS_ENABLED(CONFIG_ZMK_SCROLL_SNAP_GATE)
/* スナップを押した（on）／離した。押している数を数え、1 つでも押していればスナップ（どのスレッドから呼んでもよい） */
void scroll_snap_gate_hold(bool on);
/* 入力デバイス dev のトラックパッドだけで押した（on）／離した（トラックパッドの区画。tp_keys.c） */
void scroll_snap_gate_hold_dev(const struct device *dev, bool on);
#else
/* 入力処理（zmk,input-processor-scroll-snap-gate）がないビルド: そろえるところがないので、何もしない */
static inline void scroll_snap_gate_hold(bool on) {}
static inline void scroll_snap_gate_hold_dev(const struct device *dev, bool on) {}
#endif
