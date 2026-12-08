/*
 * 状態の表 (zmk,triggers)。
 *
 * 表の 1 件は「状態の組（on）」と「成り立ったときのキー・成り立たなくなったときのキー（bindings）」。
 * 状態が変わる出来事（レイヤー、出力先、USB、Bluetooth のプロファイル、放置、PC の Lock のランプ、電池残量）が
 * 届くたびに、全部の件を見直し、前に見たときと変わった件のキーを 1 回出す（押して tap-ms 後に離す）。
 *
 * - 出来事の中身は使わず、いまの状態を取り直して比べる（出来事が届く順番や、届くスレッドに頼らないように。
 *   見直しはシステムワークキューのワークで行う）。同じワークの中で有効にしてすぐ解除されたレイヤーなど、
 *   見直す前に元に戻った状態では、何も出さない。
 * - キーは ZMK の behavior の列（zmk_behavior_queue。マクロと同じ列）に預ける。出るのは、きっかけの出来事の
 *   処理が終わった後。押したままにはできない。列がいっぱいで「押す」を預けられなかった件は「変わっていない」ままにして、
 *   RETRY_MS 後に見直す。「押す」だけ預けられた件は、出したものとして扱い、「離す」を、預けられるまで預け直す
 *   （その間に状態が元に戻っても、必ず離す）。
 * - キーは、キーマップにない位置（TRIGGER_POSITION）で、Default のレイヤーのキーとして呼ぶ。
 * - 件のキーが、別の件の状態を変えてもよい（次の見直しで出る）。互いに打ち消し合う件を書くと、出し続ける。
 * - 起動のときは、どの件も「成り立っていない」から始め、BOOT_DELAY_MS 後に 1 回目の見直しをする
 *   （起動の時点で成り立っている件は、そこで 1 回出す。TG_BOOT はそのための、いつも成り立つ状態）。
 * - 使えない状態（そのビルドにない機能。USB のないビルドの TG_USB_POWER など）は、成り立たないものとして扱う。
 */

#define DT_DRV_COMPAT zmk_triggers

#include <zephyr/device.h>
#include <zephyr/init.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include <zmk/activity.h>
#include <zmk/behavior.h>
#include <zmk/behavior_queue.h>
#include <zmk/endpoints.h>
#include <zmk/event_manager.h>
#include <zmk/events/activity_state_changed.h>
#include <zmk/events/endpoint_changed.h>
#include <zmk/events/layer_state_changed.h>
#include <zmk/keymap.h>
#include <zmk/matrix.h>

#if IS_ENABLED(CONFIG_ZMK_USB)
#include <zmk/events/usb_conn_state_changed.h>
#include <zmk/usb.h>
#endif
#if IS_ENABLED(CONFIG_ZMK_HID_INDICATORS)
#include <zmk/events/hid_indicators_changed.h>
#include <zmk/hid_indicators.h>
#endif
#if IS_ENABLED(CONFIG_ZMK_BATTERY_REPORTING)
#include <zmk/battery.h>
#include <zmk/events/battery_state_changed.h>
#endif

#include <dt-bindings/lalapad/trigger.h>

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

#define TRIGGERS_NODE DT_DRV_INST(0)
#define TAP_MS DT_PROP(TRIGGERS_NODE, tap_ms)
#define WAIT_MS DT_PROP(TRIGGERS_NODE, wait_ms)

/* 1 件の on に書ける状態の数 */
#define MAX_STATES 8
/* キーを呼ぶときに渡すキー位置（キーマップにない位置。件ごとに分ける） */
#define TRIGGER_POSITION(i) (ZMK_KEYMAP_LEN + 0x2000 + (i))
/* 起動してから 1 回目の見直しまでの時間、列がいっぱいだったときに見直すまでの時間 */
#define BOOT_DELAY_MS 1000
#define RETRY_MS 100

struct trigger {
    const uint32_t *states;
    uint8_t states_len;
    bool all;
    bool has_off;
    struct zmk_behavior_binding on;
    struct zmk_behavior_binding off;
};

#define TRIGGER_STATES_NAME(node) _CONCAT(trigger_states_, DT_DEP_ORD(node))

#define TRIGGER_CHECK(node)                                                                        \
    BUILD_ASSERT(DT_PROP_LEN(node, on) >= 1 && DT_PROP_LEN(node, on) <= MAX_STATES,                \
                 "trigger: on must have 1 to 8 entries");                                          \
    BUILD_ASSERT(DT_PROP_LEN(node, bindings) >= 1 && DT_PROP_LEN(node, bindings) <= 2,             \
                 "trigger: bindings must have 1 or 2 entries");

#define TRIGGER_STATES_DEFINE(node)                                                                \
    static const uint32_t TRIGGER_STATES_NAME(node)[] = DT_PROP(node, on);

/* 最後のコンマまで含める（表の終わりに、使わない 1 行を足して、件が 0 個でも配列を作れるようにする） */
#define TRIGGER_ENTRY(node)                                                                        \
    {                                                                                              \
        .states = TRIGGER_STATES_NAME(node),                                                       \
        .states_len = DT_PROP_LEN(node, on),                                                       \
        .all = DT_PROP(node, all),                                                                 \
        .has_off = DT_PROP_HAS_IDX(node, bindings, 1),                                             \
        .on = ZMK_KEYMAP_EXTRACT_BINDING(0, node),                                                 \
        .off = COND_CODE_1(DT_PROP_HAS_IDX(node, bindings, 1),                                     \
                           (ZMK_KEYMAP_EXTRACT_BINDING(1, node)), ({0})),                          \
    },

BUILD_ASSERT(TAP_MS >= 0 && TAP_MS <= 1000 && WAIT_MS >= 0 && WAIT_MS <= 1000,
             "triggers: tap-ms and wait-ms are out of range (0-1000 ms)");

DT_FOREACH_CHILD(TRIGGERS_NODE, TRIGGER_CHECK)
DT_FOREACH_CHILD(TRIGGERS_NODE, TRIGGER_STATES_DEFINE)

static const struct trigger triggers[] = {DT_FOREACH_CHILD(TRIGGERS_NODE, TRIGGER_ENTRY){0}};

#define TRIGGER_COUNT (ARRAY_SIZE(triggers) - 1)

/* 前に見たときに成り立っていたか（システムワークキューだけで触る） */
static bool active[ARRAY_SIZE(triggers)];
static bool booted;

static bool state_holds(uint32_t state) {
    const uint32_t kind = (state >> 16) & 0x7FFF;
    const uint32_t arg = state & 0xFFFF;
    bool holds = false;
    switch (kind) {
    case TG_KIND_BOOT:
        holds = true;
        break;
    case TG_KIND_LAYER:
        holds = arg < ZMK_KEYMAP_LAYERS_LEN && zmk_keymap_layer_active(arg);
        break;
    case TG_KIND_USB_POWER:
#if IS_ENABLED(CONFIG_ZMK_USB)
        holds = zmk_usb_is_powered();
#endif
        break;
    case TG_KIND_OUT_USB:
        holds = zmk_endpoints_selected().transport == ZMK_TRANSPORT_USB;
        break;
    case TG_KIND_OUT_BLE:
        holds = zmk_endpoints_selected().transport == ZMK_TRANSPORT_BLE;
        break;
    case TG_KIND_PROFILE: {
        const struct zmk_endpoint_instance endpoint = zmk_endpoints_selected();
        holds = endpoint.transport == ZMK_TRANSPORT_BLE && endpoint.ble.profile_index == (int)arg;
        break;
    }
    case TG_KIND_IDLE:
        holds = zmk_activity_get_state() != ZMK_ACTIVITY_ACTIVE;
        break;
    case TG_KIND_LED:
#if IS_ENABLED(CONFIG_ZMK_HID_INDICATORS)
        holds = arg < 8 && (zmk_hid_indicators_get_current_profile() & BIT(arg)) != 0;
#endif
        break;
    case TG_KIND_BATTERY_BELOW:
#if IS_ENABLED(CONFIG_ZMK_BATTERY_REPORTING)
        // 0 は、まだ測っていない（起動の直後）
        holds = zmk_battery_state_of_charge() > 0 && zmk_battery_state_of_charge() < arg;
#endif
        break;
    default:
        break;
    }
    return (state & 0x80000000) ? !holds : holds;
}

static bool trigger_holds(const struct trigger *t) {
    for (size_t i = 0; i < t->states_len; i++) {
        if (state_holds(t->states[i]) != t->all) {
            // どれか 1 つ（all でない）なら、成り立つものが見つかった。全部（all）なら、成り立たないものが見つかった
            return !t->all;
        }
    }
    return t->all;
}

/* 「押す」だけ預けられたキー（列がいっぱいだった）。その「離す」は、状態がどう変わっても、預けられるまで必ず預け直す
 * （NULL なら、ない） */
static const struct zmk_behavior_binding *release_owed[ARRAY_SIZE(triggers)];

static struct zmk_behavior_binding_event trigger_event(size_t index) {
    return (struct zmk_behavior_binding_event){
        .layer = zmk_keymap_layer_default(),
        .position = TRIGGER_POSITION(index),
        .timestamp = k_uptime_get(),
#if IS_ENABLED(CONFIG_ZMK_SPLIT)
        .source = ZMK_POSITION_STATE_CHANGE_SOURCE_LOCAL,
#endif
    };
}

/* 預けそこねた「離す」を預ける。まだ残っていれば false */
static bool settle_release(size_t index) {
    if (release_owed[index] == NULL) {
        return true;
    }
    const struct zmk_behavior_binding_event event = trigger_event(index);
    if (zmk_behavior_queue_add(&event, *release_owed[index], false, WAIT_MS) < 0) {
        return false;
    }
    release_owed[index] = NULL;
    return true;
}

/* キーを 1 回出す（列に預ける）。「押す」を預けられなければ false（何も預けていない）。
 * 「押す」だけ預けられたときは true（出したものとして扱い、「離す」は release_owed に残して預け直す） */
static bool tap(size_t index, const struct zmk_behavior_binding *binding) {
    const struct zmk_behavior_binding_event event = trigger_event(index);
    if (zmk_behavior_queue_add(&event, *binding, true, TAP_MS) < 0) {
        return false;
    }
    if (zmk_behavior_queue_add(&event, *binding, false, WAIT_MS) < 0) {
        LOG_WRN("triggers: behavior queue is full");
        release_owed[index] = binding;
    }
    return true;
}

static void evaluate_work_cb(struct k_work *work);
static K_WORK_DELAYABLE_DEFINE(evaluate_work, evaluate_work_cb);

static void evaluate_work_cb(struct k_work *work) {
    ARG_UNUSED(work);
    booted = true;
    bool retry = false;
    for (size_t i = 0; i < TRIGGER_COUNT; i++) {
        const struct trigger *t = &triggers[i];
        // 前のキーの「離す」が残っている件は、それを預けるまで次のキーを出さない（押す・離すの順番を守る）
        if (!settle_release(i)) {
            retry = true;
            continue;
        }
        const bool now = trigger_holds(t);
        if (now == active[i]) {
            continue;
        }
        if (now || t->has_off) {
            if (!tap(i, now ? &t->on : &t->off)) {
                retry = true;
                continue;
            }
            retry |= release_owed[i] != NULL;
        }
        active[i] = now;
    }
    if (retry) {
        k_work_schedule(&evaluate_work, K_MSEC(RETRY_MS));
    }
}

static int triggers_listener(const zmk_event_t *eh) {
    ARG_UNUSED(eh);
    // 起動の 1 回目の見直しより前は、何もしない（1 回目で、その時点の状態を見る）
    if (booted && TRIGGER_COUNT > 0) {
        k_work_schedule(&evaluate_work, K_NO_WAIT);
    }
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(triggers, triggers_listener);
ZMK_SUBSCRIPTION(triggers, zmk_layer_state_changed);
ZMK_SUBSCRIPTION(triggers, zmk_endpoint_changed);
ZMK_SUBSCRIPTION(triggers, zmk_activity_state_changed);
#if IS_ENABLED(CONFIG_ZMK_USB)
ZMK_SUBSCRIPTION(triggers, zmk_usb_conn_state_changed);
#endif
#if IS_ENABLED(CONFIG_ZMK_HID_INDICATORS)
ZMK_SUBSCRIPTION(triggers, zmk_hid_indicators_changed);
#endif
#if IS_ENABLED(CONFIG_ZMK_BATTERY_REPORTING)
ZMK_SUBSCRIPTION(triggers, zmk_battery_state_changed);
#endif

static int triggers_init(void) {
    if (TRIGGER_COUNT > 0) {
        k_work_schedule(&evaluate_work, K_MSEC(BOOT_DELAY_MS));
    }
    return 0;
}

SYS_INIT(triggers_init, APPLICATION, CONFIG_APPLICATION_INIT_PRIORITY);
