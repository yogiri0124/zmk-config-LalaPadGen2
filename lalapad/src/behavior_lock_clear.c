/*
 * 固定をすべてやめる behavior（zmk,behavior-lock-clear、引数なし）。
 *
 * 何を固定しているか分からなくなったときに、まとめて元に戻すためのキー。押すと、次をすべてやめる:
 * - 固定の behavior（zmk,behavior-latch）の固定と、次のキーまでの待ち
 *   （修飾キー・クリック・カーソル低速・スクロールスナップ・トラックパッドのキー操作・かなモードなど、
 *   固定のキーでオンにしたものは、どれもこれ）
 * - カーソル低速の入れ切り・次のキーまで（zmk,behavior-cursor-slow の mode で作ったもの。押している間の分は、キーを離せば終わる）
 * - レイヤーの固定（zmk,behavior-layer-lock。固定をやめて、そのレイヤーを解除する。もう一度押して固定を
 *   やめたときと同じ）
 * ZMK 標準の &tog・&to で切り替えたレイヤー、&sk、&caps_word、Num Word と、固定のキーを通さずに &kana_sw で
 * 入ったかなモードは対象にしない。
 */

#define DT_DRV_COMPAT zmk_behavior_lock_clear

#include <zephyr/device.h>
#include <drivers/behavior.h>

#include <zmk/behavior.h>

#include "cursor_slow.h"
#include "latch.h"
#include "layer_lock.h"

#if DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT)

static int on_lock_clear_binding_pressed(struct zmk_behavior_binding *binding,
                                         struct zmk_behavior_binding_event event) {
    latch_clear_all();
    cursor_slow_clear();
    layer_lock_unlock_all();
    return ZMK_BEHAVIOR_OPAQUE;
}

static int on_lock_clear_binding_released(struct zmk_behavior_binding *binding,
                                          struct zmk_behavior_binding_event event) {
    return ZMK_BEHAVIOR_OPAQUE;
}

static const struct behavior_driver_api behavior_lock_clear_driver_api = {
    .binding_pressed = on_lock_clear_binding_pressed,
    .binding_released = on_lock_clear_binding_released,
#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA)
    // 引数なしの behavior として ZMK Studio から割り当てられるようにする
    .get_parameter_metadata = zmk_behavior_get_empty_param_metadata,
#endif // IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA)
};

#define LOCK_CLEAR_INST(n)                                                                         \
    BEHAVIOR_DT_INST_DEFINE(n, NULL, NULL, NULL, NULL, POST_KERNEL,                                \
                            CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, &behavior_lock_clear_driver_api);

DT_INST_FOREACH_STATUS_OKAY(LOCK_CLEAR_INST)

#endif // DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT)
