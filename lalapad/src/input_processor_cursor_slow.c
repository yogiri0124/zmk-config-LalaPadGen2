/*
 * カーソル低速の入力処理 (zmk,input-processor-cursor-slow)。
 *
 * 低速がオンの間（トラックパッドのモードのキー &tp で、cursor-slow を書いたモードを押している間。cursor_slow.h）だけ、
 * カーソル移動 (REL_X / REL_Y) を param1 / param2 倍にする
 * （例: <&zip_cursor_slow 1 3> で 1/3）。スクロールなど、ほかのイベントはそのまま通す。
 * 端数は ZMK の scaler と同じく state->remainder に持ち越す（track-remainders）。
 */

#define DT_DRV_COMPAT zmk_input_processor_cursor_slow

#include <zephyr/device.h>
#include <zephyr/input/input.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/atomic.h>
#include <drivers/input_processor.h>

#include "cursor_slow.h"

/* 押している数（複数のキーで押していても正しく数える）。入力スレッドからも読むので atomic で持つ */
static atomic_t hold_count;

void cursor_slow_hold(bool on) {
    if (on) {
        atomic_inc(&hold_count);
        return;
    }
    // 押した分だけ戻す（0 より小さくはしない）
    atomic_val_t count = atomic_get(&hold_count);
    while (count > 0 && !atomic_cas(&hold_count, count, count - 1)) {
        count = atomic_get(&hold_count);
    }
}

static int cursor_slow_handle_event(const struct device *dev, struct input_event *event,
                                    uint32_t param1, uint32_t param2,
                                    struct zmk_input_processor_state *state) {
    if (event->type != INPUT_EV_REL ||
        (event->code != INPUT_REL_X && event->code != INPUT_REL_Y)) {
        return ZMK_INPUT_PROC_CONTINUE;
    }

    // 端数は int16_t で持つので、割る数はその範囲まで（それを超える設定は、遅くせずにそのまま通す）
    if (atomic_get(&hold_count) <= 0 || param2 == 0 || param2 > INT16_MAX) {
        // 低速でないときは何もしない（前回の端数は捨てる）
        if (state && state->remainder) {
            *state->remainder = 0;
        }
        return ZMK_INPUT_PROC_CONTINUE;
    }

    // 掛け算があふれないよう 64 ビットで計算し、結果は int32_t の範囲に収める
    int64_t value = (int64_t)event->value * (int64_t)param1;
    if (state && state->remainder) {
        value += *state->remainder;
    }
    const int64_t scaled = value / (int64_t)param2;
    if (state && state->remainder) {
        *state->remainder = (int16_t)(value - scaled * (int64_t)param2);
    }
    event->value = (int32_t)CLAMP(scaled, INT32_MIN, INT32_MAX);

    return ZMK_INPUT_PROC_CONTINUE;
}

static struct zmk_input_processor_driver_api cursor_slow_driver_api = {
    .handle_event = cursor_slow_handle_event,
};

#define CURSOR_SLOW_IP_INST(n)                                                                     \
    DEVICE_DT_INST_DEFINE(n, NULL, NULL, NULL, NULL, POST_KERNEL,                                  \
                          CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, &cursor_slow_driver_api);

DT_INST_FOREACH_STATUS_OKAY(CURSOR_SLOW_IP_INST)
