/*
 * トラックパッドの区画の一覧（zmk,tp-zones の子ノード）。指が触れ始めた位置で、その触れ方の間のモードと、
 * タップ・ジェスチャーの代わりに出すキーを選ぶ:
 *   tp_zones {
 *       compatible = "zmk,tp-zones";
 *       // 右のトラックパッドの右端 15%: 触れている間はダイヤルのモード
 *       dial { pad = "right"; x = <85 100>; mode = <TP_DIAL>; };
 *       // 左のトラックパッドの上 20%: タップで Esc、2 本指タップで Enter（ほかは、ふつうのまま）
 *       top  { pad = "left"; y = <0 20>;
 *              bindings = <&kp ESC &kp ENTER &trans &trans &trans &trans &trans &trans>; };
 *   };
 * 一覧を作るだけで、実際に働きを変えるのは、トラックパッドのリスナーに入れた zmk,input-processor-tp-keys（tp_keys.c）。
 * 位置は、ドライバが触れ始めに 1 回だけ送る（CONFIG_INPUT_IQS9151_REPORT_TOUCH_POSITION。千分率）。
 */

#include <zephyr/device.h>
#include <zephyr/init.h>
#include <zephyr/kernel.h>

#include <zmk/behavior.h>
#include <zmk/keymap.h>

#include "tp_keys.h"

#define TP_ZONES_NODE DT_COMPAT_GET_ANY_STATUS_OKAY(zmk_tp_zones)

BUILD_ASSERT(DT_NUM_INST_STATUS_OKAY(zmk_tp_zones) == 1,
             "tp-zones: put exactly one zmk,tp-zones node in the keymap");

#define TP_ZONE_NAME(node, kind) _CONCAT(_CONCAT(tp_zone_, kind), DT_DEP_ORD(node))

/* pad の並び（yaml の enum の順）: both・left・right */
#define TP_ZONE_SIDES(node)                                                                        \
    (DT_ENUM_IDX(node, pad) == 0   ? (BIT(TP_KEYS_SIDE_LEFT) | BIT(TP_KEYS_SIDE_RIGHT))             \
     : DT_ENUM_IDX(node, pad) == 1 ? BIT(TP_KEYS_SIDE_LEFT)                                        \
                                   : BIT(TP_KEYS_SIDE_RIGHT))

#define TP_ZONE_RANGE_OK(node, prop)                                                               \
    (DT_PROP_LEN(node, prop) == 2 && DT_PROP_BY_IDX(node, prop, 0) >= 0 &&                         \
     DT_PROP_BY_IDX(node, prop, 0) <= DT_PROP_BY_IDX(node, prop, 1) &&                             \
     DT_PROP_BY_IDX(node, prop, 1) <= 100)

#define TP_ZONE_DEFINE(node)                                                                       \
    BUILD_ASSERT(TP_ZONE_RANGE_OK(node, x) && TP_ZONE_RANGE_OK(node, y),                           \
                 "tp-zones: x and y must be <min max> in percent (0-100, min <= max)");            \
    BUILD_ASSERT(DT_NODE_HAS_PROP(node, mode) || DT_NODE_HAS_PROP(node, bindings),                 \
                 "tp-zones: a zone needs mode or bindings");                                       \
    BUILD_ASSERT(DT_PROP_LEN_OR(node, bindings, TP_KEYS_GESTURES) == TP_KEYS_GESTURES,             \
                 "tp-zones: bindings must have 8 entries");                                        \
    IF_ENABLED(DT_NODE_HAS_PROP(node, layers),                                                     \
               (DT_FOREACH_PROP_ELEM(node, layers, TP_KEYS_CHECK_LAYER)                            \
                    static const uint8_t TP_ZONE_NAME(node, layers)[] = DT_PROP(node, layers);))   \
    IF_ENABLED(DT_NODE_HAS_PROP(node, bindings),                                                   \
               (static const struct zmk_behavior_binding TP_ZONE_NAME(node, gestures)[] = {        \
                    LISTIFY(TP_KEYS_GESTURES, TP_KEYS_BINDING, (, ), node, bindings)};))

/* mode は、初期化のあとで番号から引く（モードの一覧は behavior_tp.c にある）ので、番号（なければ -1）で持つ */
struct tp_zone_entry {
    struct tp_keys_zone zone;
    int32_t mode_index;
};

/* 最後のコンマまで含める（表の終わりに、使わない 1 行を足して、区画が 0 個でも配列を作れるようにする） */
#define TP_ZONE_ENTRY(node)                                                                        \
    {                                                                                              \
        .zone =                                                                                    \
            {                                                                                      \
                .x_min = DT_PROP_BY_IDX(node, x, 0) * 10,                                          \
                .x_max = DT_PROP_BY_IDX(node, x, 1) * 10,                                          \
                .y_min = DT_PROP_BY_IDX(node, y, 0) * 10,                                          \
                .y_max = DT_PROP_BY_IDX(node, y, 1) * 10,                                          \
                .sides = TP_ZONE_SIDES(node),                                                      \
                .layers = COND_CODE_1(DT_NODE_HAS_PROP(node, layers),                              \
                                      (TP_ZONE_NAME(node, layers)), (NULL)),                       \
                .num_layers = DT_PROP_LEN_OR(node, layers, 0),                                     \
                .gestures = COND_CODE_1(DT_NODE_HAS_PROP(node, bindings),                          \
                                        (TP_ZONE_NAME(node, gestures)), (NULL)),                   \
            },                                                                                     \
        .mode_index = DT_PROP_OR(node, mode, -1),                                                  \
    },

DT_FOREACH_CHILD(TP_ZONES_NODE, TP_ZONE_DEFINE)

static struct tp_zone_entry zones[] = {DT_FOREACH_CHILD(TP_ZONES_NODE, TP_ZONE_ENTRY){{0}}};

#define TP_ZONE_COUNT (ARRAY_SIZE(zones) - 1)

/* モードを番号から引いておく（入力が届く前に。モードのない番号の区画は、モードなしになる） */
static int tp_zones_init(void) {
    for (size_t i = 0; i < TP_ZONE_COUNT; i++) {
        if (zones[i].mode_index >= 0) {
            zones[i].zone.mode = tp_mode_get(zones[i].mode_index);
            __ASSERT(zones[i].zone.mode != NULL, "tp-zones: no trackpad mode %d",
                     zones[i].mode_index);
        }
    }
    return 0;
}

SYS_INIT(tp_zones_init, POST_KERNEL, CONFIG_KERNEL_INIT_PRIORITY_DEFAULT);

static bool zone_layer_ok(const struct tp_keys_zone *zone) {
    if (zone->num_layers == 0) {
        return true;
    }
    for (size_t i = 0; i < zone->num_layers; i++) {
        if (zmk_keymap_layer_active(zone->layers[i])) {
            return true;
        }
    }
    return false;
}

const struct tp_keys_zone *tp_zone_find(uint8_t side, uint16_t x, uint16_t y) {
    for (size_t i = 0; i < TP_ZONE_COUNT; i++) {
        const struct tp_keys_zone *zone = &zones[i].zone;
        if ((zone->sides & BIT(side)) != 0 && x >= zone->x_min && x <= zone->x_max &&
            y >= zone->y_min && y <= zone->y_max && zone_layer_ok(zone)) {
            return zone;
        }
    }
    return NULL;
}
