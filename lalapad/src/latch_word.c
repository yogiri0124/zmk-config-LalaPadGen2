/*
 * 固定の behavior（behavior_latch.c）の「続けて打つ間だけ」（mode = <LATCH_WORD>。&word 対象 引数）の、続ける条件の表
 * （zmk,word-rules の子ノード。1 つが、対象と引数の組 1 つの条件）。
 *
 * &word でオンにしたものは、「続けるキー」を打っている間は続け、それ以外のキーを打ったら終える。条件は、キーの定義
 * ではなく、何をオンにしているか（対象と引数の組）ごとに、この表に書く（どのキーから始めても同じ条件。対象や
 * レイヤーごとにキーの定義を足さない）。「続けるキー」の決め方は 2 つあり、書いたほうを使う:
 * - キーの位置（continue-positions。基礎）: 並べた位置のキーは、何が割り当ててあっても続ける。レイヤーの割り当てを
 *   変えても、続く範囲は変わらない。キーコードを出さないキー（クリック・かな・マクロ・レイヤーのキー）にも効く。
 * - キーコード（continue-list と ignore-*。別枠）: 出たキーコードが当てはまれば続ける。位置のないもの
 *   （コンボで出すキーなど）にも効く。
 * 書いたものと、キーを押したときの動き:
 * - 位置だけ: 並べていない位置のキーの「押す」を、キーマップが処理し終えたところで終える。そのキーには、まだ
 *   効いている（レイヤーなら、そのレイヤーのキーとして出る。そのレイヤーで透過のキーなら、下のレイヤーのキー。
 *   修飾キーなら、修飾キーが付く）。次のキーからは効かない（そのキーの「離す」は、ZMK が押したときのレイヤーの
 *   割り当てで処理する）。
 *   見るのは、キーマップに届いた順（押した順ではない）: コンボや hold-tap が預かったキーは、預かりが解けて
 *   キーマップに届いたときに数える。このため、キーマップの listener より後ろに置いた listener（keymap_tail.c）
 *   から知らせてもらう。前に置いた listener で見ると、預けられたキーがまだ出ていないうちに終えて、そのキーに
 *   効かなくなる。キーマップに届かないキー（成立したコンボのキー、リーダーキーが預かっている間のキー）は数えない。
 *   キーコードは見ない。
 * - キーコードだけ: 当てはまらないキーコードの「押す」が届いたら終える。届くのは、キーマップがそのキーの割り当てを
 *   選んだ後、PC へ送る前なので、レイヤーなら、そのキーはそのレイヤーのキーとして出る（urob/zmk-auto-layer（MIT。
 *   ZMK Contributors）の auto-layer と同じ）。修飾キーなら、そのキーには付かない（ZMK 標準の &caps_word と同じ）。
 * - 両方: 並べた位置のキーは続ける（そのキーが出すキーコードでは終えない）。並べていない位置のキーは、出た
 *   キーコードで決める。キーコードがどのキーから出たかは、キーコードの時刻で引く（key_origin.c。押したキー位置の
 *   時刻が、そのキーの出すキーコードに渡る。コンボ・hold-tap が預かったキーも、長押しで後から出る修飾キーも、
 *   押したキーの位置になる）。同じ時刻に押されたキーが 2 つ以上あるときは、全部が並べた位置なら続ける。位置が
 *   引けないキーコード（マクロなど、後から自分の時刻で送るもの）は、キーコードで決める。成立したコンボの
 *   キーコードは、最初に押したコンボのキーの位置のものになる。
 * - どちらも書かない（表に行がない組も同じ）: 次のキーで終える（キーマップが処理し終えたキーの位置か、届いた
 *   キーコードの、早いほう）。
 * 位置で見るのは、キーマップのキー（位置 0〜ZMK_KEYMAP_LEN-1。トラックパッドのクリック・ジェスチャーの位置を含む）の
 * 「押す」。始めたキーの位置は、どれにも数えない（そこから出たキーコードでも終えない。もう一度押したときに
 * やめるのは、そのキーの behavior が行う。同じ組の &word をほかの位置にも置くなら、その位置も並べる）。
 * オンとオフの組の対象（かなモードなど）は、位置でだけ見る（中のキーが自分でキーコードを後から送ることがあるので、
 * キーコードの条件は書けない。書くとビルドが止まる。行がなければ、次に処理し終えたキーの位置で終える）。
 *
 * exit-layers: そのレイヤーが有効になったら終える。有効な間は始めない（押している間だけのオンにはなる）。
 */

#include <zephyr/devicetree.h>
#include <zephyr/kernel.h>
#include <string.h>

#include <zmk/behavior.h>
#include <zmk/events/keycode_state_changed.h>
#include <zmk/hid.h>
#include <zmk/keymap.h>
#include <zmk/keys.h>
#include <zmk/matrix.h>

#include <dt-bindings/zmk/modifiers.h>

#include "key_origin.h"
#include "latch_word.h"

struct latch_word_key {
    zmk_mod_flags_t modifiers;
    uint16_t page;
    uint16_t id;
};

struct latch_word_rule {
    /* 対象の番号と引数（target = <対象 引数>） */
    uint32_t target;
    uint32_t arg;
    /* 続けるキーの位置（なければ、位置では見ない） */
    const uint8_t *continue_positions;
    size_t num_continue_positions;
    /* キーコードの条件（continue-list か ignore-*）を書いてあるか */
    bool by_keycode;
    const struct latch_word_key *continue_keys;
    size_t num_continue_keys;
    bool ignore_alphas;
    bool ignore_numbers;
    bool ignore_modifiers;
    const zmk_keymap_layer_id_t *exit_layers;
    size_t num_exit_layers;
};

#define WORD_RULES_NODE DT_COMPAT_GET_ANY_STATUS_OKAY(zmk_word_rules)
#define LATCH_TARGETS_NODE DT_COMPAT_GET_ANY_STATUS_OKAY(zmk_latch_targets)

#if DT_HAS_COMPAT_STATUS_OKAY(zmk_word_rules)

#define WR_BY_KEYCODE(node)                                                                        \
    (DT_NODE_HAS_PROP(node, continue_list) || DT_PROP(node, ignore_alphas) ||                      \
     DT_PROP(node, ignore_numbers) || DT_PROP(node, ignore_modifiers))

#define WR_KEY(node, prop, i)                                                                      \
    {                                                                                              \
        .modifiers = SELECT_MODS(DT_PROP_BY_IDX(node, prop, i)),                                   \
        .page = ZMK_HID_USAGE_PAGE(DT_PROP_BY_IDX(node, prop, i)),                                 \
        .id = ZMK_HID_USAGE_ID(DT_PROP_BY_IDX(node, prop, i)),                                     \
    }

#define WR_EXIT_OK(node, prop, i) &&(DT_PROP_BY_IDX(node, prop, i) < ZMK_KEYMAP_LAYERS_LEN)
#define WR_POSITION_OK(node, prop, i) &&(DT_PROP_BY_IDX(node, prop, i) < ZMK_KEYMAP_LEN)

/* 対象の一覧の数と、オンとオフの組（bindings に 2 つ）の対象の番号のビット。行ごとのマクロ（DT_FOREACH_CHILD の中）
 * からは DT_FOREACH_CHILD を重ねて使えないので、先に定数にしておく */
#define WR_COUNT_ONE(child) +1
#define WR_CHILD_IS_PAIR(child)                                                                        COND_CODE_1(DT_NODE_HAS_PROP(child, bindings), (DT_PROP_LEN(child, bindings) == 2), (0))
#define WR_PAIR_BIT(child) | (WR_CHILD_IS_PAIR(child) << DT_NODE_CHILD_IDX(child))
enum {
    WR_TARGETS_LEN = (0 DT_FOREACH_CHILD(LATCH_TARGETS_NODE, WR_COUNT_ONE)),
};
BUILD_ASSERT(WR_TARGETS_LEN <= 31, "word rule: up to 31 latch targets");
enum {
    WR_PAIR_TARGETS = (0 DT_FOREACH_CHILD(LATCH_TARGETS_NODE, WR_PAIR_BIT)),
};
#define WR_TARGET_IS_PAIR(t) ((t) < WR_TARGETS_LEN && ((WR_PAIR_TARGETS >> ((t) & 31)) & 1))

#define WR_DATA(node)                                                                              \
    BUILD_ASSERT(DT_PROP_LEN(node, target) == 2,                                                   \
                 "word rule: target takes a latch target and its argument");                      \
    BUILD_ASSERT(DT_PROP_BY_IDX(node, target, 0) < WR_TARGETS_LEN,                                 \
                 "word rule: target must be a latch target (LT_...)");                             \
    BUILD_ASSERT(!(WR_BY_KEYCODE(node) && WR_TARGET_IS_PAIR(DT_PROP_BY_IDX(node, target, 0))),     \
                 "word rule: a pair of on and off keys takes continue-positions only");            \
    BUILD_ASSERT(1 COND_CODE_1(DT_NODE_HAS_PROP(node, exit_layers),                                \
                               (DT_FOREACH_PROP_ELEM(node, exit_layers, WR_EXIT_OK)), ()),         \
                 "word rule: exit-layers must be layer numbers in the keymap");                    \
    BUILD_ASSERT(1 COND_CODE_1(DT_NODE_HAS_PROP(node, continue_positions),                         \
                               (DT_FOREACH_PROP_ELEM(node, continue_positions, WR_POSITION_OK)),   \
                               ()),                                                                \
                 "word rule: continue-positions must be key positions in the keymap");             \
    COND_CODE_1(DT_NODE_HAS_PROP(node, continue_positions),                                        \
                (static const uint8_t _CONCAT(wr_positions_, node)[] =           \
                     DT_PROP(node, continue_positions);),                                          \
                ())                                                                                \
    COND_CODE_1(DT_NODE_HAS_PROP(node, continue_list),                                             \
                (static const struct latch_word_key _CONCAT(wr_keys_, node)[] = {\
                     DT_FOREACH_PROP_ELEM_SEP(node, continue_list, WR_KEY, (, ))};),               \
                ())                                                                                \
    COND_CODE_1(DT_NODE_HAS_PROP(node, exit_layers),                                               \
                (static const zmk_keymap_layer_id_t _CONCAT(wr_exit_, node)[] =  \
                     DT_PROP(node, exit_layers);),                                                 \
                ())

#define WR_RULE(node)                                                                              \
    {                                                                                              \
        .target = DT_PROP_BY_IDX(node, target, 0),                                                 \
        .arg = DT_PROP_BY_IDX(node, target, 1),                                                    \
        .continue_positions = COND_CODE_1(DT_NODE_HAS_PROP(node, continue_positions),              \
                                          (_CONCAT(wr_positions_, node)),        \
                                          (NULL)),                                                 \
        .num_continue_positions = DT_PROP_LEN_OR(node, continue_positions, 0),                     \
        .by_keycode = WR_BY_KEYCODE(node),                                                         \
        .continue_keys = COND_CODE_1(DT_NODE_HAS_PROP(node, continue_list),                        \
                                     (_CONCAT(wr_keys_, node)), (NULL)),         \
        .num_continue_keys = DT_PROP_LEN_OR(node, continue_list, 0),                               \
        .ignore_alphas = DT_PROP(node, ignore_alphas),                                             \
        .ignore_numbers = DT_PROP(node, ignore_numbers),                                           \
        .ignore_modifiers = DT_PROP(node, ignore_modifiers),                                       \
        .exit_layers = COND_CODE_1(DT_NODE_HAS_PROP(node, exit_layers),                            \
                                   (_CONCAT(wr_exit_, node)), (NULL)),           \
        .num_exit_layers = DT_PROP_LEN_OR(node, exit_layers, 0),                                   \
    },

DT_FOREACH_CHILD(WORD_RULES_NODE, WR_DATA)

static const struct latch_word_rule rules[] = {DT_FOREACH_CHILD(WORD_RULES_NODE, WR_RULE)};

const struct latch_word_rule *latch_word_find_rule(const struct zmk_behavior_binding *inner) {
    // 中のキーで比べる（同じ中のキーを、引数を選ぶ対象と、引数込みの対象のどちらで指しても、同じ条件になる）。
    // 同じ中のキーの行が 2 つあれば、先に書いたほう
    for (size_t i = 0; i < ARRAY_SIZE(rules); i++) {
        struct zmk_behavior_binding b;
        if (latch_resolve(rules[i].target, rules[i].arg, &b) &&
            strcmp(b.behavior_dev, inner->behavior_dev) == 0 && b.param1 == inner->param1 &&
            b.param2 == inner->param2) {
            return &rules[i];
        }
    }
    return NULL;
}

#else

const struct latch_word_rule *latch_word_find_rule(const struct zmk_behavior_binding *inner) {
    return NULL;
}

#endif // DT_HAS_COMPAT_STATUS_OKAY(zmk_word_rules)

bool latch_word_exits_on_layer(const struct latch_word_rule *rule, zmk_keymap_layer_id_t layer) {
    if (rule == NULL) {
        return false;
    }
    for (size_t i = 0; i < rule->num_exit_layers; i++) {
        if (rule->exit_layers[i] == layer) {
            return true;
        }
    }
    return false;
}

bool latch_word_exit_layer_active(const struct latch_word_rule *rule) {
    if (rule == NULL) {
        return false;
    }
    for (size_t i = 0; i < rule->num_exit_layers; i++) {
        if (zmk_keymap_layer_active(rule->exit_layers[i])) {
            return true;
        }
    }
    return false;
}

static bool is_alpha(uint16_t page, uint32_t id) {
    return page == HID_USAGE_KEY && id >= HID_USAGE_KEY_KEYBOARD_A && id <= HID_USAGE_KEY_KEYBOARD_Z;
}

static bool is_number(uint16_t page, uint32_t id) {
    if (page != HID_USAGE_KEY) {
        return false;
    }
    return (id >= HID_USAGE_KEY_KEYBOARD_1_AND_EXCLAMATION &&
            id <= HID_USAGE_KEY_KEYBOARD_0_AND_RIGHT_PARENTHESIS) ||
           (id >= HID_USAGE_KEY_KEYPAD_1_AND_END && id <= HID_USAGE_KEY_KEYPAD_0_AND_INSERT) ||
           id == HID_USAGE_KEY_KEYPAD_00 || id == HID_USAGE_KEY_KEYPAD_000;
}

/* キーコードが、続けるキー（continue-list・ignore-*）に当てはまるか */
static bool keycode_continues(const struct latch_word_rule *rule,
                              const struct zmk_keycode_state_changed *ev) {
    if (rule->ignore_alphas && is_alpha(ev->usage_page, ev->keycode)) {
        return true;
    }
    if (rule->ignore_numbers && is_number(ev->usage_page, ev->keycode)) {
        return true;
    }
    if (rule->ignore_modifiers && is_mod(ev->usage_page, ev->keycode)) {
        return true;
    }
    const zmk_mod_flags_t mods = ev->implicit_modifiers | zmk_hid_get_explicit_mods();
    for (size_t i = 0; i < rule->num_continue_keys; i++) {
        const struct latch_word_key *k = &rule->continue_keys[i];
        if (k->page == ev->usage_page && k->id == ev->keycode &&
            (k->modifiers & mods) == k->modifiers) {
            return true;
        }
    }
    return false;
}

static bool position_listed(const struct latch_word_rule *rule, uint32_t position) {
    if (rule == NULL) {
        return false;
    }
    for (size_t i = 0; i < rule->num_continue_positions; i++) {
        if (rule->continue_positions[i] == position) {
            return true;
        }
    }
    return false;
}

/* 位置の条件も、キーコードの条件もない（行がない組も）: 次のキーで終える */
static bool any_key_ends(const struct latch_word_rule *rule) {
    return rule == NULL || (rule->num_continue_positions == 0 && !rule->by_keycode);
}

bool latch_word_ends_on_position(const struct latch_word_rule *rule, uint32_t position) {
    if (any_key_ends(rule)) {
        return true;
    }
    if (rule->by_keycode) {
        // キーコードの条件がある: 位置では終えない（並べていない位置のキーは、出たキーコードで決める）
        return false;
    }
    return !position_listed(rule, position);
}

/* このキーコードは、続ける位置のキーか、始めたキーから出たか */
static bool keycode_from_continue_position(const struct latch_word_rule *rule,
                                           const struct zmk_keycode_state_changed *kc,
                                           uint32_t start_position) {
    uint32_t positions[KEY_ORIGIN_MAX];
    const size_t n = key_origin_positions(kc->timestamp, positions);
    for (size_t i = 0; i < n; i++) {
        if (positions[i] != start_position && !position_listed(rule, positions[i])) {
            return false;
        }
    }
    return n > 0;
}

bool latch_word_ends_on_keycode(const struct latch_word_rule *rule,
                                const struct zmk_keycode_state_changed *kc,
                                uint32_t start_position) {
    if (!any_key_ends(rule) && !rule->by_keycode) {
        // 位置だけ: キーコードは見ない
        return false;
    }
    if (keycode_from_continue_position(rule, kc, start_position)) {
        return false;
    }
    return any_key_ends(rule) || !keycode_continues(rule, kc);
}
