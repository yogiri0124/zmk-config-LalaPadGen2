/*
 * 入力デバイス（トラックパッド）が左右のどちらか（tp_keys.c・input_processor_tp_angle.c が使う）。
 * 左は親機につないだもの、右は分割の通信で届くもの（zmk,input-split で中継される入力デバイス）。
 */

#pragma once

#include <stdint.h>

#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/sys/util.h>

#include "tp_keys.h"

#if IS_ENABLED(CONFIG_ZMK_INPUT_SPLIT) && IS_ENABLED(CONFIG_ZMK_SPLIT_ROLE_CENTRAL)
#define TP_SIDE_IS_SPLIT_DEV(node_id) || dev == DEVICE_DT_GET(node_id)

static inline uint8_t tp_side_of(const struct device *dev) {
    return (false DT_FOREACH_STATUS_OKAY(zmk_input_split, TP_SIDE_IS_SPLIT_DEV))
               ? TP_KEYS_SIDE_RIGHT
               : TP_KEYS_SIDE_LEFT;
}
#else
static inline uint8_t tp_side_of(const struct device *dev) {
    ARG_UNUSED(dev);
    return TP_KEYS_SIDE_LEFT;
}
#endif
