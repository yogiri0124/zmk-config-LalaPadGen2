/*
 * トラックパッドの基準の角度（zmk,input-processor-tp-angle と、keymap の表 zmk,tp-angles）。
 *
 * トラックパッドの動き（カーソルの X・Y、スクロールの横・縦）を、表で決めた角度だけ回してから、後ろの入力処理へ渡す。
 * リスナーの入力処理の並びの先頭に入れるので、カーソル・スクロールだけでなく、動きをキーに変えるモード・一筆書き
 * （tp_keys.c）の向きにも、同じ角度が効く。区画の位置（触れ始めの座標）は回さない。
 *
 * 表（zmk,tp-angles。keymap のルートに 1 つ。なければ回さない）の子ノード 1 つが 1 件:
 *   pad（左・右・両方）、layers（このレイヤーのどれかが有効なとき。書かなければいつでも）、angle（度）。
 * 当てはまるものがいくつもあるときは、先に書いたもの。どれも当てはまらなければ 0 度（回さない）。
 * 角度は、指を動かした向きを時計回りに回す量（-360〜360。例: 指を右へ動かすとカーソルが右上へ流れるなら、正の角度）。
 *
 * 角度を決めるのは、触れ始めたとき（INPUT_BTN_TOUCH の「触れた」）。指を離して次に触れるまで（離した後の慣性を
 * 含む）、同じ角度を使う（なぞっている途中でレイヤーが変わっても、向きが急に変わらないように）。「触れた」が届かない
 * トラックパッドでは、動きが IDLE_MS より長く途切れた後の最初の動きで決め直す。
 *
 * 回し方: 入力は 1 つの軸ずつ届き、入力処理は、届いた入力の値と種類を書き換えることしかできない（増やせない）。
 * 回した後の量は、X・Y の組（ドライバは X・Y の順に 1 組で送る）がそろうまで決まらないので、2 通りに渡す:
 *
 * (1) 後ろの入力処理・リスナー（カーソル・スクロール）へ: 回した後の量を X・Y それぞれにためておき（1/16384 の目盛り）、
 *     届いた入力 1 つにつき、どちらか 1 つの軸のたまった分（整数の部分）を載せて流す。
 *     - 組の途中の入力（同期なし）は、自分の軸の分を載せる。
 *     - 組の最後の入力（同期つき）は、その組でまだ載せていない軸の分を載せる。1 つだけの組（慣性・スクロールは、
 *       動いた軸だけが届く）なら、たまった量が大きいほうの軸を載せる（入力の種類を、その軸のものに変える）。
 *     載せきれなかった分は、ためたまま次の入力で流すので、動かした量の合計は変わらない（X に載せるときに、同じ組の
 *     Y の分がまだわからないので、Y から X へ回る分が 1 組だけ遅れる）。
 *     残っている分（整数の部分）は、そのトラックパッドの、その動き（カーソルか、スクロールか）が FLUSH_MS より
 *     長く途切れたときに流す（指を止めたとき、離したとき、離した後の慣性が止まったとき）: 同じ入力デバイスの
 *     待ち行列に、目印の入力（INPUT_EV_MSC の LEFTOVER_CODE〜。カーソル用とスクロール用）を入れ（input_report）、
 *     目印がここへ届いたときに、残っている分を 1 つの軸だけ取り出して、その軸の動き（同期つきの 1 つだけの組。
 *     もう回してあるので、回さない）に書き換えて流す。もう 1 つの軸にも残っていれば、目印をもう 1 つ入れる。
 *     残っていなければ、目印を捨てる（残っているかどうかも、目印が届いたときに見る）。
 *     - 残りを取り出すのは、目印が届いたとき（入力を配るスレッド）なので、前の入力は、後ろの入力処理をもう通り
 *       終えている（後ろで捨てられて、取り消す分を、流してしまうことがない）。そのため、入力を、待ち行列を通して
 *       1 つのスレッドで配る方式（CONFIG_INPUT_MODE_THREAD。Zephyr の既定）でだけ使える。
 *     - 待ち行列がいっぱいで目印を入れられなければ、FLUSH_MS 後に入れ直す。
 *     - ためた分は、次の触れ方が始まっても捨てない（もう回してある量なので、角度が変わっても、そのまま流せる）。
 *     目印は、リスナーとほかの処理では何もしない（split_link.c の合図は INPUT_MSC_SCAN で、別の code）。
 *
 * (2) 動きをキーに変える処理（tp_keys.c。この入力処理のすぐ後）へ: (1) の遅れがあると、向きの判定と、指を離した
 *     ときの区切りがずれるので、組ごとに正確に回した量を、入力とは別に渡す（tp_angle_exact）。組の途中の入力では
 *     0、組の最後の入力で、その組の全部（X・Y の両方）を渡す。tp_keys.c は、回しているときは、入力の値ではなく、
 *     こちらを数える。
 *     - tp_keys.c が動きの入力を捨てたとき（キーに変えた・誤タッチなど）は、その入力が (1) にためた分を取り消す
 *       （tp_angle_discard。捨てた動きの残りが、後からカーソル・スクロールへ流れないように）。
 *     - (1) の目印から作った動きは、通した入力の残りなので、tp_keys.c は、いつもそのまま通す
 *       （tp_angle_is_leftover）。
 *
 * 1 未満の端数（tp_keys.c へ渡す分）は、角度を決め直すときに捨てる。0 度のときは、何もせずに通す
 * （tp_angle_exact は false）。
 *
 * 左右のトラックパッドの入力が、別々のスレッドから届いてもよいように、状態は lock で守る。
 */

#define DT_DRV_COMPAT zmk_input_processor_tp_angle

#include <stdlib.h>
#include <zephyr/device.h>
#include <zephyr/input/input.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <drivers/input_processor.h>

#include <zmk/keymap.h>

#include "tp_angle.h"
#include "tp_keys.h"
#include "tp_side.h"

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

/* 残っている分を流す目印（リスナーが何もしない INPUT_EV_MSC。code は、ほかで使っていない番号から 2 つ:
 * カーソル用、スクロール用） */
#define LEFTOVER_TYPE INPUT_EV_MSC
#define LEFTOVER_CODE 0x40
#define LEFTOVER_PAIRS 2
/* 動きがこれより長く途切れたら、残っている分を流す */
#define FLUSH_MS 30

/* 残っている分は、目印が届いたとき（入力を配るスレッド）に取り出す。前の入力が、後ろの入力処理を通り終えた後に
 * なるのは、入力を 1 つのスレッドで順に配る方式のときだけ */
BUILD_ASSERT(IS_ENABLED(CONFIG_INPUT_MODE_THREAD),
             "tp-angle needs CONFIG_INPUT_MODE_THREAD (leftover movement is flushed in the input thread)");

/* 見分ける入力デバイス（トラックパッド）の数 */
#define MAX_SLOTS 4
/* 「触れた」が届かないトラックパッドで、動きがこれより長く途切れたら、角度を決め直す */
#define IDLE_MS 300
/* 回した後の量の目盛り（1 を 16384 とする） */
#define ONE 16384

/* ---- 表 ---- */

struct tp_angle_entry {
    /* 使うトラックパッド（BIT(TP_KEYS_SIDE_LEFT)・BIT(TP_KEYS_SIDE_RIGHT)） */
    uint8_t sides;
    /* 使うレイヤーの ID（num_layers が 0 なら、いつでも） */
    const uint8_t *layers;
    size_t num_layers;
    /* 角度（度。0〜359 にそろえたもの） */
    uint16_t angle;
};

#if DT_HAS_COMPAT_STATUS_OKAY(zmk_tp_angles)

#define TP_ANGLES_NODE DT_COMPAT_GET_ANY_STATUS_OKAY(zmk_tp_angles)

BUILD_ASSERT(DT_NUM_INST_STATUS_OKAY(zmk_tp_angles) == 1,
             "tp-angles: put at most one zmk,tp-angles node in the keymap");

#define TP_ANGLE_NAME(node, kind) _CONCAT(_CONCAT(tp_angle_, kind), DT_DEP_ORD(node))

/* devicetree の数は符号なしで届くので、負の角度（<(-15)>）は、符号つきに読み直す */
#define TP_ANGLE_DEG(node) ((int32_t)DT_PROP(node, angle))

/* pad の並び（yaml の enum の順）: both・left・right */
#define TP_ANGLE_SIDES(node)                                                                       \
    (DT_ENUM_IDX(node, pad) == 0   ? (BIT(TP_KEYS_SIDE_LEFT) | BIT(TP_KEYS_SIDE_RIGHT))             \
     : DT_ENUM_IDX(node, pad) == 1 ? BIT(TP_KEYS_SIDE_LEFT)                                        \
                                   : BIT(TP_KEYS_SIDE_RIGHT))

#define TP_ANGLE_CHECK_LAYER(node, prop, idx)                                                      \
    BUILD_ASSERT(DT_PROP_BY_IDX(node, prop, idx) < TP_KEYS_LAYERS_LEN,                             \
                 "tp-angles: layers is out of range");

#define TP_ANGLE_DEFINE(node)                                                                      \
    BUILD_ASSERT(TP_ANGLE_DEG(node) >= -360 && TP_ANGLE_DEG(node) <= 360,                          \
                 "tp-angles: angle must be -360..360 (degrees)");                                  \
    IF_ENABLED(DT_NODE_HAS_PROP(node, layers),                                                     \
               (DT_FOREACH_PROP_ELEM(node, layers, TP_ANGLE_CHECK_LAYER)                           \
                    static const uint8_t TP_ANGLE_NAME(node, layers)[] = DT_PROP(node, layers);))

/* 最後のコンマまで含める（表の終わりに、使わない 1 行を足して、0 件でも配列を作れるようにする） */
#define TP_ANGLE_ENTRY(node)                                                                       \
    {                                                                                              \
        .sides = TP_ANGLE_SIDES(node),                                                             \
        .layers = COND_CODE_1(DT_NODE_HAS_PROP(node, layers), (TP_ANGLE_NAME(node, layers)),       \
                              (NULL)),                                                             \
        .num_layers = DT_PROP_LEN_OR(node, layers, 0),                                             \
        .angle = (TP_ANGLE_DEG(node) + 360) % 360,                                                 \
    },

DT_FOREACH_CHILD(TP_ANGLES_NODE, TP_ANGLE_DEFINE)

static const struct tp_angle_entry entries[] = {DT_FOREACH_CHILD(TP_ANGLES_NODE, TP_ANGLE_ENTRY){0}};

#else

static const struct tp_angle_entry entries[] = {{0}};

#endif // DT_HAS_COMPAT_STATUS_OKAY(zmk_tp_angles)

#define ENTRY_COUNT (ARRAY_SIZE(entries) - 1)

/* side のトラックパッドの、今の角度（度。0〜359） */
static uint16_t current_angle(uint8_t side) {
    for (size_t i = 0; i < ENTRY_COUNT; i++) {
        const struct tp_angle_entry *e = &entries[i];
        if ((e->sides & BIT(side)) == 0) {
            continue;
        }
        if (e->num_layers == 0) {
            return e->angle;
        }
        for (size_t j = 0; j < e->num_layers; j++) {
            if (zmk_keymap_layer_active(e->layers[j])) {
                return e->angle;
            }
        }
    }
    return 0;
}

/* ---- sin・cos（ONE 倍。0〜90 度の表から引く） ---- */

static const int16_t sin_table[91] = {
    0, 286, 572, 857, 1143, 1428, 1713, 1997, 2280, 2563,
    2845, 3126, 3406, 3686, 3964, 4240, 4516, 4790, 5063, 5334,
    5604, 5872, 6138, 6402, 6664, 6924, 7182, 7438, 7692, 7943,
    8192, 8438, 8682, 8923, 9162, 9397, 9630, 9860, 10087, 10311,
    10531, 10749, 10963, 11174, 11381, 11585, 11786, 11982, 12176, 12365,
    12551, 12733, 12911, 13085, 13255, 13421, 13583, 13741, 13894, 14044,
    14189, 14330, 14466, 14598, 14726, 14849, 14968, 15082, 15191, 15296,
    15396, 15491, 15582, 15668, 15749, 15826, 15897, 15964, 16026, 16083,
    16135, 16182, 16225, 16262, 16294, 16322, 16344, 16362, 16374, 16382,
    16384,
};

static int32_t sin_of(uint16_t deg) {
    deg %= 360;
    if (deg <= 90) {
        return sin_table[deg];
    }
    if (deg <= 180) {
        return sin_table[180 - deg];
    }
    if (deg <= 270) {
        return -sin_table[deg - 180];
    }
    return -sin_table[360 - deg];
}

static int32_t cos_of(uint16_t deg) { return sin_of(deg + 90); }

/* ---- 回す ---- */

/* 1 組で届く 2 つの軸（カーソルの X・Y、スクロールの横・縦）の分 */
struct axis_pair {
    /* 後ろへ流す分: 回した後の量で、まだ流していない分（ONE 倍。指を動かした向きで、右・下が正） */
    int64_t x, y;
    /* 今の組で、もう載せた軸 */
    bool x_sent, y_sent;
    /* tp_keys.c へ渡す分: 回した後の量で、まだ渡していない分（ONE 倍。組の最後に、整数の部分を渡す） */
    int64_t exact_x, exact_y;
    /* 最後に動きを回した時刻と、その後、途切れたか（残っている分を流すか）をまだ確かめていないか */
    uint32_t moved_ms;
    bool check_flush;
};

struct slot {
    /* この入力デバイスの分（NULL なら空き） */
    const struct device *dev;
    uint8_t side;
    /* INPUT_BTN_TOUCH が届いたことがあるか */
    bool touch_known;
    /* 角度を決めたことがあるか、最後に動きを受け取った時刻 */
    bool started;
    uint32_t last_ms;
    /* 今の触れ方の角度（度）と、その sin・cos（ONE 倍） */
    uint16_t angle;
    int32_t sin, cos;
    struct axis_pair cursor;
    struct axis_pair scroll;

    /* ここから下は、直前に通した入力 1 つについて（後ろの tp_keys.c が、その入力を受け取っている間に使う。
     * 入力が届くたびに消す） */
    /* 回した動きの入力か。tp_keys.c へ渡す量（tp_angle_exact） */
    bool exact_valid;
    bool exact_frame_end;
    int32_t exact_dx, exact_dy;
    /* 回した動きの入力が、後ろへ流す分を増やした量（足した分から、その入力に載せた分を引いたもの。
     * tp_angle_discard で引く。undo が NULL なら、なし） */
    struct axis_pair *undo;
    int64_t undo_x, undo_y;
    /* 残っていた分の目印から作った動きか（tp_angle_is_leftover） */
    bool leftover_event;
};

static struct k_spinlock lock;
static struct slot slots[MAX_SLOTS];

static void flush_work_handler(struct k_work *work);
static K_WORK_DELAYABLE_DEFINE(flush_work, flush_work_handler);

static struct slot *find_slot(const struct device *dev, bool create) {
    for (size_t i = 0; i < MAX_SLOTS; i++) {
        if (slots[i].dev == dev) {
            return &slots[i];
        }
    }
    for (size_t i = 0; create && i < MAX_SLOTS; i++) {
        if (slots[i].dev == NULL) {
            slots[i].dev = dev;
            slots[i].side = tp_side_of(dev);
            return &slots[i];
        }
    }
    return NULL;
}

/* 角度を決め直す（新しい触れ方の始まり）。後ろへ流す分（もう回してある）は、ためたままにする */
static void begin_touch(struct slot *s) {
    s->started = true;
    s->angle = current_angle(s->side);
    s->sin = sin_of(s->angle);
    s->cos = cos_of(s->angle);
    s->cursor.exact_x = s->cursor.exact_y = 0;
    s->scroll.exact_x = s->scroll.exact_y = 0;
    // 組の途中で終わっていた（続きが届かなかった）ときも、次は新しい組
    s->cursor.x_sent = s->cursor.y_sent = false;
    s->scroll.x_sent = s->scroll.y_sent = false;
}

/* ためた量の整数の部分を取り出す（0 に向かって切り捨て。残りは次に回す） */
static int32_t take_whole(int64_t *acc) {
    const int32_t out = (int32_t)(*acc / ONE);
    *acc -= (int64_t)out * ONE;
    return out;
}

/* 動きの入力 1 つを回す（event の値と種類を書き換え、tp_keys.c へ渡す量を決める） */
static void rotate(struct slot *s, struct input_event *event) {
    const bool is_cursor = event->code == INPUT_REL_X || event->code == INPUT_REL_Y;
    const bool is_x = event->code == INPUT_REL_X || event->code == INPUT_REL_HWHEEL;
    struct axis_pair *p = is_cursor ? &s->cursor : &s->scroll;
    // 指を動かした向きにそろえる（ドライバは、横ホイールを、指を左へ動かした量で送る）
    const int32_t v = event->code == INPUT_REL_HWHEEL ? -event->value : event->value;
    // 時計回りに回す（下が正なので、x' = x cos - y sin、y' = x sin + y cos）
    const int64_t to_x = is_x ? (int64_t)v * s->cos : -(int64_t)v * s->sin;
    const int64_t to_y = is_x ? (int64_t)v * s->sin : (int64_t)v * s->cos;

    // tp_keys.c へ: 組の最後に、その組の全部を渡す
    p->exact_x += to_x;
    p->exact_y += to_y;
    s->exact_valid = true;
    s->exact_frame_end = event->sync;
    s->exact_dx = event->sync ? take_whole(&p->exact_x) : 0;
    s->exact_dy = event->sync ? take_whole(&p->exact_y) : 0;

    // 後ろへ: 届いた入力 1 つに、1 つの軸の分を載せる
    p->moved_ms = k_uptime_get_32();
    p->check_flush = true;
    p->x += to_x;
    p->y += to_y;
    bool out_x;
    if (!event->sync) {
        // 組の途中: 自分の軸の分を載せる
        out_x = is_x;
    } else if (p->x_sent || p->y_sent) {
        // 組の最後: まだ載せていない軸の分を載せる
        out_x = !p->x_sent;
    } else {
        // 1 つだけの組: たまった量が大きいほうを載せる
        out_x = llabs(p->x) >= llabs(p->y);
    }
    if (event->sync) {
        p->x_sent = p->y_sent = false;
    } else if (out_x) {
        p->x_sent = true;
    } else {
        p->y_sent = true;
    }

    const int32_t out = take_whole(out_x ? &p->x : &p->y);
    // この入力が増やした量を覚えておく（tp_angle_discard）
    s->undo = p;
    s->undo_x = to_x - (out_x ? (int64_t)out * ONE : 0);
    s->undo_y = to_y - (out_x ? 0 : (int64_t)out * ONE);
    if (is_cursor) {
        event->code = out_x ? INPUT_REL_X : INPUT_REL_Y;
        event->value = out;
    } else {
        event->code = out_x ? INPUT_REL_HWHEEL : INPUT_REL_WHEEL;
        event->value = out_x ? -out : out;
    }
}

bool tp_angle_exact(const struct device *dev, int32_t *dx, int32_t *dy, bool *frame_end) {
    bool valid = false;
    k_spinlock_key_t key = k_spin_lock(&lock);
    const struct slot *s = find_slot(dev, false);
    if (s != NULL && s->exact_valid) {
        valid = true;
        *dx = s->exact_dx;
        *dy = s->exact_dy;
        *frame_end = s->exact_frame_end;
    }
    k_spin_unlock(&lock, key);
    return valid;
}

void tp_angle_discard(const struct device *dev) {
    bool undone = false;
    k_spinlock_key_t key = k_spin_lock(&lock);
    struct slot *s = find_slot(dev, false);
    if (s != NULL && s->undo != NULL) {
        undone = true;
        // この入力が足した分と、この入力に載せた分（後ろで捨てられた）を、どちらもなかったことにする
        s->undo->x -= s->undo_x;
        s->undo->y -= s->undo_y;
        // 残っている分が変わったので、途切れたら、もう一度確かめる
        s->undo->check_flush = true;
        s->undo = NULL;
    }
    k_spin_unlock(&lock, key);
    if (undone) {
        k_work_schedule(&flush_work, K_MSEC(FLUSH_MS));
    }
}

bool tp_angle_is_leftover(const struct device *dev) {
    k_spinlock_key_t key = k_spin_lock(&lock);
    const struct slot *s = find_slot(dev, false);
    const bool leftover = s != NULL && s->leftover_event;
    k_spin_unlock(&lock, key);
    return leftover;
}

/* 途切れた動き（トラックパッドごと、カーソル・スクロールごと）があれば、残っている分を流す目印を待ち行列に入れる
 * （残っているかどうかは、目印が届いたときに、入力を配るスレッドで見る）。まだ途切れていない動きがあれば、
 * 途切れる時刻にもう一度確かめる */
static void flush_work_handler(struct k_work *work) {
    ARG_UNUSED(work);
    // 次に確かめるまでの時間（-1 なら、確かめるものがない）
    int32_t next_ms = -1;
    for (size_t i = 0; i < MAX_SLOTS; i++) {
        for (size_t pair = 0; pair < LEFTOVER_PAIRS; pair++) {
            bool send = false;
            k_spinlock_key_t key = k_spin_lock(&lock);
            struct slot *s = &slots[i];
            struct axis_pair *p = pair == 0 ? &s->cursor : &s->scroll;
            const struct device *dev = s->dev;
            if (dev != NULL && p->check_flush) {
                const uint32_t idle = k_uptime_get_32() - p->moved_ms;
                if (idle >= FLUSH_MS) {
                    p->check_flush = false;
                    send = true;
                } else {
                    const int32_t wait = FLUSH_MS - (int32_t)idle;
                    next_ms = next_ms < 0 ? wait : MIN(next_ms, wait);
                }
            }
            k_spin_unlock(&lock, key);
            if (send &&
                input_report(dev, LEFTOVER_TYPE, LEFTOVER_CODE + pair, 0, false, K_NO_WAIT) != 0) {
                // 待ち行列がいっぱい: 後で入れ直す
                LOG_DBG("tp-angle: could not queue the leftover marker");
                key = k_spin_lock(&lock);
                p->check_flush = true;
                k_spin_unlock(&lock, key);
                next_ms = next_ms < 0 ? FLUSH_MS : MIN(next_ms, FLUSH_MS);
            }
        }
    }
    if (next_ms >= 0) {
        k_work_reschedule(&flush_work, K_MSEC(next_ms));
    }
}

static int tp_angle_handle_event(const struct device *dev, struct input_event *event,
                                 uint32_t param1, uint32_t param2,
                                 struct zmk_input_processor_state *state) {
    ARG_UNUSED(dev);
    ARG_UNUSED(param1);
    ARG_UNUSED(param2);
    ARG_UNUSED(state);
    if (ENTRY_COUNT == 0) {
        return ZMK_INPUT_PROC_CONTINUE;
    }
    const bool is_touch = event->type == INPUT_EV_KEY && event->code == INPUT_BTN_TOUCH;
    const bool is_leftover = event->type == LEFTOVER_TYPE && event->code >= LEFTOVER_CODE &&
                             event->code < LEFTOVER_CODE + LEFTOVER_PAIRS;
    const bool is_motion =
        event->type == INPUT_EV_REL &&
        (event->code == INPUT_REL_X || event->code == INPUT_REL_Y ||
         event->code == INPUT_REL_WHEEL || event->code == INPUT_REL_HWHEEL);

    // 途切れたら、残っている分を流すか確かめる（flush_work_handler を予約する）
    bool check_later = false;
    bool drop = false;
    // 残りを流した後、もう 1 つの軸にも残っている（目印をもう 1 つ入れる）
    bool more = false;
    const uint16_t leftover_code = event->code;
    k_spinlock_key_t key = k_spin_lock(&lock);
    struct slot *s = find_slot(event->dev, true);
    if (s != NULL) {
        // 直前の入力についての覚えは、どの入力が届いても消す
        s->exact_valid = false;
        s->undo = NULL;
        s->leftover_event = false;
    }
    if (s == NULL) {
        // 見分けられる数を超えた入力デバイス: 何もしない
    } else if (is_leftover) {
        // この軸に残っている分を取り出して、その動きに書き換える（もう回してある）。前の入力は、後ろの入力処理を
        // 通り終えているので、ここにあるのは、通した動きの残りだけ
        const bool is_cursor = event->code == LEFTOVER_CODE;
        struct axis_pair *p = is_cursor ? &s->cursor : &s->scroll;
        const bool out_x = p->x / ONE != 0;
        const int32_t whole = take_whole(out_x ? &p->x : &p->y);
        if (whole == 0) {
            drop = true;
        } else {
            event->type = INPUT_EV_REL;
            if (is_cursor) {
                event->code = out_x ? INPUT_REL_X : INPUT_REL_Y;
                event->value = whole;
            } else {
                // ドライバは、横ホイールを、指を左へ動かした量で送る
                event->code = out_x ? INPUT_REL_HWHEEL : INPUT_REL_WHEEL;
                event->value = out_x ? -whole : whole;
            }
            event->sync = true;
            s->leftover_event = true;
            more = out_x && p->y / ONE != 0;
        }
    } else if (is_touch) {
        s->touch_known = true;
        if (event->value) {
            begin_touch(s);
        }
    } else if (is_motion) {
        const uint32_t now = k_uptime_get_32();
        if (!s->started || (!s->touch_known && now - s->last_ms > IDLE_MS)) {
            begin_touch(s);
        }
        s->last_ms = now;
        if (s->angle != 0) {
            rotate(s, event);
            check_later = true;
        }
    }
    k_spin_unlock(&lock, key);

    if (more && input_report(event->dev, LEFTOVER_TYPE, leftover_code, 0, false, K_NO_WAIT) != 0) {
        // 待ち行列がいっぱい: 後で入れ直す（flush_work_handler）
        key = k_spin_lock(&lock);
        (leftover_code == LEFTOVER_CODE ? &s->cursor : &s->scroll)->check_flush = true;
        k_spin_unlock(&lock, key);
        check_later = true;
    }
    if (check_later) {
        // 動きが途切れたら、残っている分を流す（もう予約してあれば、そのまま。途切れる時刻は flush_work_handler が
        // 確かめ直す）
        k_work_schedule(&flush_work, K_MSEC(FLUSH_MS));
    }
    if (drop || (is_leftover && s == NULL)) {
        // 残りのない目印は捨てる（リスナーが何もしない入力のまま止める）
        return ZMK_INPUT_PROC_STOP;
    }
    return ZMK_INPUT_PROC_CONTINUE;
}

static struct zmk_input_processor_driver_api tp_angle_driver_api = {
    .handle_event = tp_angle_handle_event,
};

#define TP_ANGLE_IP_INST(n)                                                                        \
    DEVICE_DT_INST_DEFINE(n, NULL, NULL, NULL, NULL, POST_KERNEL,                                  \
                          CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, &tp_angle_driver_api);

DT_INST_FOREACH_STATUS_OKAY(TP_ANGLE_IP_INST)
