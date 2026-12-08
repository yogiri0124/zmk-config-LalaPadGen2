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
 * そこで、回した後の量を X・Y それぞれにためておき（1/16384 の目盛り）、届いた入力 1 つにつき、どちらか 1 つの軸の
 * たまった分（整数の部分）を載せて流す:
 * - 組の途中の入力（同期なし。ドライバは X・Y の順に 1 組で送る）は、自分の軸の分を載せる。
 * - 組の最後の入力（同期つき）は、その組でまだ載せていない軸の分を載せる。1 つだけの組（慣性・スクロールは、
 *   動いた軸だけが届く）なら、たまった量が大きいほうの軸を載せる（入力の種類を、その軸のものに変える）。
 * 載せきれなかった分は、ためたまま次の入力で流すので、動かした量の合計は変わらない（遅れるのは、入力 1〜数個分。
 * X・Y の組では、X に載せるときに、同じ組の Y の分がまだわからないので、Y から X へ回る分が 1 組だけ遅れる）。
 * 指を離したとき（INPUT_BTN_TOUCH の「離れた」）に、まだ流していない分（整数の部分）が残っていたら、「離れた」の
 * 入力を、その分の動き（同期つきの 1 つだけの組）に書き換えて流し、「離れた」は後回しにする: 同じ入力デバイスの
 * 待ち行列に、目印の入力（INPUT_EV_MSC の RELEASE_MARKER_CODE。値は触れ方の番号）を入れ（input_report）、目印が
 * ここへ届いたら、「離れた」に戻して後ろへ渡す（残りがまだあれば、軸 1 つずつ繰り返す）。最後の動きを
 * 取りこぼさずに、「離れた」より前に後ろへ渡すため（一筆書きは「離れた」で確かめる）。
 * - 目印にするのは、入力デバイスから直接「離れた」を受け取る処理（オートマウスレイヤー）に、「離れた」を 2 回
 *   見せないため（そちらは、もとの「離れた」をもう受け取っている。リスナーとほかの処理は、この目印では何もしない。
 *   split_link.c の合図は INPUT_MSC_SCAN で、別の code）。
 * - 目印が届く前に次の触れ方が始まっていたら（待ち行列に、もう次の「触れた」が入っていたとき）、目印は捨てる
 *   （後ろの処理には、「離れた」が届かないまま、次の「触れた」が届く）。
 * - 目印より先に、離した後の慣性の動きが待ち行列に入っていたら、その分は、「離れた」より前に後ろへ届く
 *   （後ろの処理は、触れている間の動きとして扱う。右のトラックパッドの入力は、通信でまとめて届くので、起こりうる）。
 * - 待ち行列がいっぱいで目印を入れられないときは、残りを捨てて「離れた」をそのまま通す。
 * - 入力を、待ち行列を通してスレッドで配る方式（CONFIG_INPUT_MODE_THREAD。Zephyr の既定）だけで使える
 *   （その場で配る方式だと、目印から戻した「離れた」が、書き換えた動きより先に後ろへ届く）。
 * 1 未満の端数は、角度を決め直すときに捨てる。0 度のときは、何もせずに通す。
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

#include "tp_keys.h"
#include "tp_side.h"

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

/* 後回しにした「離れた」の目印（リスナーが何もしない INPUT_EV_MSC。code は、ほかで使っていない番号） */
#define RELEASE_MARKER_TYPE INPUT_EV_MSC
#define RELEASE_MARKER_CODE 0x02

/* 指を離したときの残りの流し方（「離れた」を待ち行列で後回しにする）は、入力をスレッドで配る方式でだけ正しく働く */
BUILD_ASSERT(IS_ENABLED(CONFIG_INPUT_MODE_THREAD),
             "tp-angle needs CONFIG_INPUT_MODE_THREAD (the release event is re-queued)");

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
    /* 回した後の量で、まだ流していない分（ONE 倍。指を動かした向きで、右・下が正） */
    int64_t x, y;
    /* 今の組で、もう載せた軸 */
    bool x_sent, y_sent;
};

struct slot {
    /* この入力デバイスの分（NULL なら空き） */
    const struct device *dev;
    uint8_t side;
    /* INPUT_BTN_TOUCH が届いたことがあるか */
    bool touch_known;
    /* 触れ方の番号（「触れた」のたびに増える。後回しにした「離れた」の目印が、今の触れ方のものかを見分ける） */
    uint32_t touch_seq;
    /* 角度を決めたことがあるか、最後に動きを受け取った時刻 */
    bool started;
    uint32_t last_ms;
    /* 今の触れ方の角度（度）と、その sin・cos（ONE 倍） */
    uint16_t angle;
    int32_t sin, cos;
    struct axis_pair cursor;
    struct axis_pair scroll;
};

static struct k_spinlock lock;
static struct slot slots[MAX_SLOTS];

static struct slot *find_slot(const struct device *dev) {
    for (size_t i = 0; i < MAX_SLOTS; i++) {
        if (slots[i].dev == dev) {
            return &slots[i];
        }
    }
    for (size_t i = 0; i < MAX_SLOTS; i++) {
        if (slots[i].dev == NULL) {
            slots[i].dev = dev;
            slots[i].side = tp_side_of(dev);
            return &slots[i];
        }
    }
    return NULL;
}

/* 角度を決め直す（新しい触れ方の始まり）。ためていた分は捨てる */
static void begin_touch(struct slot *s) {
    s->started = true;
    s->angle = current_angle(s->side);
    s->sin = sin_of(s->angle);
    s->cos = cos_of(s->angle);
    s->cursor = (struct axis_pair){0};
    s->scroll = (struct axis_pair){0};
}

/* 指を離したときに、まだ流していない分（整数の部分）のある軸を 1 つ取り出す。あれば true（code・value は、
 * その分の動きの入力） */
static bool take_leftover(struct slot *s, uint16_t *code, int32_t *value) {
    const struct {
        int64_t *acc;
        uint16_t code;
        bool negate;
    } axes[] = {
        {&s->cursor.x, INPUT_REL_X, false},
        {&s->cursor.y, INPUT_REL_Y, false},
        // ドライバは、横ホイールを、指を左へ動かした量で送る
        {&s->scroll.x, INPUT_REL_HWHEEL, true},
        {&s->scroll.y, INPUT_REL_WHEEL, false},
    };
    for (size_t i = 0; i < ARRAY_SIZE(axes); i++) {
        const int32_t out = (int32_t)(*axes[i].acc / ONE);
        if (out != 0) {
            *axes[i].acc -= (int64_t)out * ONE;
            *code = axes[i].code;
            *value = axes[i].negate ? -out : out;
            return true;
        }
    }
    return false;
}

/* 動きの入力 1 つを回す（event の値と種類を書き換える） */
static void rotate(struct slot *s, struct input_event *event) {
    const bool is_cursor = event->code == INPUT_REL_X || event->code == INPUT_REL_Y;
    const bool is_x = event->code == INPUT_REL_X || event->code == INPUT_REL_HWHEEL;
    struct axis_pair *p = is_cursor ? &s->cursor : &s->scroll;
    // 指を動かした向きにそろえる（ドライバは、横ホイールを、指を左へ動かした量で送る）
    const int32_t v = event->code == INPUT_REL_HWHEEL ? -event->value : event->value;
    // 時計回りに回す（下が正なので、x' = x cos - y sin、y' = x sin + y cos）
    if (is_x) {
        p->x += (int64_t)v * s->cos;
        p->y += (int64_t)v * s->sin;
    } else {
        p->x -= (int64_t)v * s->sin;
        p->y += (int64_t)v * s->cos;
    }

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

    int64_t *acc = out_x ? &p->x : &p->y;
    // 整数の部分だけ流す（0 に向かって切り捨て。残りは次に回す）
    const int32_t out = (int32_t)(*acc / ONE);
    *acc -= (int64_t)out * ONE;
    if (is_cursor) {
        event->code = out_x ? INPUT_REL_X : INPUT_REL_Y;
        event->value = out;
    } else {
        event->code = out_x ? INPUT_REL_HWHEEL : INPUT_REL_WHEEL;
        event->value = out_x ? -out : out;
    }
}

static int tp_angle_handle_event(const struct device *dev, struct input_event *event,
                                 uint32_t param1, uint32_t param2,
                                 struct zmk_input_processor_state *state) {
    ARG_UNUSED(dev);
    ARG_UNUSED(param1);
    ARG_UNUSED(param2);
    ARG_UNUSED(state);
    const bool is_touch = event->type == INPUT_EV_KEY && event->code == INPUT_BTN_TOUCH;
    const bool is_release = event->type == RELEASE_MARKER_TYPE && event->code == RELEASE_MARKER_CODE;
    const bool is_motion =
        event->type == INPUT_EV_REL &&
        (event->code == INPUT_REL_X || event->code == INPUT_REL_Y ||
         event->code == INPUT_REL_WHEEL || event->code == INPUT_REL_HWHEEL);
    if (ENTRY_COUNT == 0 || (!is_touch && !is_release && !is_motion)) {
        return ZMK_INPUT_PROC_CONTINUE;
    }

    // 「離れた」（届いたもの、または後回しにした目印）で、まだ流していない分があるか
    bool leftover = false;
    uint16_t leftover_code = 0;
    int32_t leftover_value = 0;
    // 後回しにした目印が、もう古い（その後に、次の触れ方が始まった）
    bool stale = false;
    uint32_t touch_seq = 0;
    k_spinlock_key_t key = k_spin_lock(&lock);
    struct slot *s = find_slot(event->dev);
    if (s == NULL) {
        // 見分けられる数を超えた入力デバイス: 何もしない（目印は出していないので、届かない）
    } else if (is_touch && event->value) {
        s->touch_known = true;
        s->touch_seq++;
        begin_touch(s);
    } else if (is_touch || is_release) {
        s->touch_known = true;
        touch_seq = s->touch_seq;
        if (is_release && (uint32_t)event->value != s->touch_seq) {
            stale = true;
        } else if (s->started && s->angle != 0) {
            // 組の途中で離れた（続きが届かなかった）ときも、次は新しい組
            s->cursor.x_sent = s->cursor.y_sent = false;
            s->scroll.x_sent = s->scroll.y_sent = false;
            leftover = take_leftover(s, &leftover_code, &leftover_value);
        }
    } else {
        const uint32_t now = k_uptime_get_32();
        if (!s->started || (!s->touch_known && now - s->last_ms > IDLE_MS)) {
            begin_touch(s);
        }
        s->last_ms = now;
        if (s->angle != 0) {
            rotate(s, event);
        }
    }
    k_spin_unlock(&lock, key);

    if (stale) {
        // 古い目印は捨てる（リスナーが何もしない入力のまま止める）
        event->value = 0;
        event->sync = false;
        return ZMK_INPUT_PROC_STOP;
    }
    // まだ流していない分があれば、「離れた」の目印を待ち行列に入れて後回しにし、この入力を、その分の動きに書き換える。
    // 目印は、後でここへ届く（残りがあれば繰り返し、なければ「離れた」に戻して通す）
    if (leftover && input_report(event->dev, RELEASE_MARKER_TYPE, RELEASE_MARKER_CODE,
                                 (int32_t)touch_seq, false, K_NO_WAIT) == 0) {
        event->type = INPUT_EV_REL;
        event->code = leftover_code;
        event->value = leftover_value;
        event->sync = true;
    } else if (is_release) {
        // 残りがない（または、待ち行列がいっぱいで後回しにできない。残りは捨てる）: 「離れた」に戻して通す
        event->type = INPUT_EV_KEY;
        event->code = INPUT_BTN_TOUCH;
        event->value = 0;
        event->sync = true;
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
