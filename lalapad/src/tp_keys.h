/*
 * トラックパッドをキー操作に変えるモード（behavior_tp.c が zmk,tp-modes の子ノードから作り、
 * tp_keys.c の入力処理が使う）。
 *
 * 出すものは、モードの直下（既定。どのレイヤーでも使う）と、その子ノード（表。layers に書いたレイヤーで使う）に、
 * 左右のトラックパッドごとに書ける。モードのキーを押したときに有効なレイヤーを上から見て、表のあるレイヤーの表を使う
 * （表のないレイヤーは素通り。表の中の &trans は、その下のレイヤーの表、最後に既定を見る）。
 */

#pragma once

#include <stddef.h>
#include <stdint.h>

#include <zephyr/devicetree.h>
#include <zephyr/sys/util.h>

#include <zmk/behavior.h>
#include <zmk/keymap.h>

/* bindings の並び（動かした量で送るモード）: 1 本指を動かしたときの分、続けて 2 本指を動かしたときの分（どちらも
 * 指を動かした向き。2 本指はスクロールの向きではない）。それぞれ、4 方向なら 上・下・左・右 の 4 つ、8 方向なら、
 * 続けて 右上・右下・左上・左下 の 8 つ。全部で 8 つ（4 方向）か 16（8 方向）。モードの中の表は、どれも同じ数 */
#define TP_KEYS_DIRS4 4
#define TP_KEYS_DIRS8 8
#define TP_KEYS_UP 0
#define TP_KEYS_DOWN 1
#define TP_KEYS_LEFT 2
#define TP_KEYS_RIGHT 3
#define TP_KEYS_UP_RIGHT 4
#define TP_KEYS_DOWN_RIGHT 5
#define TP_KEYS_UP_LEFT 6
#define TP_KEYS_DOWN_LEFT 7
/* 斜めの 4 つの向きのビット（見分ける斜めの向きを持つのに使う） */
#define TP_KEYS_DIAGONALS                                                                          \
    (BIT(TP_KEYS_UP_RIGHT) | BIT(TP_KEYS_DOWN_RIGHT) | BIT(TP_KEYS_UP_LEFT) | BIT(TP_KEYS_DOWN_LEFT))

/* 左右のトラックパッド（左は親機につないだもの、右は分割の通信で届くもの） */
#define TP_KEYS_SIDE_LEFT 0
#define TP_KEYS_SIDE_RIGHT 1
#define TP_KEYS_SIDES 2

enum tp_keys_kind {
    /* 動かした量に応じて、その向きの binding を送る（bindings が 8 つか 16 のモード） */
    TP_KEYS_KIND_MOTION,
    /* 描いた向きの並びで binding を送る（strokes のあるモード） */
    TP_KEYS_KIND_STROKE,
};

/* 表（モードの直下の既定、または子ノード 1 つ） */
struct tp_keys_table {
    /* 使うレイヤーの ID（num_layers が 0 なら既定。モードの直下） */
    const uint8_t *layers;
    size_t num_layers;
    /* 左右のトラックパッドで出すもの（それぞれ struct tp_keys_mode の num_bindings 個） */
    const struct zmk_behavior_binding *sides[TP_KEYS_SIDES];
};

struct tp_keys_mode {
    enum tp_keys_kind kind;
    const struct tp_keys_table *tables;
    size_t num_tables;
    /* 表の 1 つの側の数。MOTION: dirs の 2 倍（1 本指の分、2 本指の分）。STROKE: strokes と同じ数 */
    size_t num_bindings;
    /* MOTION: 1 本指・2 本指それぞれの向きの数（TP_KEYS_DIRS4 か TP_KEYS_DIRS8） */
    uint8_t dirs;
    /* MOTION: 1 回送るのに必要な動きの量（トラックパッドの生の値）。1 本指・2 本指 */
    uint16_t cursor_step;
    uint16_t scroll_step;
    /* STROKE: 向きの並び（dt-bindings/lalapad/tp_keys.h の TP_STROKEn）、並びのどれかに出てくる斜めの向き
     * （TP_KEYS_DIAGONALS のビット。見分ける斜め）、1 つの向きとみなす動きの量 */
    const uint16_t *strokes;
    uint8_t stroke_diagonals;
    uint16_t stroke_step;
    /* 押してから離すまで、離してから次を押すまでの時間 (ms) */
    uint16_t tap_ms;
};

/* モード（zmk,tp-modes の子ノード 1 つ。behavior_tp.c が作る） */
struct tp_mode {
    bool cursor_slow;
    bool scroll_snap;
    /* トラックパッドの動きをキーに変える（変えないモードは NULL） */
    const struct tp_keys_mode *keys;
};

/* 番号 index のモード（なければ NULL。behavior_tp.c） */
const struct tp_mode *tp_mode_get(uint32_t index);

/* タップ・ジェスチャー（ドライバの INPUT_BTN_0〜7）の数。区画の bindings の並びも、この順:
 * タップ、2 本指タップ、3 本指タップ、3 本指を右へ・左へ・上へ・下へ、ピンチ */
#define TP_KEYS_GESTURES 8

/* 区画（zmk,tp-zones の子ノード 1 つ。tp_zones.c が作る）。触れ始めた位置がこの中なら、その触れ方の間だけ mode の
 * モードにし、その触れ方のタップ・ジェスチャーを gestures のキーに変える */
struct tp_keys_zone {
    /* 範囲（千分率。両端を含む） */
    uint16_t x_min, x_max, y_min, y_max;
    /* 使うトラックパッド（BIT(TP_KEYS_SIDE_LEFT)・BIT(TP_KEYS_SIDE_RIGHT)） */
    uint8_t sides;
    /* 使うレイヤーの ID（num_layers が 0 なら、いつでも） */
    const uint8_t *layers;
    size_t num_layers;
    /* モード（なければ NULL） */
    const struct tp_mode *mode;
    /* タップ・ジェスチャーの代わりに出すもの（TP_KEYS_GESTURES 個。&trans はそのまま。なければ NULL） */
    const struct zmk_behavior_binding *gestures;
};

#if IS_ENABLED(CONFIG_ZMK_TP_ZONES)
/* side のトラックパッドの (x, y)（千分率）で触れ始めたときの区画（なければ NULL。入力スレッドから呼ぶ） */
const struct tp_keys_zone *tp_zone_find(uint8_t side, uint16_t x, uint16_t y);
#else
static inline const struct tp_keys_zone *tp_zone_find(uint8_t side, uint16_t x, uint16_t y) {
    return NULL;
}
#endif

#if IS_ENABLED(CONFIG_ZMK_TP_TYPING)
/* side のトラックパッドに今触れ始めたとき、打鍵してからどれだけの間の触れ方を無視するか（ミリ秒。0 なら無視しない。
 * zmk,tp-typing の表から、トラックパッドと今のレイヤーで引く。入力スレッドから呼ぶ） */
uint32_t tp_typing_ignore_ms(uint8_t side);
#else
static inline uint32_t tp_typing_ignore_ms(uint8_t side) { return 0; }
#endif

#if IS_ENABLED(CONFIG_ZMK_TP_KEYS)
/* モードのキーを押した／離した（システムワークキューから呼ぶ）。最後に押したキーのモードが有効になる。
 * 離すときは、押したときと同じ mode とキー位置で呼ぶ */
void tp_keys_mode_pressed(const struct tp_keys_mode *mode,
                          const struct zmk_behavior_binding_event *event);
void tp_keys_mode_released(const struct tp_keys_mode *mode,
                           const struct zmk_behavior_binding_event *event);
#else
/* 入力処理（zmk,input-processor-tp-keys）がないビルド: 動きを変えるところがないので、何もしない */
static inline void tp_keys_mode_pressed(const struct tp_keys_mode *mode,
                                        const struct zmk_behavior_binding_event *event) {}
static inline void tp_keys_mode_released(const struct tp_keys_mode *mode,
                                         const struct zmk_behavior_binding_event *event) {}
#endif

/* ---- 表を devicetree から作るマクロ（behavior_tp.c で使う） ---- */

/* node の prop（phandle-array）の idx 番目を binding にする（ZMK の ZMK_KEYMAP_EXTRACT_BINDING の、プロパティ名を
 * 選べるもの） */
#define TP_KEYS_BINDING(idx, node, prop)                                                           \
    {                                                                                              \
        .behavior_dev = DEVICE_DT_NAME(DT_PHANDLE_BY_IDX(node, prop, idx)),                        \
        .param1 = COND_CODE_0(DT_PHA_HAS_CELL_AT_IDX(node, prop, idx, param1), (0),                \
                              (DT_PHA_BY_IDX(node, prop, idx, param1))),                           \
        .param2 = COND_CODE_0(DT_PHA_HAS_CELL_AT_IDX(node, prop, idx, param2), (0),                \
                              (DT_PHA_BY_IDX(node, prop, idx, param2))),                           \
    }

#define TP_KEYS_ARRAY_NAME(node, kind) _CONCAT(_CONCAT(tp_keys_, kind), DT_DEP_ORD(node))

/* 表の子ノードの prop があれば、その binding の配列を作る */
#define TP_KEYS_TABLE_ARRAY(node, prop, kind)                                                      \
    IF_ENABLED(DT_NODE_HAS_PROP(node, prop),                                                       \
               (static const struct zmk_behavior_binding TP_KEYS_ARRAY_NAME(node, kind)[] = {      \
                    LISTIFY(DT_PROP_LEN(node, prop), TP_KEYS_BINDING, (, ), node, prop)};))

/* 左（右）に使う配列: left-bindings（right-bindings）があればそれ、なければ bindings */
#define TP_KEYS_SIDE_ARRAY(node, side_prop, side_kind)                                             \
    COND_CODE_1(DT_NODE_HAS_PROP(node, side_prop), (TP_KEYS_ARRAY_NAME(node, side_kind)),          \
                (TP_KEYS_ARRAY_NAME(node, both)))

#define TP_KEYS_SIDE_LEN(node, side_prop)                                                          \
    COND_CODE_1(DT_NODE_HAS_PROP(node, side_prop), (DT_PROP_LEN(node, side_prop)),                 \
                (DT_PROP_LEN_OR(node, bindings, 0)))

/* レイヤーの数。ZMK_KEYMAP_LAYERS_LEN は子ノードを回すマクロで数えるので、表を作るマクロ（子ノードを回す
 * マクロの中で使う）の中に直接書くと、同じマクロの入れ子になって展開されない。先に定数にしておく */
enum { TP_KEYS_LAYERS_LEN = ZMK_KEYMAP_LAYERS_LEN };

#define TP_KEYS_CHECK_LAYER(node, prop, idx)                                                       \
    BUILD_ASSERT(DT_PROP_BY_IDX(node, prop, idx) < TP_KEYS_LAYERS_LEN,                             \
                 "tp-modes: a table's layers is out of range");

/* 表の子ノード 1 つ分の配列と確認（num は 1 つの側の数） */
#define TP_KEYS_TABLE_DEFINE(node, num)                                                            \
    BUILD_ASSERT((DT_NODE_HAS_PROP(node, left_bindings) || DT_NODE_HAS_PROP(node, bindings)) &&    \
                     (DT_NODE_HAS_PROP(node, right_bindings) || DT_NODE_HAS_PROP(node, bindings)), \
                 "tp-modes: a table needs bindings (or both left-bindings and "           \
                 "right-bindings)");                                                               \
    BUILD_ASSERT(TP_KEYS_SIDE_LEN(node, left_bindings) == (num) &&                                 \
                     TP_KEYS_SIDE_LEN(node, right_bindings) == (num),                              \
                 "tp-modes: a table has the wrong number of bindings");                   \
    IF_ENABLED(DT_NODE_HAS_PROP(node, layers),                                                     \
               (DT_FOREACH_PROP_ELEM(node, layers, TP_KEYS_CHECK_LAYER)                            \
                    static const uint8_t TP_KEYS_ARRAY_NAME(node, layers)[] =                      \
                        DT_PROP(node, layers);))                                                   \
    TP_KEYS_TABLE_ARRAY(node, bindings, both)                                                      \
    TP_KEYS_TABLE_ARRAY(node, left_bindings, left)                                                 \
    TP_KEYS_TABLE_ARRAY(node, right_bindings, right)

/* モードの直下に bindings・left-bindings・right-bindings のどれかがあるか（あれば既定の表にする） */
#define TP_KEYS_HAS_DEFAULT(node)                                                                      UTIL_OR(UTIL_OR(DT_NODE_HAS_PROP(node, bindings), DT_NODE_HAS_PROP(node, left_bindings)),                  DT_NODE_HAS_PROP(node, right_bindings))

/* モード（zmk,tp-modes の子ノード node）の表をすべて作る（直下の既定と子ノード）。num は 1 つの側の数。
 * 表の配列 name を作る。既定があれば先頭に置く */
#define TP_KEYS_TABLES_DEFINE(node, name, num)                                                     \
    IF_ENABLED(TP_KEYS_HAS_DEFAULT(node), (TP_KEYS_TABLE_DEFINE(node, num)))                       \
    DT_FOREACH_CHILD_VARGS(node, TP_KEYS_TABLE_DEFINE, num)                                        \
    static const struct tp_keys_table name[] = {                                                   \
        IF_ENABLED(TP_KEYS_HAS_DEFAULT(node), (TP_KEYS_TABLE_ENTRY(node)))                         \
            DT_FOREACH_CHILD(node, TP_KEYS_TABLE_ENTRY)};                                          \
    BUILD_ASSERT(ARRAY_SIZE(name) > 0, "tp-modes: needs bindings");

/* struct tp_keys_table の初期化子（後ろに , を付ける） */
#define TP_KEYS_TABLE_ENTRY(node)                                                                  \
    {                                                                                              \
        .layers = COND_CODE_1(DT_NODE_HAS_PROP(node, layers), (TP_KEYS_ARRAY_NAME(node, layers)),  \
                              (NULL)),                                                             \
        .num_layers = DT_PROP_LEN_OR(node, layers, 0),                                             \
        .sides =                                                                                   \
            {                                                                                      \
                [TP_KEYS_SIDE_LEFT] = TP_KEYS_SIDE_ARRAY(node, left_bindings, left),               \
                [TP_KEYS_SIDE_RIGHT] = TP_KEYS_SIDE_ARRAY(node, right_bindings, right),            \
            },                                                                                     \
    },
