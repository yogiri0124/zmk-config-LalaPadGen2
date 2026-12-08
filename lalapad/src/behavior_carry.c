/*
 * 修飾キーを押したまま、キーを続けて送る behavior（zmk,behavior-carry、引数 2 つ: 押したままにする修飾キー、送るキー）。
 * 何を押したままにして何を送るかは、割り当てのときに引数で選ぶ（組み合わせごとにキーを定義しない）:
 *   &carry LALT TAB       Alt+Tab（ウィンドウの切り替え）      &carry LALT LS(TAB)   Alt+Shift+Tab（逆向き）
 *   &carry LCTRL TAB      Ctrl+Tab（タブの切り替え）           &carry LGUI TAB       Win+Tab
 *
 * 最初に押したときに修飾キーを押したままにして、送るキーを送る。続けて押すたびに送るキーを送るので、Windows の
 * ウィンドウの切り替えの画面などで、選ぶ先を進めたり戻したりできる。
 * 次のどれかで修飾キーを離す（Alt+Tab なら、選んでいるウィンドウに切り替わる）:
 * - 押し始めたときのレイヤーが解除された（&mo のレイヤーに置いて、そのレイヤーのキーを離したとき。Default は
 *   解除されないので対象外。combos・hold-tap の中から押すと ZMK v0.3.0 はレイヤーを Default として渡すので、
 *   これでは離さない）
 * - ほかのキーの入力（キーコードの「押す」）が届いた（そのキーより先に修飾キーを離すので、そのキーは修飾キーなしで届く）
 * - 接続先（USB・BLE プロファイル）が変わった
 * - 別の修飾キーの &carry を押した（前の修飾キーを離してから、新しい修飾キーで始める）
 * - 送るキーを離してから timeout-ms の間、&carry のキーを押さなかった（timeout-ms が 0 でないとき。押している間は
 *   数えない。Default のレイヤーに置いたキーや、コンボ・hold-tap の中のキーで、修飾キーが押されたまま残らないように）
 * zmk-tri-state（urob）の swapper と同じ考え方で、同じ修飾キーのキーどうしは修飾キーを共有する
 * （&carry LALT TAB と &carry LALT LS(TAB) のどちらから押し始めても、途中で入れ替えても、Alt は押したまま。
 * 離すのも1回だけ）。
 *
 * 送るキーを重ねて押したとき（1 つを離す前に別のキーを押した、など）は、押しているほうを先に離してから
 * 次を押す（同じキーを離さずに押し重ねると、PC には2回目の押下として届かないため）。
 *
 * 制約: 送る修飾キー・キーはふつうのキー入力として出すので、長押しの判定中のキー（&mt2・&num_mo など）があると、
 * ZMK の hold-tap が修飾キーを預かり、判定が決まるまで PC に届かない（終わりに修飾キーを離すのが
 * 遅れて、その間に押したキーが切り替えの画面に届くことがある）。Alt コードの送信中の入力として預けられる必要が
 * あるので、hold-tap より後から流すことはしない。
 *
 * 状態はシステムワークキューで触る（behavior のコールバック、listener、接続先の切り替えのワーク）。
 */

#define DT_DRV_COMPAT zmk_behavior_carry

#include <zephyr/device.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <drivers/behavior.h>

#include <zmk/behavior.h>
#include <zmk/event_manager.h>
#include <zmk/events/endpoint_changed.h>
#include <zmk/events/keycode_state_changed.h>
#include <zmk/events/layer_state_changed.h>
#include <zmk/keymap.h>

#include <dt-bindings/zmk/keys.h>

#include "alt_code.h"
#include "layer_lock.h"

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

/* 修飾キーを押したままにしている */
static bool active;
/* 押したままにしている修飾キー（割り当ての 1 つ目の引数） */
static uint32_t active_mod;
/* 押し始めたときのレイヤー（このレイヤーが解除されたら修飾キーを離す） */
static int active_layer;
/* 今押している送るキー（押していなければ 0） */
static uint32_t held_key;
/* held_key を押したキーの位置（離したキーが、押したままのキーかを見分ける） */
static uint32_t held_key_position;
/* 自分の送っているキー入力（ほかのキーの入力と見分ける） */
static bool raising;
/* 自分のキー入力を送っている最中に、押し始めたレイヤーが解除された（送り終えてから終える） */
static bool end_after_raise;
/* 時間切れまでの時間（押し始めたキーの定義の timeout-ms。0 なら時間切れにしない） */
static uint32_t active_timeout_ms;

struct behavior_carry_config {
    uint32_t timeout_ms;
};

static void timeout_work_cb(struct k_work *work);
static K_WORK_DELAYABLE_DEFINE(timeout_work, timeout_work_cb);

/* 時間切れを数え直す（送るキーを離したとき） */
static void restart_timeout(void) {
    if (active && active_timeout_ms > 0) {
        k_work_reschedule(&timeout_work, K_MSEC(active_timeout_ms));
    }
}

static void raise_key(uint32_t keycode, bool pressed) {
    raising = true;
    raise_zmk_keycode_state_changed_from_encoded(keycode, pressed, k_uptime_get());
    raising = false;
}

/* 修飾キーを離して、終える（押したままの送るキーも先に離す。ほかのキーで終えたとき、
 * そのキーが送るキーと一緒に届かないように） */
static void end_carry(void) {
    if (!active) {
        return;
    }
    active = false;
    k_work_cancel_delayable(&timeout_work);
    if (held_key != 0) {
        raise_key(held_key, false);
        held_key = 0;
    }
    raise_key(active_mod, false);
}

static void timeout_work_cb(struct k_work *work) {
    ARG_UNUSED(work);
    // 送るキーを押している間は終えない（離したときに数え直す）
    if (active && held_key == 0) {
        end_carry();
    }
}

static int on_carry_binding_pressed(struct zmk_behavior_binding *binding,
                                    struct zmk_behavior_binding_event event) {
    const uint32_t mod = binding->param1;
    const uint32_t key = binding->param2;
    const struct device *dev = zmk_behavior_get_binding(binding->behavior_dev);
    const struct behavior_carry_config *cfg = dev->config;
    if (mod == 0 || key == 0) {
        LOG_WRN("Carry: needs a modifier and a key");
        return ZMK_BEHAVIOR_OPAQUE;
    }
    if (active && active_mod != mod) {
        // 別の修飾キーで続けていた: そちらを終えてから、新しい修飾キーで始める
        end_carry();
    }
    if (!active) {
        active = true;
        active_mod = mod;
        active_layer = event.layer;
        end_after_raise = false;
        raise_key(mod, true);
    }
    // 押している間は時間切れを数えない（離したときに数え直す）。時間は、最後に押したキーの定義のもの
    active_timeout_ms = cfg->timeout_ms;
    k_work_cancel_delayable(&timeout_work);
    // 別のキーで送るキーを押したままなら、先に離す（離さずに押し重ねると、PC に押下として届かない）
    if (held_key != 0) {
        raise_key(held_key, false);
    }
    held_key = key;
    held_key_position = event.position;
    raise_key(key, true);
    // 送ったキーの処理の中でレイヤーが解除された（Num Word が Tab で終わったなど）: 送り終えてから終える
    // （処理の中で終えると、「押す」が PC に届く前に「離す」を送ってしまい、キーが押されたままになる）
    if (end_after_raise) {
        end_after_raise = false;
        end_carry();
    }
    return ZMK_BEHAVIOR_OPAQUE;
}

static int on_carry_binding_released(struct zmk_behavior_binding *binding,
                                     struct zmk_behavior_binding_event event) {
    // 後から押した別のキーに引き継いでいたら、そちらの分は離さない（同じ送るキーでも、位置で見分ける）
    if (held_key != 0 && held_key == binding->param2 && held_key_position == event.position) {
        raise_key(held_key, false);
        held_key = 0;
        restart_timeout();
    }
    // 「離す」の処理の中でレイヤーを解除するものは今はないが、念のため押したときと同じく扱う
    if (end_after_raise) {
        end_after_raise = false;
        end_carry();
    }
    return ZMK_BEHAVIOR_OPAQUE;
}

static const struct behavior_driver_api behavior_carry_driver_api = {
    .binding_pressed = on_carry_binding_pressed,
    .binding_released = on_carry_binding_released,
};

/* 接続先が変わった: 修飾キーを離す（ZMK は切り替えで PC へ送る状態を消すが、修飾キーの押した数は残るので、
 * 離して数を戻す）。通知は別のスレッドから届くことがあるので、ワークで行う */
static void end_work_handler(struct k_work *work) { end_carry(); }

static K_WORK_DEFINE(end_work, end_work_handler);

static int carry_listener(const zmk_event_t *eh) {
    if (!active) {
        return ZMK_EV_EVENT_BUBBLE;
    }
    const struct zmk_keycode_state_changed *kc = as_zmk_keycode_state_changed(eh);
    if (kc != NULL) {
        // ほかのキーの「押す」: そのキーより先に修飾キーを離す（この listener は ZMK 本体の HID への反映より前に呼ばれる）。
        // Alt コードの送信が自分で送るキー（テンキーの数字・IME オン など）では終えない（送っている間に始めた
        // ものが、送信の続きで終わらないように。ふつうは ZMK 本体の hold-tap・sticky key より後から流れて
        // ここには届かない。届くビルドのために見分ける）。この listener は Alt コードの listener より前にある
        // （CMakeLists.txt）ので、Alt コードが預けて後から通し直す入力は見ない（届いた時点で見ている）
        if (kc->state && !raising && !alt_code_is_own_event(kc)) {
            end_carry();
        }
        return ZMK_EV_EVENT_BUBBLE;
    }
    const struct zmk_layer_state_changed *ly = as_zmk_layer_state_changed(eh);
    if (ly != NULL) {
        // 解除の出来事でも、まだ有効なら終えない（固定したレイヤーは、&to などで解除されても固定の listener が
        // 有効にし直す。この listener はそれより先に呼ばれるので、固定しているかも見る）
        if (!ly->state && ly->layer == active_layer && !zmk_keymap_layer_active(active_layer) &&
            !layer_lock_is_locked(active_layer)) {
            if (raising) {
                end_after_raise = true;
            } else {
                end_carry();
            }
        }
        return ZMK_EV_EVENT_BUBBLE;
    }
    if (as_zmk_endpoint_changed(eh) != NULL) {
        k_work_submit(&end_work);
    }
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(behavior_carry, carry_listener);
ZMK_SUBSCRIPTION(behavior_carry, zmk_keycode_state_changed);
ZMK_SUBSCRIPTION(behavior_carry, zmk_layer_state_changed);
ZMK_SUBSCRIPTION(behavior_carry, zmk_endpoint_changed);

#define CARRY_INST(n)                                                                            \
    BUILD_ASSERT(DT_INST_PROP(n, timeout_ms) >= 0 && DT_INST_PROP(n, timeout_ms) <= 600000,        \
                 "carry: timeout-ms is out of range (0-600000 ms)");                               \
    static const struct behavior_carry_config behavior_carry_config_##n = {                        \
        .timeout_ms = DT_INST_PROP(n, timeout_ms),                                                 \
    };                                                                                             \
    BEHAVIOR_DT_INST_DEFINE(n, NULL, NULL, NULL, &behavior_carry_config_##n, POST_KERNEL,          \
                            CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, &behavior_carry_driver_api);

DT_INST_FOREACH_STATUS_OKAY(CARRY_INST)
