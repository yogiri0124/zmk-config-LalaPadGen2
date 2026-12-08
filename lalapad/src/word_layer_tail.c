/*
 * 打っている間だけ続くレイヤー（behavior_word_layer.c。Num Word）の、キーマップの後ろの listener。
 *
 * キーマップのキーの「押す」を、ZMK 本体のキーマップの listener が処理し終えたところで受け取り、
 * behavior_word_layer.c に知らせる（word_layer_position_resolved）。ここまで届くのは、コンボ・hold-tap の
 * 預かりが解けて、キーマップがそのキーの割り当てを選び終えたキーだけで、届く順は、割り当てが選ばれた順になる。
 *
 * listener はリンクの順に呼ばれる。自作モジュールのほかのファイルは app に足すので、ZMK 本体（コンボ・hold-tap・
 * キーマップ）より前に並ぶ。このファイルだけは別のライブラリにして、app より後ろにリンクする（CMakeLists.txt）。
 * キーマップの listener より後ろに並んでいることは、リンクのときに確かめる（word_layer_tail.ld。並びが違えば
 * ビルドが失敗する）。
 */

#include <zephyr/kernel.h>

#include <zmk/event_manager.h>
#include <zmk/events/position_state_changed.h>

#include "word_layer.h"

static int word_layer_tail_listener(const zmk_event_t *eh) {
    const struct zmk_position_state_changed *pos = as_zmk_position_state_changed(eh);
    if (pos != NULL && pos->state) {
        word_layer_position_resolved(pos->position);
    }
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(word_layer_tail, word_layer_tail_listener);
ZMK_SUBSCRIPTION(word_layer_tail, zmk_position_state_changed);
