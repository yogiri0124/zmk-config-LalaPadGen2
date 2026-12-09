/*
 * キーコードの出どころのキー位置（固定の behavior の「続けて打つ間だけ」（&word）の、位置とキーコードの両方で見る条件と、打鍵の記録が使う）。
 *
 * キーコードの出来事は、どのキー位置から出たかを持っていない。「最後に押されたキー位置」で決めると、コンボや
 * hold-tap が預かったキーで取り違える（預かりが解けてキーコードが出るときには、別のキーが後から押されている）。
 * そこで、出来事の時刻で突き合わせる: ZMK は、キー位置の出来事の時刻を、キーマップ → behavior → キーコードの
 * 出来事へ、そのまま渡す（&kp、hold-tap の長押し・タップ、sticky key、mod-morph、自作の &morph・&ctx。hold-tap は、
 * 決まるのが後になっても、押したときの時刻を渡す。コンボと hold-tap が預かって通し直す出来事も、時刻は変わらない）。
 * ここでは、押されたキー位置と時刻を新しい順に覚えておき、キーコードの時刻から引く。
 *
 * わからないもの（0 を返す）: 押した時刻を渡さないもの（マクロ・かな・文の表など、後から自分の時刻で送るもの。
 * 位置のない呼び出し）。成立したコンボのキーコードは、最初に押したコンボのキーの時刻を持つので、そのキーの
 * 位置になる。同じ時刻（ミリ秒）に押されたキーが 2 つ以上あれば、全部を返す（どれのものかは、使う側が決める）。
 *
 * コンボ・hold-tap より前（自作モジュールは ZMK 本体より先にリンクされる）で、キー位置の出来事を止める listener
 * （入力の中継・リーダーキー）より後ろに置く（CMakeLists.txt）。キーボードが押した順に 1 回ずつ届く。コンボが
 * 通し直した出来事がもう一度届いたときは、同じ時刻・同じ位置なので、足さない。
 */

#include <zephyr/kernel.h>

#include <zmk/event_manager.h>
#include <zmk/events/position_state_changed.h>

#include "key_origin.h"

/* 覚えておく「押す」の数（古いものから上書きする。長押しで後から出るキーコードも、その間に押したキーが
 * これより少なければ引ける） */
#define HISTORY_LEN 16

struct press {
    int64_t timestamp;
    uint32_t position;
};

static struct press history[HISTORY_LEN];
static size_t history_count;
static size_t history_next;

size_t key_origin_positions(int64_t timestamp, uint32_t positions[KEY_ORIGIN_MAX]) {
    size_t found = 0;
    for (size_t i = 0; i < history_count && found < KEY_ORIGIN_MAX; i++) {
        if (history[i].timestamp == timestamp) {
            positions[found++] = history[i].position;
        }
    }
    return found;
}

static int key_origin_listener(const zmk_event_t *eh) {
    const struct zmk_position_state_changed *pos = as_zmk_position_state_changed(eh);
    if (pos == NULL || !pos->state) {
        return ZMK_EV_EVENT_BUBBLE;
    }
    for (size_t i = 0; i < history_count; i++) {
        if (history[i].timestamp == pos->timestamp && history[i].position == pos->position) {
            return ZMK_EV_EVENT_BUBBLE;
        }
    }
    history[history_next] = (struct press){.timestamp = pos->timestamp, .position = pos->position};
    history_next = (history_next + 1) % HISTORY_LEN;
    if (history_count < HISTORY_LEN) {
        history_count++;
    }
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(key_origin, key_origin_listener);
ZMK_SUBSCRIPTION(key_origin, zmk_position_state_changed);
