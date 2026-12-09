/*
 * キーマップの後ろの listener。キーマップのキーの「押す」を、ZMK 本体のキーマップの listener が処理し終えた
 * ところで受け取り、使うモジュールに知らせる:
 * - 固定の behavior（behavior_latch.c）の「続けて打つ間だけ」（&word）: 続けるか終えるかを決める
 * - 直前の文字で出すものが変わるキーの位置の規則（behavior_context.c）: キーマップに届いたキーを覚える
 * ここまで届くのは、コンボ・hold-tap の預かりが解けて、キーマップがそのキーの割り当てを選び終えたキーだけで、
 * 届く順は、割り当てが選ばれた順になる。
 *
 * listener はリンクの順に呼ばれる。自作モジュールのほかのファイルは app に足すので、ZMK 本体（コンボ・hold-tap・
 * キーマップ）より前に並ぶ。このファイルだけは別のライブラリにして、app より後ろにリンクする（CMakeLists.txt）。
 * キーマップの listener より後ろに並んでいることは、リンクのときに確かめる（keymap_tail.ld。並びが違えば
 * ビルドが失敗する）。
 */

#include <zephyr/kernel.h>

#include <zmk/event_manager.h>
#include <zmk/events/position_state_changed.h>

#include "context.h"
#include "latch.h"

static int keymap_tail_listener(const zmk_event_t *eh) {
    const struct zmk_position_state_changed *pos = as_zmk_position_state_changed(eh);
    if (pos != NULL && pos->state) {
#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_CONTEXT)
        context_position_resolved(pos->position, pos->timestamp);
#endif
#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_LATCH)
        latch_position_resolved(pos->position);
#endif
    }
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(keymap_tail, keymap_tail_listener);
ZMK_SUBSCRIPTION(keymap_tail, zmk_position_state_changed);
