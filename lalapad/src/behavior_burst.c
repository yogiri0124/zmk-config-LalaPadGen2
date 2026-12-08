/*
 * キーをまとめて送り、押している間くり返す behavior（zmk,behavior-burst、引数 2 つ: 送るキー、1 度に送る回数）。
 * 何を何回送るかは、割り当てのときに引数で選ぶ（組み合わせごとにキーを定義しない）:
 *   &burst LS(UP) 7     Shift+↑ を 7 回（7 文字ぶん選ぶ）       &burst DOWN 5     ↓ を 5 回
 *
 * 押すと、送るキーを回数ぶん、押して tap-ms 後に離し、gap-ms あけて、続けて送る（1 度ぶん）。
 * 押したままなら、1 度ぶんを送り終えてから delay-ms 後に次の 1 度ぶんを送り、その後は interval-ms ごとにくり返す。
 * 離すと止まる。送っている途中の 1 度ぶんは、最後まで送る（回数が半端にならないように）。
 * ほかの &burst のキーを押したら、前のキーの分はそこで打ち切って、新しいキーの分を始める（同時に動くのは 1 つ）。
 *
 * 送るキーは、ふつうのキー入力（キーコードの出来事）として出す。送るキーに付けた修飾キー（LS(UP) の Shift）は、
 * 1 回ごとに押して離す。押している修飾キーは隠さない（Shift を押しながら &burst DOWN 5 で、5 行ぶん選ぶ）。
 *
 * 状態はシステムワークキューで触る（behavior のコールバックとワーク）。
 */

#define DT_DRV_COMPAT zmk_behavior_burst

#include <zephyr/device.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <drivers/behavior.h>

#include <zmk/behavior.h>
#include <zmk/event_manager.h>
#include <zmk/events/keycode_state_changed.h>

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

/* 1 度に送る回数の上限 */
#define BURST_MAX_COUNT 100

struct behavior_burst_config {
    uint16_t delay_ms;
    uint16_t interval_ms;
    uint16_t tap_ms;
    uint16_t gap_ms;
};

/* 動いている（送っている途中か、押したままで次の 1 度ぶんを待っている） */
static bool active;
static const struct behavior_burst_config *active_cfg;
static uint32_t active_keycode;
static uint32_t active_count;
/* 押したキーの位置と、まだ押しているか */
static uint32_t active_position;
static bool held;
/* 送るキーを押している（次は離す） */
static bool key_down;
/* 今の 1 度ぶんの残りの回数 */
static uint32_t remaining;
/* 1 度ぶんを送り終えて、次の 1 度ぶんを待っている */
static bool between;
/* くり返しに入った（次からは interval-ms） */
static bool repeating;

static void step_work_cb(struct k_work *work);
static K_WORK_DELAYABLE_DEFINE(step_work, step_work_cb);

static void step(void) {
    if (!active) {
        return;
    }
    if (key_down) {
        raise_zmk_keycode_state_changed_from_encoded(active_keycode, false, k_uptime_get());
        key_down = false;
        remaining--;
        if (remaining > 0) {
            k_work_schedule(&step_work, K_MSEC(active_cfg->gap_ms));
            return;
        }
        if (!held) {
            active = false;
            return;
        }
        // 押したまま: 次の 1 度ぶんを待つ
        between = true;
        remaining = active_count;
        k_work_schedule(&step_work,
                        K_MSEC(repeating ? active_cfg->interval_ms : active_cfg->delay_ms));
        repeating = true;
        return;
    }
    between = false;
    raise_zmk_keycode_state_changed_from_encoded(active_keycode, true, k_uptime_get());
    key_down = true;
    k_work_schedule(&step_work, K_MSEC(active_cfg->tap_ms));
}

static void step_work_cb(struct k_work *work) {
    ARG_UNUSED(work);
    step();
}

static int on_burst_binding_pressed(struct zmk_behavior_binding *binding,
                                    struct zmk_behavior_binding_event event) {
    const struct device *dev = zmk_behavior_get_binding(binding->behavior_dev);
    if (binding->param1 == 0) {
        LOG_WRN("Burst: needs a key");
        return ZMK_BEHAVIOR_OPAQUE;
    }
    if (active) {
        // 前のキーの分を打ち切る（押している送るキーは離す）
        k_work_cancel_delayable(&step_work);
        if (key_down) {
            raise_zmk_keycode_state_changed_from_encoded(active_keycode, false, k_uptime_get());
        }
    }
    active = true;
    active_cfg = dev->config;
    active_keycode = binding->param1;
    active_count = CLAMP(binding->param2, 1, BURST_MAX_COUNT);
    active_position = event.position;
    held = true;
    key_down = false;
    between = false;
    repeating = false;
    remaining = active_count;
    step();
    return ZMK_BEHAVIOR_OPAQUE;
}

static int on_burst_binding_released(struct zmk_behavior_binding *binding,
                                     struct zmk_behavior_binding_event event) {
    ARG_UNUSED(binding);
    if (!active || !held || active_position != event.position) {
        return ZMK_BEHAVIOR_OPAQUE;
    }
    held = false;
    if (between) {
        // 次の 1 度ぶんを待っていた: やめる
        k_work_cancel_delayable(&step_work);
        between = false;
        active = false;
    }
    return ZMK_BEHAVIOR_OPAQUE;
}

static const struct behavior_driver_api behavior_burst_driver_api = {
    .binding_pressed = on_burst_binding_pressed,
    .binding_released = on_burst_binding_released,
};

#define BURST_INST(n)                                                                              \
    BUILD_ASSERT(DT_INST_PROP(n, delay_ms) >= 0 && DT_INST_PROP(n, delay_ms) <= 10000 &&           \
                     DT_INST_PROP(n, interval_ms) >= 0 && DT_INST_PROP(n, interval_ms) <= 10000 && \
                     DT_INST_PROP(n, tap_ms) >= 1 && DT_INST_PROP(n, tap_ms) <= 1000 &&            \
                     DT_INST_PROP(n, gap_ms) >= 1 && DT_INST_PROP(n, gap_ms) <= 1000,              \
                 "burst: a time is out of range");                                                 \
    static const struct behavior_burst_config behavior_burst_config_##n = {                        \
        .delay_ms = DT_INST_PROP(n, delay_ms),                                                     \
        .interval_ms = DT_INST_PROP(n, interval_ms),                                               \
        .tap_ms = DT_INST_PROP(n, tap_ms),                                                         \
        .gap_ms = DT_INST_PROP(n, gap_ms),                                                         \
    };                                                                                             \
    BEHAVIOR_DT_INST_DEFINE(n, NULL, NULL, NULL, &behavior_burst_config_##n, POST_KERNEL,          \
                            CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, &behavior_burst_driver_api);

DT_INST_FOREACH_STATUS_OKAY(BURST_INST)
