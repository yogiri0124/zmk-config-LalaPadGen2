/*
 * 固定の behavior（behavior_latch.c）の「続けて打つ間だけ」（&word）の、キーマップの後ろの listener。
 *
 * キーマップのキーの「押す」を、ZMK 本体のキーマップの listener が処理し終えたところで受け取り、
 * behavior_latch.c に知らせる（latch_position_resolved）。ここまで届くのは、コンボ・hold-tap の
 * 預かりが解けて、キーマップがそのキーの割り当てを選び終えたキーだけで、届く順は、割り当てが選ばれた順になる。
 *
 * listener はリンクの順に呼ばれる。自作モジュールのほかのファイルは app に足すので、ZMK 本体（コンボ・hold-tap・
 * キーマップ）より前に並ぶ。このファイルだけは別のライブラリにして、app より後ろにリンクする（CMakeLists.txt）。
 * キーマップの listener より後ろに並んでいることは、リンクのときに確かめる（latch_tail.ld。並びが違えば
 * ビルドが失敗する）。
 */

#include <zephyr/kernel.h>

#include <zmk/event_manager.h>
#include <zmk/events/position_state_changed.h>

#include "latch.h"

static int latch_tail_listener(const zmk_event_t *eh) {
    const struct zmk_position_state_changed *pos = as_zmk_position_state_changed(eh);
    if (pos != NULL && pos->state) {
        latch_position_resolved(pos->position);
    }
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(latch_tail, latch_tail_listener);
ZMK_SUBSCRIPTION(latch_tail, zmk_position_state_changed);
