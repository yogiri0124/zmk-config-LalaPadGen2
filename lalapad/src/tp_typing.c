/*
 * 打鍵中の誤タッチを無視する時間の表（zmk,tp-typing の子ノード）。トラックパッドとレイヤーで、時間を選ぶ:
 *   tp_typing {
 *       compatible = "zmk,tp-typing";
 *       kana  { layers = <KANA_LAYER>; ignore-ms = <200>; };   // かなのレイヤーが有効な間は長めに
 *       right { pad = "right"; ignore-ms = <300>; };           // 右のトラックパッドは長めに
 *       base  { ignore-ms = <150>; };                          // そのほか
 *   };
 * 当てはまるものがいくつもあるときは、先に書いたものを使う。どれも当てはまらなければ、無視しない。
 * 表を作るだけで、実際に触れ方を捨てるのは、トラックパッドのリスナーに入れた zmk,input-processor-tp-keys
 * （tp_keys.c。触れ方の始まりで、ここから時間を引く）。打鍵の記録は typing_activity.c。
 */

#include <zephyr/device.h>
#include <zephyr/kernel.h>

#include <zmk/keymap.h>

#include "tp_keys.h"

#define TP_TYPING_NODE DT_COMPAT_GET_ANY_STATUS_OKAY(zmk_tp_typing)

BUILD_ASSERT(DT_NUM_INST_STATUS_OKAY(zmk_tp_typing) == 1,
             "tp-typing: put exactly one zmk,tp-typing node in the keymap");

#define TP_TYPING_LAYERS_NAME(node) _CONCAT(tp_typing_layers_, DT_DEP_ORD(node))

/* pad の並び（yaml の enum の順）: both・left・right */
#define TP_TYPING_SIDES(node)                                                                      \
    (DT_ENUM_IDX(node, pad) == 0   ? (BIT(TP_KEYS_SIDE_LEFT) | BIT(TP_KEYS_SIDE_RIGHT))             \
     : DT_ENUM_IDX(node, pad) == 1 ? BIT(TP_KEYS_SIDE_LEFT)                                        \
                                   : BIT(TP_KEYS_SIDE_RIGHT))

#define TP_TYPING_CHECK_LAYER(node, prop, idx)                                                     \
    BUILD_ASSERT(DT_PROP_BY_IDX(node, prop, idx) < TP_KEYS_LAYERS_LEN,                             \
                 "tp-typing: layers has a layer that does not exist");

#define TP_TYPING_DEFINE(node)                                                                     \
    BUILD_ASSERT(DT_PROP(node, ignore_ms) >= 0 && DT_PROP(node, ignore_ms) <= 60000,               \
                 "tp-typing: ignore-ms is out of range (0-60000 ms)");                             \
    IF_ENABLED(DT_NODE_HAS_PROP(node, layers),                                                     \
               (DT_FOREACH_PROP_ELEM(node, layers, TP_TYPING_CHECK_LAYER)                          \
                    static const uint8_t TP_TYPING_LAYERS_NAME(node)[] = DT_PROP(node, layers);))

struct tp_typing_rule {
    /* 使うトラックパッド（BIT(TP_KEYS_SIDE_LEFT)・BIT(TP_KEYS_SIDE_RIGHT)） */
    uint8_t sides;
    /* 使うレイヤー（num_layers が 0 なら、いつでも） */
    const uint8_t *layers;
    uint8_t num_layers;
    /* 打鍵してから無視する時間（0 なら無視しない） */
    uint16_t ignore_ms;
};

/* 最後のコンマまで含める（表の終わりに、使わない 1 行を足して、0 件でも配列を作れるようにする） */
#define TP_TYPING_ENTRY(node)                                                                      \
    {                                                                                              \
        .sides = TP_TYPING_SIDES(node),                                                            \
        .layers = COND_CODE_1(DT_NODE_HAS_PROP(node, layers), (TP_TYPING_LAYERS_NAME(node)),       \
                              (NULL)),                                                             \
        .num_layers = DT_PROP_LEN_OR(node, layers, 0),                                             \
        .ignore_ms = DT_PROP(node, ignore_ms),                                                     \
    },

DT_FOREACH_CHILD(TP_TYPING_NODE, TP_TYPING_DEFINE)

static const struct tp_typing_rule rules[] = {DT_FOREACH_CHILD(TP_TYPING_NODE, TP_TYPING_ENTRY){0}};

#define TP_TYPING_COUNT (ARRAY_SIZE(rules) - 1)

static bool rule_layer_ok(const struct tp_typing_rule *rule) {
    if (rule->num_layers == 0) {
        return true;
    }
    for (size_t i = 0; i < rule->num_layers; i++) {
        if (zmk_keymap_layer_active(rule->layers[i])) {
            return true;
        }
    }
    return false;
}

uint32_t tp_typing_ignore_ms(uint8_t side) {
    for (size_t i = 0; i < TP_TYPING_COUNT; i++) {
        const struct tp_typing_rule *rule = &rules[i];
        if ((rule->sides & BIT(side)) != 0 && rule_layer_ok(rule)) {
            return rule->ignore_ms;
        }
    }
    return 0;
}
