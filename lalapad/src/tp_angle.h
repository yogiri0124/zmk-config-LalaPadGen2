/*
 * トラックパッドの基準の角度（input_processor_tp_angle.c）から、動きをキーに変える処理（tp_keys.c）へ渡すもの。
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <zephyr/device.h>
#include <zephyr/sys/util.h>

#if IS_ENABLED(CONFIG_ZMK_TP_ANGLE)

/*
 * dev の、基準の角度の入力処理を直前に通った動きの入力（今、後ろの入力処理が受け取っている入力）について、
 * 組ごとに正確に回した量（指を動かした向き。右・下が正）を返す。組の途中の入力では 0 で *frame_end が false、
 * 組の最後の入力で、その組の全部（X・Y の両方）と *frame_end が true。
 * 回していない（0 度・表がない）ときは false（入力の値を、そのまま使う）。
 * 基準の角度の入力処理のすぐ後の入力処理から、その入力を受け取っている間に呼ぶ。
 */
bool tp_angle_exact(const struct device *dev, int32_t *dx, int32_t *dy, bool *frame_end);

#else

static inline bool tp_angle_exact(const struct device *dev, int32_t *dx, int32_t *dy,
                                  bool *frame_end) {
    ARG_UNUSED(dev);
    ARG_UNUSED(dx);
    ARG_UNUSED(dy);
    ARG_UNUSED(frame_end);
    return false;
}

#endif
