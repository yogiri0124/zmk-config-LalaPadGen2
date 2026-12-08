/*
 * トラックパッドのモードのキー（zmk,behavior-tp、引数 1 つ: モードの番号）。
 *
 * 押している間だけ、トラックパッドの働きを変える。何に変えるかは、モードの一覧（zmk,tp-modes の子ノード。
 * 番号は書いた順に 0 から）から引数で選ぶ: &tp TP_ARROW、&tp TP_SLOW。モードを足すときは、一覧に 1 つ足すだけで、
 * キーの定義は足さない（固定するときも、対象は 1 つ: &lock LT_TP TP_DIAL）。
 * モードに書けること（1 つのモードに組み合わせて書ける）:
 *   cursor-slow;        カーソルを遅くする（遅くするのは zmk,input-processor-cursor-slow）
 *   scroll-snap;        2 本指スクロールを縦か横のどちらかにそろえる（zmk,input-processor-scroll-snap-gate）
 *   bindings（8 つ）    動かした量ごとに、その向きのキーを送る（矢印、ダイヤルなど）
 *   strokes と bindings 1 本指で描いた向きの並びで、キーを送る（一筆書き）
 * キーを送るモード（bindings）は、送るものをレイヤーごと・左右のトラックパッドごとに書ける（孫ノードの表。tp_keys.h）。
 * 実際に動きをキーに変えるのは、トラックパッドのリスナーに入れた zmk,input-processor-tp-keys（tp_keys.c）。
 *
 * 低速とスナップは、押している数を数える（複数のキーで押していても、すべて離すまで続く）。
 */

#define DT_DRV_COMPAT zmk_behavior_tp

#include <zephyr/device.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <drivers/behavior.h>

#include <zmk/behavior.h>
#include <zmk/keymap.h>

#include "cursor_slow.h"
#include "scroll_snap_gate.h"
#include "tp_keys.h"

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

/* ---- モードの一覧（zmk,tp-modes の子ノードを、書いた順に。番号は 0 から） ---- */

#define TP_MODES_NODE DT_COMPAT_GET_ANY_STATUS_OKAY(zmk_tp_modes)

/* 一筆書きのモードか（strokes がある） */
#define TP_MODE_IS_STROKE(node) DT_NODE_HAS_PROP(node, strokes)
/* 動きをキーに変えるモードか（strokes か、モードの直下に bindings・left-bindings・right-bindings がある） */
#define TP_MODE_HAS_KEYS(node) UTIL_OR(TP_MODE_IS_STROKE(node), TP_KEYS_HAS_DEFAULT(node))
/* 表の 1 つの側の数（一筆書きは strokes と同じ数、ほかは、モードの直下の既定に書いた数＝8 つか 16） */
#define TP_MODE_NUM(node)                                                                          \
    COND_CODE_1(TP_MODE_IS_STROKE(node), (DT_PROP_LEN(node, strokes)),                             \
                (TP_KEYS_SIDE_LEN(node, left_bindings)))
#define TP_MODE_NAME(node, kind) _CONCAT(_CONCAT(tp_mode_, kind), DT_DEP_ORD(node))

/* strokes の 1 つの値が描ける並びか（4 bit ずつ下の桁から詰めて 1〜4 つ。各向きは 1〜8、隣り合う向きは違う） */
#define TP_STROKE_GROUP(v, i) (((v) >> (4 * (i))) & 0xF)
#define TP_STROKE_DIR_OK(v, i) (TP_STROKE_GROUP(v, i) >= 1 && TP_STROKE_GROUP(v, i) <= 8)
#define TP_STROKE_VALID(v)                                                                         \
    (((v) >> 16) == 0 && TP_STROKE_DIR_OK(v, 0) &&                                                 \
     (TP_STROKE_GROUP(v, 1) == 0                                                                   \
          ? ((v) >> 4) == 0                                                                        \
          : (TP_STROKE_DIR_OK(v, 1) && TP_STROKE_GROUP(v, 1) != TP_STROKE_GROUP(v, 0) &&           \
             (TP_STROKE_GROUP(v, 2) == 0                                                           \
                  ? ((v) >> 8) == 0                                                                \
                  : (TP_STROKE_DIR_OK(v, 2) && TP_STROKE_GROUP(v, 2) != TP_STROKE_GROUP(v, 1) &&   \
                     (TP_STROKE_GROUP(v, 3) == 0 || (TP_STROKE_DIR_OK(v, 3) &&                     \
                                                     TP_STROKE_GROUP(v, 3) != TP_STROKE_GROUP(v, 2))))))))
#define TP_STROKE_ELEM_OK(i, node) && TP_STROKE_VALID(DT_PROP_BY_IDX(node, strokes, i))
/* strokes の 1 つの値に出てくる斜めの向き（TP_KEYS_DIAGONALS のビット。向きの値 5〜8 が、TP_KEYS_UP_RIGHT〜） */
#define TP_STROKE_GROUP_DIAGONAL(v, i)                                                             \
    (TP_STROKE_GROUP(v, i) >= 5 ? BIT(TP_STROKE_GROUP(v, i) - 1) : 0)
#define TP_STROKE_ELEM_DIAGONALS(i, node)                                                          \
    | TP_STROKE_GROUP_DIAGONAL(DT_PROP_BY_IDX(node, strokes, i), 0)                                \
    | TP_STROKE_GROUP_DIAGONAL(DT_PROP_BY_IDX(node, strokes, i), 1)                                \
    | TP_STROKE_GROUP_DIAGONAL(DT_PROP_BY_IDX(node, strokes, i), 2)                                \
    | TP_STROKE_GROUP_DIAGONAL(DT_PROP_BY_IDX(node, strokes, i), 3)
#define TP_MODE_STROKE_DIAGONALS(node)                                                             \
    (0 LISTIFY(DT_PROP_LEN(node, strokes), TP_STROKE_ELEM_DIAGONALS, (), node))

/* 一筆書きのモードの strokes の確認と配列 */
#define TP_MODE_STROKES_DEFINE(node)                                                               \
    BUILD_ASSERT(DT_PROP_LEN(node, strokes) > 0 &&                                                 \
                     (1 LISTIFY(DT_PROP_LEN(node, strokes), TP_STROKE_ELEM_OK, (), node)),         \
                 "tp-modes: each stroke must be TP_STROKE1..4 of TP_UP/DOWN/LEFT/RIGHT and the "   \
                 "four diagonals, with no two same directions in a row");                                          \
    static const uint16_t TP_MODE_NAME(node, strokes)[] = DT_PROP(node, strokes);

/* 動きをキーに変えるモードの、表と設定 */
#define TP_MODE_KEYS_DEFINE(node)                                                                  \
    BUILD_ASSERT(DT_PROP(node, cursor_step) > 0 && DT_PROP(node, cursor_step) <= UINT16_MAX,       \
                 "tp-modes: cursor-step must be 1..65535");                                        \
    BUILD_ASSERT(DT_PROP(node, scroll_step) > 0 && DT_PROP(node, scroll_step) <= UINT16_MAX,       \
                 "tp-modes: scroll-step must be 1..65535");                                        \
    BUILD_ASSERT(DT_PROP(node, stroke_step) > 0 && DT_PROP(node, stroke_step) <= UINT16_MAX,       \
                 "tp-modes: stroke-step must be 1..65535");                                        \
    BUILD_ASSERT(DT_PROP(node, tap_ms) >= 0 && DT_PROP(node, tap_ms) <= UINT16_MAX,                \
                 "tp-modes: tap-ms must be 0..65535");                                             \
    IF_ENABLED(TP_MODE_IS_STROKE(node), (TP_MODE_STROKES_DEFINE(node)))                            \
    BUILD_ASSERT(TP_MODE_IS_STROKE(node) || TP_MODE_NUM(node) == 2 * TP_KEYS_DIRS4 ||              \
                     TP_MODE_NUM(node) == 2 * TP_KEYS_DIRS8,                                       \
                 "tp-modes: bindings must have 8 entries (4 directions) or 16 (8 directions)");    \
    TP_KEYS_TABLES_DEFINE(node, TP_MODE_NAME(node, tables), TP_MODE_NUM(node))                     \
    static const struct tp_keys_mode TP_MODE_NAME(node, keys) = {                                  \
        .kind = COND_CODE_1(TP_MODE_IS_STROKE(node), (TP_KEYS_KIND_STROKE), (TP_KEYS_KIND_MOTION)), \
        .tables = TP_MODE_NAME(node, tables),                                                      \
        .num_tables = ARRAY_SIZE(TP_MODE_NAME(node, tables)),                                      \
        .num_bindings = TP_MODE_NUM(node),                                                         \
        .dirs = COND_CODE_1(TP_MODE_IS_STROKE(node), (0), (TP_MODE_NUM(node) / 2)),                \
        .cursor_step = DT_PROP(node, cursor_step),                                                 \
        .scroll_step = DT_PROP(node, scroll_step),                                                 \
        .strokes = COND_CODE_1(TP_MODE_IS_STROKE(node), (TP_MODE_NAME(node, strokes)), (NULL)),    \
        .stroke_diagonals =                                                                        \
            COND_CODE_1(TP_MODE_IS_STROKE(node), (TP_MODE_STROKE_DIAGONALS(node)), (0)),           \
        .stroke_step = DT_PROP(node, stroke_step),                                                 \
        .tap_ms = DT_PROP(node, tap_ms),                                                           \
    };

#define TP_MODE_DEFINE(node)                                                                       \
    BUILD_ASSERT(DT_PROP(node, cursor_slow) || DT_PROP(node, scroll_snap) ||                       \
                     TP_MODE_HAS_KEYS(node),                                                       \
                 "tp-modes: a mode needs cursor-slow, scroll-snap, bindings or strokes");          \
    IF_ENABLED(TP_MODE_HAS_KEYS(node), (TP_MODE_KEYS_DEFINE(node)))

#define TP_MODE_ENTRY(node)                                                                        \
    {                                                                                              \
        .cursor_slow = DT_PROP(node, cursor_slow),                                                 \
        .scroll_snap = DT_PROP(node, scroll_snap),                                                 \
        .keys = COND_CODE_1(TP_MODE_HAS_KEYS(node), (&TP_MODE_NAME(node, keys)), (NULL)),          \
    }

/* 表を作るマクロ（tp_keys.h）が中で DT_FOREACH_CHILD・DT_FOREACH_CHILD_VARGS を使うので、外側は別の形の
 * マクロで回す（同じマクロは入れ子にできない。この中では、ZMK_KEYMAP_LAYERS_LEN のように
 * DT_FOREACH_CHILD_STATUS_OKAY で数えるマクロも使えない）。子ノードに status は書かないので、回る順番と数は同じ */
DT_FOREACH_CHILD_STATUS_OKAY(TP_MODES_NODE, TP_MODE_DEFINE)

static const struct tp_mode modes[] = {DT_FOREACH_CHILD_SEP(TP_MODES_NODE, TP_MODE_ENTRY, (, ))};

const struct tp_mode *tp_mode_get(uint32_t index) {
    return index < ARRAY_SIZE(modes) ? &modes[index] : NULL;
}

static const struct tp_mode *mode_of(const struct zmk_behavior_binding *binding) {
    const struct tp_mode *mode = tp_mode_get(binding->param1);
    if (mode == NULL) {
        LOG_WRN("Trackpad mode: no mode %d", binding->param1);
    }
    return mode;
}

static int on_tp_binding_pressed(struct zmk_behavior_binding *binding,
                                 struct zmk_behavior_binding_event event) {
    const struct tp_mode *mode = mode_of(binding);
    if (mode == NULL) {
        return ZMK_BEHAVIOR_OPAQUE;
    }
    if (mode->cursor_slow) {
        cursor_slow_hold(true);
    }
    if (mode->scroll_snap) {
        scroll_snap_gate_hold(true);
    }
    if (mode->keys != NULL) {
        tp_keys_mode_pressed(mode->keys, &event);
    }
    return ZMK_BEHAVIOR_OPAQUE;
}

static int on_tp_binding_released(struct zmk_behavior_binding *binding,
                                  struct zmk_behavior_binding_event event) {
    const struct tp_mode *mode = mode_of(binding);
    if (mode == NULL) {
        return ZMK_BEHAVIOR_OPAQUE;
    }
    if (mode->keys != NULL) {
        tp_keys_mode_released(mode->keys, &event);
    }
    if (mode->scroll_snap) {
        scroll_snap_gate_hold(false);
    }
    if (mode->cursor_slow) {
        cursor_slow_hold(false);
    }
    return ZMK_BEHAVIOR_OPAQUE;
}

static const struct behavior_driver_api behavior_tp_driver_api = {
    .binding_pressed = on_tp_binding_pressed,
    .binding_released = on_tp_binding_released,
};

#define TP_INST(n)                                                                                 \
    BEHAVIOR_DT_INST_DEFINE(n, NULL, NULL, NULL, NULL, POST_KERNEL,                                \
                            CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, &behavior_tp_driver_api);

DT_INST_FOREACH_STATUS_OKAY(TP_INST)
