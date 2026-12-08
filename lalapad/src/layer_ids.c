/*
 * レイヤーの見分けの番号（レイヤーのノードに付けたラベル layer_id_<番号>）。
 *
 * ZMK はレイヤーを ID（keymap に書いた順番。0 から）で扱うので、キーマップでレイヤーを並べ替え・足し・消しすると、
 * 同じレイヤーでも ID が変わる。PC のアプリ（キー位置の送信の相手。key_stream.c）が、並べ替えの前と後で同じレイヤーを
 * 見分けられるよう、レイヤーごとに変わらない番号を持たせる。
 *
 * 見分けの番号は、keymap のレイヤーのノードに付けた devicetree のラベルで書く:
 *     layer_id_7: KANA_LAYER { display-name = "kana"; bindings = <...>; };
 * 番号（1〜255）はレイヤーを作ったときに決め、名前を変えても並べ替えても変えない。ラベルはノードに付いているので、
 * 手やエディタでレイヤーを並べ替えても、番号はレイヤーと一緒に動く（別の場所に並びを書く形だと、並べ替えたときに
 * 置いていかれて、気づかないまま別のレイヤーの番号になる）。同じラベルを 2 つ書くと devicetree の誤りでビルドが止まる。
 * ラベルは、全部のレイヤーに付けるか、1 つも付けないかのどちらか（一部だけに付けるとビルドが止まる。ラベルのないレイヤー
 * どうしを入れ替えても見分けられないため）。1 つも付けていなければ、番号はないものとして扱う。
 *
 * ここは、ビルドのときに決まる表（レイヤー ID ごとの番号）を持つだけで、実機には何も覚えさせない。
 */

#include <zephyr/devicetree.h>
#include <zephyr/sys/util.h>

#include <zmk/keymap.h>

#include "layer_ids.h"

/* ZMK Studio は使わない（キーマップの編集は、キーマップのファイルで行う）。有効にすると、ZMK のレイヤーの数え方が変わり
 * （無効のレイヤーも数える）、下の表とレイヤー ID がずれる */
BUILD_ASSERT(!IS_ENABLED(CONFIG_ZMK_STUDIO), "lalapad: ZMK Studio is not supported");

#define MAX_LAYERS 32
#define KEYMAP_NODE DT_INST(0, zmk_keymap)

BUILD_ASSERT(ZMK_KEYMAP_LAYERS_LEN <= MAX_LAYERS, "layer ids: up to 32 layers");

/* レイヤーのノード layer が、ラベル layer_id_<i> の付いたノードなら i（そうでなければ 0）を足す。
 * i = 0 のラベル（layer_id_0）は、ラベルがないのと同じ（番号は 1〜255） */
#define LAYER_ID_IF_LABELED(i, layer)                                                              \
    +(COND_CODE_1(DT_NODE_EXISTS(DT_NODELABEL(layer_id_##i)),                                      \
                  (DT_SAME_NODE(layer, DT_NODELABEL(layer_id_##i)) ? i : 0), (0)))
/* レイヤーのノードの見分けの番号（ラベルがなければ 0） */
#define LAYER_ID_OF(layer) (0 LISTIFY(256, LAYER_ID_IF_LABELED, (), layer))

/* レイヤー ID（ZMK と同じ数え方: keymap の有効な子ノードの順）ごとの番号 */
static const uint8_t compiled_ids[ZMK_KEYMAP_LAYERS_LEN] = {
    DT_FOREACH_CHILD_STATUS_OKAY_SEP(KEYMAP_NODE, LAYER_ID_OF, (, ))};

/* 1 つのレイヤーに付けられる layer_id_<番号> のラベルは 1 つだけ（devicetree は 1 つのノードにラベルをいくつも付けられる。
 * 2 つ付けると、上の式は番号を足してしまい、ほかのレイヤーの番号と重なることがある） */
#define LAYER_LABEL_IF_SAME(i, layer)                                                              \
    +(COND_CODE_1(DT_NODE_EXISTS(DT_NODELABEL(layer_id_##i)),                                      \
                  (DT_SAME_NODE(layer, DT_NODELABEL(layer_id_##i)) ? 1 : 0), (0)))
#define CHECK_ONE_LABEL(layer)                                                                     \
    BUILD_ASSERT((0 LISTIFY(256, LAYER_LABEL_IF_SAME, (), layer)) <= 1,                            \
                 "layer ids: a keymap layer has two layer_id_<n>: labels (one label per layer)");
DT_FOREACH_CHILD_STATUS_OKAY(KEYMAP_NODE, CHECK_ONE_LABEL)

/* 番号の付いたレイヤーの数。全部に付いているか、1 つも付いていないかのどちらかであること */
#define LAYER_HAS_ID(layer) +(LAYER_ID_OF(layer) != 0)
#define LABELED_LAYERS (0 DT_FOREACH_CHILD_STATUS_OKAY(KEYMAP_NODE, LAYER_HAS_ID))
BUILD_ASSERT(LABELED_LAYERS == 0 || LABELED_LAYERS == ZMK_KEYMAP_LAYERS_LEN,
             "layer ids: put a layer_id_<1-255>: label on every keymap layer, or on none of them");

size_t lalapad_layer_ids(const uint8_t **ids) {
    // レイヤーに番号が付いていなければ、見分けの番号を使わない
    if (LABELED_LAYERS == 0) {
        *ids = NULL;
        return 0;
    }
    *ids = compiled_ids;
    return ARRAY_SIZE(compiled_ids);
}
