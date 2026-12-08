/*
 * リーダーキー（zmk,behavior-leader、引数 1 つ: リーダーの番号）。押したあと、キーを順に押すと、keymap のルートの
 * 並びの表（zmk,leader-sequences）に書いた並びのキーを出す:
 *   leader_sequences {
 *       compatible = "zmk,leader-sequences";
 *       date    { key-positions = <18 20>; bindings = <&mc3>; };                       // リーダー → 18 → 20
 *       date_ja { key-positions = <18 20>; bindings = <&mc4>; layers = <KANA_LAYER>; }; // かなのレイヤーのときはこちら
 *       mail    { key-positions = <26>;    bindings = <&mc5>; leader = <1>; };          // &leader 1 の並び
 *   };
 * 並びはキーの位置で書くので、どのレイヤーでも（かなのレイヤーでも）同じ位置で使える。トラックパッドのタップ・
 * ジェスチャーの位置（52〜67）も書ける。
 *
 * 動き:
 * - &leader N を押すと始まる。始まっている間に押したキーは、キーマップには渡さず（そのキーの割り当ては働かない。
 *   離したときも渡さない）、押した位置を順に覚える。
 * - 覚えた並びが、表の並び（同じ番号 N、layers が合うもの）のどれかと同じになり、それより長い候補がなければ、
 *   その bindings のキーを押してすぐ離して、終わる。
 * - 同じ並びで、もっと長い候補もあるとき（18 と 18 20 の両方があるときの 18）は、次のキーか時間切れを待つ。
 *   次のキーで長い候補に続かなければ、短いほうを出して終わり、そのキーは、ふつうのキーとしてキーマップに渡す。
 *   時間切れなら、短いほうを出して終わる。
 * - 表のどの並びにも続かないキーを押したら、何も出さずに終わる（そのキーは捨てる）。
 * - やめるには: 時間切れ（timeout-ms。キーを押すたびに数え直す）を待つか、始めたリーダーキーをもう一度押す。
 * - 同じ並びがいくつも当てはまるときは、layers に書いた有効なレイヤーがいちばん上のものを使う（layers のない並びは、
 *   いちばん下。同じなら先に書いたもの）。
 * 出すキーは、リーダーキーを押した位置・レイヤーで押したものとして渡す。
 *
 * この listener は、キー位置の出来事の中継（position_relay.c）のすぐ後に足す（CMakeLists.txt）。始まっている間のキーは、
 * ほかのモジュール（かなの同時押し・固定・オートマウスレイヤー・キー位置の送信）にも、ZMK 本体（combos・hold-tap・
 * キーマップ）にも届かない（押していないのと同じ扱い。PC のアプリへのキー位置の送信にも出ない）。
 * 始まる前から押していたキーの「離した」は、そのまま通す。
 *
 * 状態はシステムワークキューで触る（behavior のコールバック、listener、時間切れのワーク）。
 */

#define DT_DRV_COMPAT zmk_behavior_leader

#include <zephyr/device.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/atomic.h>
#include <drivers/behavior.h>

#include <zmk/behavior.h>
#include <zmk/event_manager.h>
#include <zmk/events/position_state_changed.h>
#include <zmk/keymap.h>
#include <zmk/matrix.h>

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

#if !DT_HAS_COMPAT_STATUS_OKAY(zmk_leader_sequences)
#error "leader: add a zmk,leader-sequences node to the keymap root (it may have no sequences)"
#endif

#define SEQS_NODE DT_COMPAT_GET_ANY_STATUS_OKAY(zmk_leader_sequences)

BUILD_ASSERT(DT_NUM_INST_STATUS_OKAY(zmk_leader_sequences) == 1,
             "leader: put exactly one zmk,leader-sequences node in the keymap");

#define TIMEOUT_MS DT_PROP(SEQS_NODE, timeout_ms)
BUILD_ASSERT(TIMEOUT_MS >= 1 && TIMEOUT_MS <= 60000,
             "leader: timeout-ms is out of range (1-60000 ms)");

/* 並びのキーの数の上限 */
#define LEADER_MAX_KEYS 8

/* ---- 並びの表 ---- */

struct leader_seq {
    uint32_t leader;
    const uint32_t *positions;
    uint8_t positions_len;
    /* 使うレイヤー（layers_len が 0 なら、いつでも） */
    const uint32_t *layers;
    uint8_t layers_len;
    struct zmk_behavior_binding binding;
};

#define SEQ_HAS_LAYERS(node) DT_NODE_HAS_PROP(node, layers)
#define SEQ_POSITIONS_NAME(node) _CONCAT(leader_seq_positions_, DT_DEP_ORD(node))
#define SEQ_LAYERS_NAME(node) _CONCAT(leader_seq_layers_, DT_DEP_ORD(node))

#define SEQ_POSITION_CHECK(node, prop, idx)                                                        \
    BUILD_ASSERT(DT_PROP_BY_IDX(node, prop, idx) < ZMK_KEYMAP_LEN,                                 \
                 "leader sequence: key-positions has a position outside the keymap");
#define SEQ_LAYER_CHECK(node, prop, idx)                                                           \
    BUILD_ASSERT(DT_PROP_BY_IDX(node, prop, idx) < ZMK_KEYMAP_LAYERS_LEN,                          \
                 "leader sequence: layers has a layer that does not exist");

#define SEQ_CHECK(node)                                                                            \
    BUILD_ASSERT(DT_PROP_LEN(node, key_positions) >= 1 &&                                          \
                     DT_PROP_LEN(node, key_positions) <= LEADER_MAX_KEYS,                          \
                 "leader sequence: key-positions must have 1 to 8 entries");                       \
    BUILD_ASSERT(DT_PROP_LEN(node, bindings) == 1,                                                 \
                 "leader sequence: bindings must have exactly one entry");                         \
    DT_FOREACH_PROP_ELEM(node, key_positions, SEQ_POSITION_CHECK)                                  \
    COND_CODE_1(SEQ_HAS_LAYERS(node), (DT_FOREACH_PROP_ELEM(node, layers, SEQ_LAYER_CHECK)), ())

#define SEQ_ARRAYS_DEFINE(node)                                                                    \
    static const uint32_t SEQ_POSITIONS_NAME(node)[] = DT_PROP(node, key_positions);               \
    COND_CODE_1(SEQ_HAS_LAYERS(node),                                                              \
                (static const uint32_t SEQ_LAYERS_NAME(node)[] = DT_PROP(node, layers);), ())

/* 最後のコンマまで含める（表の終わりに、使わない 1 行を足して、並びが 0 個でも配列を作れるようにする） */
#define SEQ_ENTRY(node)                                                                            \
    {                                                                                              \
        .leader = DT_PROP(node, leader),                                                           \
        .positions = SEQ_POSITIONS_NAME(node),                                                     \
        .positions_len = DT_PROP_LEN(node, key_positions),                                         \
        .layers = COND_CODE_1(SEQ_HAS_LAYERS(node), (SEQ_LAYERS_NAME(node)), (NULL)),              \
        .layers_len = COND_CODE_1(SEQ_HAS_LAYERS(node), (DT_PROP_LEN(node, layers)), (0)),         \
        .binding = ZMK_KEYMAP_EXTRACT_BINDING(0, node),                                            \
    },

DT_FOREACH_CHILD(SEQS_NODE, SEQ_CHECK)
DT_FOREACH_CHILD(SEQS_NODE, SEQ_ARRAYS_DEFINE)

static const struct leader_seq seqs[] = {DT_FOREACH_CHILD(SEQS_NODE, SEQ_ENTRY){0}};

#define SEQ_COUNT (ARRAY_SIZE(seqs) - 1)

/* ---- 状態 ---- */

/* 始まっている（次のキーを待っている） */
static bool active;
/* 始めたリーダーの番号と、リーダーキーを押したときの出来事（出すキーに渡す位置・レイヤー） */
static uint32_t active_leader;
static struct zmk_behavior_binding_event active_event;
/* 押した位置の並び */
static uint32_t pressed[LEADER_MAX_KEYS];
static uint8_t pressed_len;
/* キーマップに渡さなかった「押した」の位置（「離した」も渡さない） */
static ATOMIC_DEFINE(swallowed, ZMK_KEYMAP_LEN);

static void timeout_work_handler(struct k_work *work);
static K_WORK_DELAYABLE_DEFINE(timeout_work, timeout_work_handler);

/* 並び seq を今使えるなら、優先の度合い（1 以上。layers のいちばん上の有効なレイヤー + 2、layers がなければ 1）。
 * 使えなければ 0 */
static uint32_t seq_rank(const struct leader_seq *seq) {
    if (seq->leader != active_leader) {
        return 0;
    }
    if (seq->layers_len == 0) {
        return 1;
    }
    uint32_t rank = 0;
    for (size_t i = 0; i < seq->layers_len; i++) {
        if (zmk_keymap_layer_active(seq->layers[i])) {
            rank = MAX(rank, seq->layers[i] + 2);
        }
    }
    return rank;
}

/* 覚えた並びが、seq の並びの頭と同じか */
static bool seq_has_prefix(const struct leader_seq *seq) {
    if (seq->positions_len < pressed_len) {
        return false;
    }
    for (size_t i = 0; i < pressed_len; i++) {
        if (seq->positions[i] != pressed[i]) {
            return false;
        }
    }
    return true;
}

/* 覚えた並びを調べる。*exact = 覚えた並びと同じ並び（優先の度合いがいちばん高いもの。なければ NULL）、
 * *longer = それより長い候補があるか */
static void find_seqs(const struct leader_seq **exact, bool *longer) {
    uint32_t exact_rank = 0;
    *exact = NULL;
    *longer = false;
    for (size_t i = 0; i < SEQ_COUNT; i++) {
        const struct leader_seq *seq = &seqs[i];
        const uint32_t rank = seq_rank(seq);
        if (rank == 0 || !seq_has_prefix(seq)) {
            continue;
        }
        if (seq->positions_len > pressed_len) {
            *longer = true;
        } else if (rank > exact_rank) {
            *exact = seq;
            exact_rank = rank;
        }
    }
}

static void stop(void) {
    active = false;
    pressed_len = 0;
    k_work_cancel_delayable(&timeout_work);
}

/* やめてから、seq のキーを押してすぐ離す（出すキーの処理の中で &leader が押されても、新しく始められるように、先にやめる） */
static void stop_and_fire(const struct leader_seq *seq, int64_t timestamp) {
    struct zmk_behavior_binding_event event = active_event;
    event.timestamp = timestamp;
    stop();
    int err = zmk_behavior_invoke_binding(&seq->binding, event, true);
    if (err >= 0) {
        err = zmk_behavior_invoke_binding(&seq->binding, event, false);
    }
    if (err < 0) {
        LOG_WRN("Leader: failed to invoke %s (err %d)", seq->binding.behavior_dev, err);
    }
}

static void timeout_work_handler(struct k_work *work) {
    if (!active) {
        return;
    }
    // 時間切れ: そこまでの並びと同じ並びがあれば（長い候補を待っていた）、それを出す
    const struct leader_seq *exact = NULL;
    bool longer = false;
    if (pressed_len > 0) {
        find_seqs(&exact, &longer);
    }
    if (exact != NULL) {
        stop_and_fire(exact, k_uptime_get());
    } else {
        LOG_DBG("Leader: timed out");
        stop();
    }
}

/* ---- キー ---- */

static int on_leader_binding_pressed(struct zmk_behavior_binding *binding,
                                     struct zmk_behavior_binding_event event) {
    if (active) {
        // 始まっている間に、hold-tap のタップなど、キー位置の出来事を通らずに押された: やめる
        stop();
        return ZMK_BEHAVIOR_OPAQUE;
    }
    active = true;
    active_leader = binding->param1;
    active_event = event;
    pressed_len = 0;
    k_work_reschedule(&timeout_work, K_MSEC(TIMEOUT_MS));
    return ZMK_BEHAVIOR_OPAQUE;
}

static int on_leader_binding_released(struct zmk_behavior_binding *binding,
                                      struct zmk_behavior_binding_event event) {
    return ZMK_BEHAVIOR_OPAQUE;
}

static const struct behavior_driver_api behavior_leader_driver_api = {
    .binding_pressed = on_leader_binding_pressed,
    .binding_released = on_leader_binding_released,
};

/* ---- キー位置の listener ---- */

static int leader_listener(const zmk_event_t *eh) {
    const struct zmk_position_state_changed *pos = as_zmk_position_state_changed(eh);
    if (pos == NULL || pos->position >= ZMK_KEYMAP_LEN) {
        return ZMK_EV_EVENT_BUBBLE;
    }
    if (!pos->state) {
        // 渡さなかった「押した」の「離した」は渡さない（始まる前から押していたキーの分は通す）
        return atomic_test_and_clear_bit(swallowed, pos->position) ? ZMK_EV_EVENT_HANDLED
                                                                   : ZMK_EV_EVENT_BUBBLE;
    }
    if (!active) {
        return ZMK_EV_EVENT_BUBBLE;
    }

    if (pos->position == active_event.position) {
        // 始めたリーダーキーをもう一度押した: やめる
        atomic_set_bit(swallowed, pos->position);
        stop();
        return ZMK_EV_EVENT_HANDLED;
    }

    // このキーを足す前の並びと同じ並び（長い候補を待っていたもの）
    const struct leader_seq *before = NULL;
    bool longer = false;
    if (pressed_len > 0) {
        find_seqs(&before, &longer);
    }

    const struct leader_seq *exact = NULL;
    longer = false;
    if (pressed_len < LEADER_MAX_KEYS) {
        pressed[pressed_len++] = pos->position;
        find_seqs(&exact, &longer);
    }

    if (exact == NULL && !longer) {
        // どの並びにも続かない
        if (before != NULL) {
            // 短いほうの並びを出して終わる。このキーは、ふつうのキーとしてキーマップに渡す
            stop_and_fire(before, pos->timestamp);
            return ZMK_EV_EVENT_BUBBLE;
        }
        // 何も出さずに終わる（このキーは捨てる）
        LOG_DBG("Leader: no sequence, cancelled at position %u", pos->position);
        atomic_set_bit(swallowed, pos->position);
        stop();
        return ZMK_EV_EVENT_HANDLED;
    }

    atomic_set_bit(swallowed, pos->position);
    if (exact != NULL && !longer) {
        stop_and_fire(exact, pos->timestamp);
    } else {
        // まだ続く（同じ並びがあっても、長い候補があるので待つ）
        k_work_reschedule(&timeout_work, K_MSEC(TIMEOUT_MS));
    }
    return ZMK_EV_EVENT_HANDLED;
}

ZMK_LISTENER(behavior_leader, leader_listener);
ZMK_SUBSCRIPTION(behavior_leader, zmk_position_state_changed);

#define LEADER_INST(n)                                                                             \
    BEHAVIOR_DT_INST_DEFINE(n, NULL, NULL, NULL, NULL, POST_KERNEL,                                \
                            CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, &behavior_leader_driver_api);

DT_INST_FOREACH_STATUS_OKAY(LEADER_INST)
