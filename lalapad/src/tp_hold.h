/*
 * トラックパッドのモードの「押している数」を、全部のトラックパッドの分と、トラックパッドごとの分に分けて数える。
 * カーソル低速（input_processor_cursor_slow.c）とスクロールスナップ（input_processor_scroll_snap_gate.c）が使う。
 * - モードのキー（&tp）は、全部のトラックパッドの分を押す（dev = NULL）。
 * - 区画（tp_keys.c）は、その区画に触れたトラックパッドの分だけを押す（dev = そのトラックパッドの入力デバイス）。
 * どのスレッドから呼んでもよい（入力処理は入力スレッド、モードのキーはシステムワークキュー）。
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>

#include <zephyr/device.h>
#include <zephyr/kernel.h>

/* 見分ける入力デバイス（トラックパッド）の数 */
#define TP_HOLD_DEVS 4

struct tp_hold {
    struct k_spinlock lock;
    int all;
    const struct device *devs[TP_HOLD_DEVS];
    int counts[TP_HOLD_DEVS];
};

/* 押した（on）／離した。dev が NULL なら全部のトラックパッドの分。押した分だけ戻す（0 より小さくはしない） */
static inline void tp_hold_set(struct tp_hold *hold, const struct device *dev, bool on) {
    k_spinlock_key_t key = k_spin_lock(&hold->lock);
    int *count = NULL;
    if (dev == NULL) {
        count = &hold->all;
    } else {
        for (size_t i = 0; i < TP_HOLD_DEVS && count == NULL; i++) {
            if (hold->devs[i] == dev) {
                count = &hold->counts[i];
            }
        }
        // 初めてのデバイス: 空いているところを使う（押すときだけ。足りなければ、数えない）
        for (size_t i = 0; on && i < TP_HOLD_DEVS && count == NULL; i++) {
            if (hold->devs[i] == NULL) {
                hold->devs[i] = dev;
                count = &hold->counts[i];
            }
        }
    }
    if (count != NULL) {
        if (on) {
            (*count)++;
        } else if (*count > 0) {
            (*count)--;
        }
    }
    k_spin_unlock(&hold->lock, key);
}

/* dev のトラックパッドで、押しているものがあるか（全部の分か、そのトラックパッドの分） */
static inline bool tp_hold_active(struct tp_hold *hold, const struct device *dev) {
    k_spinlock_key_t key = k_spin_lock(&hold->lock);
    bool active = hold->all > 0;
    for (size_t i = 0; !active && i < TP_HOLD_DEVS; i++) {
        active = hold->devs[i] == dev && hold->counts[i] > 0;
    }
    k_spin_unlock(&hold->lock, key);
    return active;
}
