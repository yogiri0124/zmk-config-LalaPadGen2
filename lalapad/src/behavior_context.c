/*
 * 直前の文字で出すものが変わるキーと、直前に出した文字の履歴。
 * 何のあとで何を出すかは、keymap のルートの規則の表（zmk,context-rules）に書く（キーごとには定義しない）。
 * 規則が指すものは 2 つあり、規則ごとにどちらかを書く:
 * - キーの位置（key-positions。基礎）: レイヤーの割り当ては変えずに、その位置に置いてあるキーの出す文字を差し替える
 *       th_e { key-positions = <20>; layers = <0>; after = <T H>; bindings = <&kp E>; };
 *       ka_n { key-positions = <16 17>; after = <CX_KANA(KN_KA)>; bindings = <&kana_key KN_NN>; };
 *   当てはまらないときは、置いてあるキーがそのまま働く。
 * - キーの名前（key。&ctx 名前 を置いたところ。位置のないところ（コンボ・hold-tap のタップ側）や、専用のキーに使う）
 *       r1 { key = <CX(0)>; after = <A>; bindings = <&kp O>; };
 *       r5 { key = <CX(0)>; repeat; };                          // ほかに当たらなければ、直前をもう一度
 *   当てはまらないときは、引数の文字をそのまま出す（&ctx F なら F、&ctx CX_KANA(KN_KA) なら「か」。CX(n) なら何も
 *   出さない）。名前の書き方は dt-bindings/lalapad/ctx.h。
 * 条件（after・within-ms・idle-ms・layers）と、出すもの（bindings・repeat）は、どちらも同じ。
 *
 * 規則の選び方（そのキーの規則のうち、当てはまるものから）:
 * - after が履歴の終わりと一致する（after のない規則は、いつでも一致）。within-ms があれば、直前の文字からその
 *   時間以内。idle-ms があれば、最後のキー入力からその時間以上あいている。repeat の規則は、履歴が空なら当てはまらない。
 * - layers があれば、書いたレイヤーのどれかが有効なときだけ（リーダーキーの並びと同じ決まり）。
 * - いくつも当てはまるときは、layers に書いた有効なレイヤーがいちばん上のもの（layers のない規則は、いちばん下）。
 *   同じなら after がいちばん長いもの。それも同じなら、先に書いたもの。
 * 見つかれば、その bindings のキーを押す（離したら離す）。repeat の規則なら、直前の文字をもう一度出す。
 * 出したものは、ほかのキーと同じく履歴に入る（T H のあとに E を出したら、履歴は T H E）。
 *
 * 位置の規則の差し替えは、「キーが文字を出すところ」で行う（キーを押した瞬間ではない）:
 * - ふつうのキー（&kp、hold-tap のタップ、&morph など、キーコードを出すキー）: キーコードの「押す」の出来事が
 *   届いたところで、どのキー位置から出たかを時刻で引き（key_origin.c）、その位置の規則が当てはまれば、その
 *   キーコードは通さずに、規則のキーを押す。そのキーコードの「離す」が届いたら、通さずに、規則のキーを離す。
 * - かなのキー（&kana_key。かな・編集用のキー）: かなを送るところ（同時押しの判定が済んだ後）で、かな入力の
 *   モジュールが聞きに来る（context_position_pressed）。当てはまれば、かなは送らずに、規則のキーを押す。
 * キーを押した瞬間に横取りしない理由: ZMK のコンボ・hold-tap は、キーを預かって後から出す。押した瞬間に差し替えると、
 * 預かり中の前のキーを追い越し、履歴にもまだ入っていない。出すところなら、順番どおりで、履歴も合っている。
 * その位置の長押し（修飾キー・レイヤー）やコンボは、そのまま働く。
 * 位置の規則がかからないもの:
 * - 修飾キーのキーコード（長押しで出る Shift など）。Ctrl・Alt・Win を押している間のキー（ショートカット）。
 * - キーコードを出さないキー・押した時刻を渡さずに後から送るキー（マクロ・&seq・&alt・&text・漢字のキー・
 *   レイヤーのキー・クリック・&none）。専用のキーにしたい位置には、&ctx CX(n) を置く。
 * - 同じ時刻（ミリ秒）に 2 つ以上のキーが押されていて、どの位置のものか決められないキーコード。
 * - 成立したコンボが出すキー（キーコードは、最初に押したコンボのキーの時刻を持つので、位置だけでは、その位置の
 *   キーと見分けられない。コンボの残りのキーが時間内に押されたかと、キーマップに届いたキーから見分ける:
 *   keycode_from_keymap）。
 * - 規則のキーが出すもの（1 回押したキーにかかる差し替えは 1 回だけ）。
 * layers は、文字を出すところで見る（hold-tap のタップは、離したときに出る。その前にレイヤーのキーを離していたら、
 * そのレイヤーの規則はかからない）。
 *
 * 履歴（新しいほうから HISTORY_MAX 個まで）:
 * - ふつうのキー: キーコードの「押す」の出来事から数える。英字は Shift のあり・なしを区別しない。数字・記号は
 *   Shift つき（押している Shift を含む）を別の文字として扱う。
 *   - Space・Enter・Tab: 語の頭（CX_START）だけにする          - Backspace: 1 つ戻す
 *   - Ctrl・Alt・Win といっしょのキー、矢印・Home・Esc・F キーなど（文字でないキー）: 空にする
 *   - 修飾キーだけ、キーボード以外（音量など）のキー: 何もしない
 * - かな・漢字: かな入力のモジュールが送るときに知らせる（CX_KANA・CX_KANJI。context.h）。かな・漢字のローマ字の打鍵は
 *   数えない（「か」は K と A ではなく、「か」1 つ）。打鍵の列（&seq）は、打鍵 1 つずつをふつうのキーとして数える。
 *   かなのローマ字の打鍵かどうかは、送信キューの「修飾キーを隠す／戻す」合図の間かどうかで見分ける
 *   （kana_output_sending。制約: その数〜数十 ms の間に、キューを通らないほかのキーを押すと、そのキーも数えない）。
 * - クリック、接続先（USB・BLE プロファイル）の切り替え、かな配列モードのオン／オフ、Alt コードの送信: 空にする。
 * 制約: キーボードは画面を見ていないので、マウスでカーソルを動かしただけのとき（クリックなし）や、IME の変換・確定の
 * あとは、履歴と画面の文字が合わない（かなは、変換後の漢字ではなく、打ったかなが履歴に残る）。
 *
 * この listener は Alt コードより前に足す（CMakeLists.txt。Alt コードが預けて後から通し直す入力を、届いた時点で見る）。
 * 状態はシステムワークキューで触る（behavior のコールバック、listener、接続先の切り替えのワーク）。
 */

#define DT_DRV_COMPAT zmk_behavior_context

#include <string.h>
#include <zephyr/device.h>
#include <zephyr/input/input.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <drivers/behavior.h>

#include <zmk/behavior.h>
#include <zmk/event_manager.h>
#include <zmk/events/endpoint_changed.h>
#include <zmk/events/keycode_state_changed.h>
#include <zmk/hid.h>
#include <zmk/keys.h>
#include <zmk/events/position_state_changed.h>
#include <zmk/keymap.h>
#include <zmk/matrix.h>

#include <dt-bindings/zmk/hid_usage_pages.h>
#include <dt-bindings/zmk/keys.h>
#include <dt-bindings/zmk/modifiers.h>

#include <dt-bindings/lalapad/ctx.h>

#include "alt_code.h"
#include "context.h"
#include "key_origin.h"
#include "kana_output.h"
#include "kanji_chord.h"
#include "kanji_output.h"
#include "mod_mask.h"

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

#if !DT_HAS_COMPAT_STATUS_OKAY(zmk_context_rules)
#error "context: add a zmk,context-rules node to the keymap root (it may have no rules)"
#endif

#define RULES_NODE DT_COMPAT_GET_ANY_STATUS_OKAY(zmk_context_rules)

BUILD_ASSERT(DT_NUM_INST_STATUS_OKAY(zmk_context_rules) == 1,
             "context: put exactly one zmk,context-rules node in the keymap");

/* かな・漢字を自分で出せるか（引数や repeat がかな・漢字のとき。かな入力のキーの定義があるビルドだけ） */
#define CONTEXT_HAS_KANA                                                                           \
    (IS_ENABLED(CONFIG_ZMK_BEHAVIOR_KANA) && DT_HAS_COMPAT_STATUS_OKAY(zmk_behavior_kana))
#define CONTEXT_HAS_KANJI                                                                          \
    (IS_ENABLED(CONFIG_ZMK_BEHAVIOR_KANA) && DT_HAS_COMPAT_STATUS_OKAY(zmk_behavior_kanji))

/* ---- 文字（履歴と規則で使う値。dt-bindings/lalapad/ctx.h） ---- */

#define SHIFT_MODS (MOD_LSFT | MOD_RSFT)

static uint8_t token_page(uint32_t token) { return ZMK_HID_USAGE_PAGE(token); }

/* ふつうのキーか（CX(n)・かな・漢字・語の頭ではない） */
static bool token_is_key(uint32_t token) {
    const uint8_t page = token_page(token);
    return page < CX_PAGE_ID || page > CX_PAGE_START;
}

static bool key_is_letter(uint32_t id) { return id >= 0x04 && id <= 0x1D; } /* A〜Z */

/* キーボードのキー id（Shift がかかっているかは shift）を、履歴・規則で比べる形にする:
 * 英字は Shift を外し、ほかは Shift を左 Shift にそろえる */
static uint32_t key_token(uint32_t id, bool shift) {
    const uint32_t token = ZMK_HID_USAGE(HID_USAGE_KEY, id);
    return (shift && !key_is_letter(id)) ? LS(token) : token;
}

/* 規則に書かれた文字を、履歴と比べる形にする（キーボードのキーは key_token と同じ形に。ほかはそのまま） */
static uint32_t normalize_token(uint32_t token) {
    if (!token_is_key(token)) {
        return token;
    }
    const uint8_t page = token_page(token);
    if (page != 0 && page != HID_USAGE_KEY) {
        return token;
    }
    return key_token(ZMK_HID_USAGE_ID(token), (SELECT_MODS(token) & SHIFT_MODS) != 0);
}

/* ---- 履歴 ---- */

#define HISTORY_MAX 8

/* 古い順。history[history_len - 1] が直前の文字 */
static uint32_t history[HISTORY_MAX];
static uint8_t history_len;
/* 直前の文字を足した時刻（within-ms の判定用） */
static int64_t history_ms;
/* 最後にキー入力があった時刻（idle-ms の判定用。履歴に入らないキー・履歴を消すキーも数える。修飾キーは数えない） */
static int64_t activity_ms;

static void history_push(uint32_t token, int64_t timestamp) {
    if (history_len == HISTORY_MAX) {
        memmove(&history[0], &history[1], sizeof(history[0]) * (HISTORY_MAX - 1));
        history_len--;
    }
    history[history_len++] = token;
    history_ms = timestamp;
    activity_ms = timestamp;
}

void context_reset(void) {
    history_len = 0;
    activity_ms = k_uptime_get();
}

void context_record(uint32_t token) { history_push(token, k_uptime_get()); }

/* キーボードのキー 1 つ（id。mods は、そのキーにかかる修飾キー）を履歴に反映する */
static void record_keyboard_key(uint32_t id, uint8_t mods, int64_t timestamp) {
    if (id >= 0xE0 && id <= 0xE7) {
        // 修飾キーそのもの
        return;
    }
    if ((mods & ~SHIFT_MODS) != 0) {
        // Ctrl・Alt・Win といっしょ（ショートカット）: 何が起きたかわからない
        context_reset();
        return;
    }
    switch (id) {
    case 0x28: /* Enter */
    case 0x2B: /* Tab */
    case 0x2C: /* Space */
    case 0x58: /* テンキーの Enter */
        context_reset();
        history_push(CX_START, timestamp);
        return;
    case 0x2A: /* Backspace */
        if (history_len > 0) {
            history_len--;
        }
        history_ms = timestamp;
        activity_ms = timestamp;
        return;
    default:
        break;
    }
    // 文字のキー: 英字、数字、記号、テンキーの記号・数字、英語配列にない記号のキー（0x64、INT1（ろ）、INT3（¥））
    const bool printable = (id >= 0x04 && id <= 0x27) || (id >= 0x2D && id <= 0x38) ||
                           (id >= 0x54 && id <= 0x57) || (id >= 0x59 && id <= 0x64) || id == 0x87 ||
                           id == 0x89;
    if (!printable) {
        // 矢印・Home・End・Delete・Esc・F キー・IME のキーなど
        context_reset();
        return;
    }
    history_push(key_token(id, (mods & SHIFT_MODS) != 0), timestamp);
}

/* キー 1 つ（page・id・かかる修飾キー）を履歴に反映する。キーボード以外（音量など）は何もしない */
static void record_key(uint16_t page, uint32_t id, uint8_t mods, int64_t timestamp) {
    if (page == 0 || page == HID_USAGE_KEY) {
        record_keyboard_key(id, mods, timestamp);
    }
}

void context_record_key(uint32_t keycode) {
    record_key(ZMK_HID_USAGE_PAGE(keycode), ZMK_HID_USAGE_ID(keycode), SELECT_MODS(keycode),
               k_uptime_get());
}

/* ---- 規則の表 ---- */

struct context_rule {
    /* キーの名前の規則: どのキーか（&ctx の引数）。位置の規則（positions_len > 0）では使わない */
    uint32_t key;
    /* 位置の規則: どの位置のキーか */
    const uint8_t *positions;
    uint8_t positions_len;
    /* 直前に出した文字の並び（古い順）。after_len が 0 なら、いつでも当てはまる */
    const uint32_t *after;
    uint8_t after_len;
    /* 使うレイヤー（layers_len が 0 なら、いつでも） */
    const uint8_t *layers;
    uint8_t layers_len;
    /* 直前の文字をもう一度出す（binding は使わない） */
    bool repeat;
    /* 直前の文字からこの時間以内だけ当てはまる（0 = 時間を見ない） */
    uint16_t within_ms;
    uint16_t idle_ms;
    struct zmk_behavior_binding binding;
};

#define RULE_HAS_AFTER(node) DT_NODE_HAS_PROP(node, after)
#define RULE_HAS_POSITIONS(node) DT_NODE_HAS_PROP(node, key_positions)
#define RULE_HAS_LAYERS(node) DT_NODE_HAS_PROP(node, layers)
#define RULE_AFTER_NAME(node) _CONCAT(context_rule_after_, DT_DEP_ORD(node))
#define RULE_POSITIONS_NAME(node) _CONCAT(context_rule_positions_, DT_DEP_ORD(node))
#define RULE_LAYERS_NAME(node) _CONCAT(context_rule_layers_, DT_DEP_ORD(node))

#define RULE_POSITION_OK(node, prop, i) &&(DT_PROP_BY_IDX(node, prop, i) < ZMK_KEYMAP_LEN)
#define RULE_LAYER_OK(node, prop, i) &&(DT_PROP_BY_IDX(node, prop, i) < ZMK_KEYMAP_LAYERS_LEN)

#define RULE_CHECK(node)                                                                           \
    BUILD_ASSERT(DT_NODE_HAS_PROP(node, key) != RULE_HAS_POSITIONS(node),                          \
                 "context rule: set exactly one of key and key-positions");                        \
    BUILD_ASSERT(1 COND_CODE_1(RULE_HAS_POSITIONS(node),                                           \
                               (DT_FOREACH_PROP_ELEM(node, key_positions, RULE_POSITION_OK)), ()), \
                 "context rule: key-positions must be key positions in the keymap");               \
    BUILD_ASSERT(1 COND_CODE_1(RULE_HAS_LAYERS(node),                                              \
                               (DT_FOREACH_PROP_ELEM(node, layers, RULE_LAYER_OK)), ()),           \
                 "context rule: layers has a layer that does not exist");                          \
    BUILD_ASSERT(DT_NODE_HAS_PROP(node, bindings) != DT_PROP(node, repeat),                        \
                 "context rule: set exactly one of bindings and repeat");                          \
    BUILD_ASSERT(COND_CODE_1(DT_NODE_HAS_PROP(node, bindings), (DT_PROP_LEN(node, bindings) == 1), \
                             (1)),                                                                 \
                 "context rule: bindings must have exactly one entry");                            \
    BUILD_ASSERT(COND_CODE_1(RULE_HAS_AFTER(node),                                                 \
                             (DT_PROP_LEN(node, after) >= 1 &&                                     \
                              DT_PROP_LEN(node, after) <= HISTORY_MAX),                            \
                             (1)),                                                                 \
                 "context rule: after must have 1 to 8 entries");                                  \
    BUILD_ASSERT(DT_PROP(node, within_ms) >= 0 && DT_PROP(node, within_ms) <= 60000,               \
                 "context rule: within-ms is out of range (0-60000 ms)");                         \
    BUILD_ASSERT(DT_PROP(node, idle_ms) >= 0 && DT_PROP(node, idle_ms) <= 60000,                   \
                 "context rule: idle-ms is out of range (0-60000 ms)");

#define RULE_ARRAYS_DEFINE(node)                                                                   \
    COND_CODE_1(RULE_HAS_AFTER(node),                                                              \
                (static const uint32_t RULE_AFTER_NAME(node)[] = DT_PROP(node, after);), ())       \
    COND_CODE_1(RULE_HAS_POSITIONS(node),                                                          \
                (static const uint8_t RULE_POSITIONS_NAME(node)[] = DT_PROP(node, key_positions);),\
                ())                                                                                \
    COND_CODE_1(RULE_HAS_LAYERS(node),                                                             \
                (static const uint8_t RULE_LAYERS_NAME(node)[] = DT_PROP(node, layers);), ())

/* 最後のコンマまで含める（表の終わりに、使わない 1 行を足して、規則が 0 個でも配列を作れるようにする） */
#define RULE_ENTRY(node)                                                                           \
    {                                                                                              \
        .key = DT_PROP_OR(node, key, 0),                                                           \
        .positions = COND_CODE_1(RULE_HAS_POSITIONS(node), (RULE_POSITIONS_NAME(node)), (NULL)),   \
        .positions_len = COND_CODE_1(RULE_HAS_POSITIONS(node), (DT_PROP_LEN(node, key_positions)), \
                                     (0)),                                                         \
        .after = COND_CODE_1(RULE_HAS_AFTER(node), (RULE_AFTER_NAME(node)), (NULL)),               \
        .after_len = COND_CODE_1(RULE_HAS_AFTER(node), (DT_PROP_LEN(node, after)), (0)),           \
        .layers = COND_CODE_1(RULE_HAS_LAYERS(node), (RULE_LAYERS_NAME(node)), (NULL)),            \
        .layers_len = COND_CODE_1(RULE_HAS_LAYERS(node), (DT_PROP_LEN(node, layers)), (0)),        \
        .repeat = DT_PROP(node, repeat),                                                           \
        .within_ms = DT_PROP(node, within_ms),                                                     \
        .idle_ms = DT_PROP(node, idle_ms),                                                         \
        .binding = COND_CODE_1(DT_NODE_HAS_PROP(node, bindings),                                   \
                               (ZMK_KEYMAP_EXTRACT_BINDING(0, node)), ({0})),                      \
    },

DT_FOREACH_CHILD(RULES_NODE, RULE_CHECK)
DT_FOREACH_CHILD(RULES_NODE, RULE_ARRAYS_DEFINE)

static const struct context_rule rules[] = {DT_FOREACH_CHILD(RULES_NODE, RULE_ENTRY){0}};

#define RULE_COUNT (ARRAY_SIZE(rules) - 1)

/* 位置の規則が 1 つでもあるか（なければ、位置の規則のための処理は何もしない） */
#define RULE_POSITIONS_PLUS(node) +RULE_HAS_POSITIONS(node)
static const bool has_position_rules = (0 DT_FOREACH_CHILD(RULES_NODE, RULE_POSITIONS_PLUS)) > 0;

static bool rule_has_position(const struct context_rule *rule, uint32_t position) {
    for (size_t i = 0; i < rule->positions_len; i++) {
        if (rule->positions[i] == position) {
            return true;
        }
    }
    return false;
}

/* position に、位置の規則があるか */
static bool position_has_rules(uint32_t position) {
    if (!has_position_rules) {
        return false;
    }
    for (size_t i = 0; i < RULE_COUNT; i++) {
        if (rule_has_position(&rules[i], position)) {
            return true;
        }
    }
    return false;
}

/* 規則を今使えるなら、レイヤーの優先の度合い（1 以上。layers のいちばん上の有効なレイヤー + 2、layers が
 * なければ 1）。使えなければ 0 */
static uint32_t rule_layer_rank(const struct context_rule *rule) {
    if (rule->layers_len == 0) {
        return 1;
    }
    uint32_t rank = 0;
    for (size_t i = 0; i < rule->layers_len; i++) {
        if (zmk_keymap_layer_active(rule->layers[i])) {
            rank = MAX(rank, (uint32_t)rule->layers[i] + 2);
        }
    }
    return rank;
}

static bool rule_matches(const struct context_rule *rule, int64_t timestamp) {
    if (rule->after_len > history_len) {
        return false;
    }
    if (rule->repeat && history_len == 0) {
        // もう一度出すものがない
        return false;
    }
    const uint32_t *tail = &history[history_len - rule->after_len];
    for (size_t i = 0; i < rule->after_len; i++) {
        if (normalize_token(rule->after[i]) != tail[i]) {
            return false;
        }
    }
    if (rule->within_ms > 0 && (history_len == 0 || timestamp - history_ms > rule->within_ms)) {
        return false;
    }
    // 起動してから何も打っていなければ、あいているものとして扱う
    if (rule->idle_ms > 0 && activity_ms != 0 && timestamp - activity_ms < rule->idle_ms) {
        return false;
    }
    return true;
}

/* 使う規則（なければ NULL）。by_position なら位置 target の規則、そうでなければ名前 target（&ctx の引数）の規則 */
static const struct context_rule *find_rule(bool by_position, uint32_t target, int64_t timestamp) {
    const struct context_rule *best = NULL;
    uint32_t best_rank = 0;
    for (size_t i = 0; i < RULE_COUNT; i++) {
        const struct context_rule *rule = &rules[i];
        if (by_position ? !rule_has_position(rule, target)
                        : (rule->positions_len > 0 || rule->key != target)) {
            continue;
        }
        const uint32_t rank = rule_layer_rank(rule);
        if (rank == 0 || !rule_matches(rule, timestamp)) {
            continue;
        }
        if (best == NULL || rank > best_rank ||
            (rank == best_rank && rule->after_len > best->after_len)) {
            best = rule;
            best_rank = rank;
        }
    }
    return best;
}

/* ---- キー ---- */

/* 押しているキー（&ctx のキーと、位置の規則で差し替えたキー。離したときに、押したものを離す）。同時に押して
 * おける数 */
#define ACTIVE_MAX 8

struct context_active {
    bool used;
    uint32_t position;
    /* 位置の規則で差し替えた（&ctx のキーではない） */
    bool replaced;
    /* 位置の規則で、通さなかったキーコード（その「離す」が届いたら、通さずに、押したものを離す。
     * swallowed_key でなければ、かなのキーを差し替えた: かなのキーを離したときに離す） */
    bool swallowed_key;
    uint16_t swallowed_page;
    uint32_t swallowed_id;
    /* swallowed_key: そのキーコードの「押す」の時刻（＝キー位置を押した時刻）と、キー位置を離した時刻（まだ離して
     * いなければ 0）。「離す」のキーコードは、このどちらかの時刻を持つ（&kp はキー位置を離した時刻、hold-tap の
     * タップは押した時刻）。同じキーコードを出すほかのキーの「離す」と取り違えないように、時刻でも突き合わせる */
    int64_t pressed_ts;
    int64_t released_ts;
    /* 規則の bindings のキーを押している（NULL なら keycode を押している） */
    const struct zmk_behavior_binding *binding;
    /* 自分で押しているキーコード（0 = 押していない） */
    uint32_t keycode;
};

static struct context_active actives[ACTIVE_MAX];

static struct context_active *find_active(uint32_t position) {
    for (size_t i = 0; i < ARRAY_SIZE(actives); i++) {
        if (actives[i].used && actives[i].position == position) {
            return &actives[i];
        }
    }
    return NULL;
}

static struct context_active *alloc_active(uint32_t position) {
    for (size_t i = 0; i < ARRAY_SIZE(actives); i++) {
        if (!actives[i].used) {
            actives[i] = (struct context_active){.used = true, .position = position};
            return &actives[i];
        }
    }
    return NULL;
}

/* 文字 token をそのまま出す（引数の文字、repeat）。ふつうのキーは「押す」を送り、離すために active に覚える
 * （active が NULL なら、すぐ離す）。かな・漢字は 1 回送る。CX(n)・語の頭は何も出さない */
static void emit_token(const struct zmk_behavior_binding_event *event, uint32_t token,
                       struct context_active *active) {
    if (token_is_key(token)) {
        raise_zmk_keycode_state_changed_from_encoded(token, true, event->timestamp);
        if (active != NULL) {
            active->keycode = token;
        } else {
            raise_zmk_keycode_state_changed_from_encoded(token, false, event->timestamp);
        }
        return;
    }
    switch (token_page(token)) {
#if CONTEXT_HAS_KANA
    case CX_PAGE_KANA:
        kana_output_send_kana(event, ZMK_HID_USAGE_ID(token));
        return;
#endif
#if CONTEXT_HAS_KANJI
    case CX_PAGE_KANJI:
        kanji_output_send(event, ZMK_HID_USAGE_ID(token));
        return;
#endif
    default:
        return;
    }
}

/* 規則のキー・自分で出すキーを押している・離している最中（その間に出たものには、位置の規則をかけない） */
static uint8_t emitting;

/* 規則 rule を使う: bindings のキーを押す（repeat なら、直前の文字をもう一度出す）。離すために active に覚える
 * （active が NULL なら、すぐ離す） */
static void fire_rule(const struct context_rule *rule, const struct zmk_behavior_binding_event *event,
                      struct context_active *active) {
    emitting++;
    if (rule->repeat) {
        if (history_len > 0) {
            emit_token(event, history[history_len - 1], active);
        }
    } else {
        const int err = zmk_behavior_invoke_binding(&rule->binding, *event, true);
        if (err < 0) {
            LOG_WRN("Context: failed to press %s (err %d)", rule->binding.behavior_dev, err);
        } else if (active != NULL) {
            active->binding = &rule->binding;
        } else {
            // 覚える置き場所が足りない（たくさん同時に押した）: すぐ離す
            zmk_behavior_invoke_binding(&rule->binding, *event, false);
        }
    }
    emitting--;
}

/* active で押しているものを離して、空ける */
static void release_active(struct context_active *active,
                           const struct zmk_behavior_binding_event *event) {
    // 先に空ける（離す処理の中から、同じ位置のキーが押されても覚えられるように）
    const struct context_active held = *active;
    active->used = false;
    emitting++;
    if (held.binding != NULL) {
        const int err = zmk_behavior_invoke_binding(held.binding, *event, false);
        if (err < 0) {
            LOG_WRN("Context: failed to release %s (err %d)", held.binding->behavior_dev, err);
        }
    } else if (held.keycode != 0) {
        raise_zmk_keycode_state_changed_from_encoded(held.keycode, false, event->timestamp);
    }
    emitting--;
}

static int on_context_binding_pressed(struct zmk_behavior_binding *binding,
                                      struct zmk_behavior_binding_event event) {
    const uint32_t key = binding->param1;

#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_KANA)
    // 同時押しの判定で預かっているかなを、先に決めて履歴に入れる
    kanji_chord_flush();
#endif

    struct context_active *active = find_active(event.position);
    if (active != NULL) {
        // 離す前にもう一度押された（ふつうは起きない）: 押し重ねない
        return ZMK_BEHAVIOR_OPAQUE;
    }
    active = alloc_active(event.position);

    const struct context_rule *rule = find_rule(false, key, event.timestamp);
    if (rule == NULL) {
        emitting++;
        emit_token(&event, key, active);
        emitting--;
    } else {
        fire_rule(rule, &event, active);
    }
    return ZMK_BEHAVIOR_OPAQUE;
}

static int on_context_binding_released(struct zmk_behavior_binding *binding,
                                       struct zmk_behavior_binding_event event) {
    struct context_active *active = find_active(event.position);
    if (active != NULL && !active->replaced) {
        release_active(active, &event);
    }
    return ZMK_BEHAVIOR_OPAQUE;
}

/* ---- 位置の規則: キーが文字を出すところで差し替える ---- */

/* Ctrl・Alt・Win がかかっている（ショートカット）: 位置の規則はかけない */
static bool shortcut_mods(uint8_t mods) { return (mods & ~SHIFT_MODS) != 0; }

/* 位置 position のキーが、これから文字を出す。位置の規則が当てはまれば、その規則と、覚える置き場所を返す */
static const struct context_rule *position_rule(uint32_t position, int64_t timestamp,
                                                struct context_active **active) {
    if (emitting > 0 || position >= ZMK_KEYMAP_LEN || !position_has_rules(position)) {
        return NULL;
    }
#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_KANA)
    // 同時押しの判定で預かっているかなを、先に決めて履歴に入れる
    kanji_chord_flush();
#endif
    if (find_active(position) != NULL) {
        // この位置のキーは、もう差し替えてある（規則のキーが後から出すものには、もう一度かけない）
        return NULL;
    }
    const struct context_rule *rule = find_rule(true, position, timestamp);
    if (rule == NULL) {
        return NULL;
    }
    *active = alloc_active(position);
    if (*active == NULL) {
        // 覚える置き場所が足りない: 差し替えない（離すところがわからなくなるので）
        return NULL;
    }
    (*active)->replaced = true;
    return rule;
}

bool context_position_pressed(const struct zmk_behavior_binding_event *event) {
    if (!has_position_rules || shortcut_mods(alt_code_explicit_mods() & ~mod_mask_input())) {
        return false;
    }
    struct context_active *active = NULL;
    const struct context_rule *rule = position_rule(event->position, event->timestamp, &active);
    if (rule == NULL) {
        return false;
    }
    fire_rule(rule, event, active);
    return true;
}

void context_position_released(const struct zmk_behavior_binding_event *event) {
    struct context_active *active = find_active(event->position);
    if (active != NULL && active->replaced && !active->swallowed_key) {
        release_active(active, event);
    }
}

/* ---- キーコードが、キーマップのキー（位置 position、押した時刻 timestamp）から出たかの見分け ----
 * キーコードの出どころは時刻で引く（key_origin.c）が、成立したコンボの出すキーコードは、最初に押したコンボの
 * キーの時刻を持つので、それだけでは、その位置のキーが出したものと見分けられない。次の 3 つを覚えておいて見分ける:
 * - キー位置ごとの、最後に押された時刻と、最後に押されたキー位置（キー位置の出来事を、コンボ・hold-tap より前で見る）
 * - キーマップが処理し終えた「押す」（キーマップより後ろの listener（keymap_tail.c）から知らせてもらう）
 * - コンボのキー位置の組と、時間（keymap の zmk,combos）
 * コンボは、キーが全部そろった時点のほか、時間切れ・キーを離した時点・ほかのキーを押した時点でも成立する
 * （もっとキーの多いコンボの候補が残っていたとき）ので、「今押しているか」ではなく、「コンボの残りのキーが、
 * 最初のキーを押してから時間内に押されたか」で見る（そろっていれば、ZMK はそのコンボを成立させ、最初のキーを
 * キーマップに通さない。コンボが働かないレイヤー・直前の入力からの間隔のときは、キーは預けられずにすぐ
 * キーマップに届くので、ここまで来ない）。 */

struct context_press {
    int64_t timestamp;
    uint32_t position;
};

/* 最後に押されたキー位置（まだ何も押されていなければ timestamp は 0） */
static struct context_press raw_last;
/* キー位置ごとの、最後に押された時刻（まだ押されていなければ 0） */
static int64_t raw_pressed_ts[ZMK_KEYMAP_LEN];

/* キーマップが処理し終えた「押す」（新しいものから RESOLVED_LEN 個） */
#define RESOLVED_LEN 16
static struct context_press resolved[RESOLVED_LEN];
static size_t resolved_count;
static size_t resolved_next;

void context_position_resolved(uint32_t position, int64_t timestamp) {
    if (!has_position_rules) {
        return;
    }
    resolved[resolved_next] = (struct context_press){.timestamp = timestamp, .position = position};
    resolved_next = (resolved_next + 1) % RESOLVED_LEN;
    if (resolved_count < RESOLVED_LEN) {
        resolved_count++;
    }
}

static bool was_resolved(uint32_t position, int64_t timestamp) {
    for (size_t i = 0; i < resolved_count; i++) {
        if (resolved[i].position == position && resolved[i].timestamp == timestamp) {
            return true;
        }
    }
    return false;
}

struct context_combo {
    const uint8_t *positions;
    uint8_t len;
    /* キーを全部押すまでの時間（timeout-ms） */
    uint16_t timeout_ms;
};

#if DT_HAS_COMPAT_STATUS_OKAY(zmk_combos)
#define COMBO_POSITIONS_NAME(node) _CONCAT(context_combo_positions_, DT_DEP_ORD(node))
#define COMBO_POSITIONS_DEFINE(node)                                                               \
    static const uint8_t COMBO_POSITIONS_NAME(node)[] = DT_PROP(node, key_positions);
#define COMBO_ENTRY(node)                                                                          \
    {.positions = COMBO_POSITIONS_NAME(node),                                                      \
     .len = DT_PROP_LEN(node, key_positions),                                                      \
     .timeout_ms = DT_PROP(node, timeout_ms)},
DT_FOREACH_CHILD(DT_INST(0, zmk_combos), COMBO_POSITIONS_DEFINE)
/* 最後のコンマまで含める（コンボが 0 個でも配列を作れるように、使わない 1 行を足す） */
static const struct context_combo combos[] = {DT_FOREACH_CHILD(DT_INST(0, zmk_combos), COMBO_ENTRY){0}};
#else
static const struct context_combo combos[] = {{0}};
#endif

/* 時刻 timestamp に押した位置 first を最初のキーにして、キーがそろったコンボがあるか
 * （first の入っているコンボで、残りのキーが全部、timestamp 以降・時間内に押された） */
static bool combo_completed_from(uint32_t first, int64_t timestamp) {
    for (size_t i = 0; i < ARRAY_SIZE(combos); i++) {
        const struct context_combo *combo = &combos[i];
        bool has_first = false;
        bool others_pressed = combo->len > 1;
        for (size_t k = 0; k < combo->len; k++) {
            const uint32_t position = combo->positions[k];
            if (position == first) {
                has_first = true;
                continue;
            }
            const int64_t pressed = position < ZMK_KEYMAP_LEN ? raw_pressed_ts[position] : 0;
            others_pressed &= pressed >= timestamp && pressed - timestamp <= combo->timeout_ms;
        }
        if (has_first && others_pressed) {
            return true;
        }
    }
    return false;
}

/* 時刻 timestamp に押した位置 position のキーコードが、今届いた。キーマップのキーが出したものか
 * （成立したコンボが出したものではないか） */
static bool keycode_from_keymap(uint32_t position, int64_t timestamp) {
    if (was_resolved(position, timestamp)) {
        // キーマップがこのキーを処理し終えた後に出た（hold-tap が後から出すタップなど）
        return true;
    }
    if (raw_last.position == position && raw_last.timestamp == timestamp) {
        // 今押されたキーを、キーマップが処理している最中（預けられていない）
        return true;
    }
    // このキーは預けられていた。コンボのキーがそろっていたなら、コンボが成立して出したもの。そうでなければ、
    // コンボにならずに通し直されて、キーマップが処理している最中
    return !combo_completed_from(position, timestamp);
}

static const struct behavior_driver_api behavior_context_driver_api = {
    .binding_pressed = on_context_binding_pressed,
    .binding_released = on_context_binding_released,
};

/* ---- 履歴を取る listener ---- */

/* 接続先が変わった: 履歴を空にする。通知は別のスレッドから届くことがあるので、ワークで行う */
static void reset_work_handler(struct k_work *work) { context_reset(); }

static K_WORK_DEFINE(reset_work, reset_work_handler);

static int context_listener(const zmk_event_t *eh) {
    const struct zmk_position_state_changed *pos = as_zmk_position_state_changed(eh);
    if (pos != NULL) {
        // 押しているキー位置と、最後に押されたキー位置を覚える（keycode_from_keymap）。見るだけで、預からない
        if (has_position_rules && pos->position < ZMK_KEYMAP_LEN) {
            if (pos->state) {
                raw_pressed_ts[pos->position] = pos->timestamp;
                raw_last =
                    (struct context_press){.timestamp = pos->timestamp, .position = pos->position};
            } else {
                // 位置の規則でキーコードを通さなかったキーを離した: 離した時刻を覚える（「離す」のキーコードと突き合わせる）
                struct context_active *active = find_active(pos->position);
                if (active != NULL && active->swallowed_key) {
                    active->released_ts = pos->timestamp;
                }
            }
        }
        return ZMK_EV_EVENT_BUBBLE;
    }
    const struct zmk_keycode_state_changed *kc = as_zmk_keycode_state_changed(eh);
    if (kc != NULL) {
        if (!kc->state) {
            // 位置の規則で通さなかったキーコードの「離す」: 通さずに、規則のキーを離す。規則のキーが自分で出した
            // 「離す」（emitting の間）は見ない。同じキーコードを出すほかのキーの「離す」と取り違えないよう、時刻でも
            // 突き合わせる（そのキー位置を押した時刻か、離した時刻）
            for (size_t i = 0; emitting == 0 && i < ARRAY_SIZE(actives); i++) {
                struct context_active *active = &actives[i];
                if (active->used && active->swallowed_key &&
                    active->swallowed_page == kc->usage_page && active->swallowed_id == kc->keycode &&
                    (kc->timestamp == active->pressed_ts ||
                     (active->released_ts != 0 && kc->timestamp == active->released_ts))) {
                    const struct zmk_behavior_binding_event event = {
                        .position = active->position,
                        .layer = zmk_keymap_highest_layer_active(),
                        .timestamp = kc->timestamp,
                    };
                    release_active(active, &event);
                    return ZMK_EV_EVENT_HANDLED;
                }
            }
            return ZMK_EV_EVENT_BUBBLE;
        }
#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_KANA)
        if (kana_output_sending()) {
            // かな・漢字・打鍵の列・IME オン／オフの打鍵: 送る側が履歴に知らせてある
            return ZMK_EV_EVENT_BUBBLE;
        }
#endif
        if (alt_code_is_own_event(kc)) {
            // Alt コードが自分で送るキー（ふつうはここには届かない。届くビルドのために見分ける）
            return ZMK_EV_EVENT_BUBBLE;
        }
        // この listener は ZMK 本体の HID への反映より前に呼ばれるので、押している修飾キーは、このキーより前に
        // 押されたもの（Alt コードが預かっている分も入れる。このキーも、その後ろに預けられる）。このキーにかかる
        // 隠す設定の分（&morph が 2 つ目のキーを出している間の Shift など）は、PC に届かないので除く
        const uint8_t mods = kc->implicit_modifiers | (alt_code_explicit_mods() & ~mod_mask_input());
        // 位置の規則: このキーコードを出したキー位置の規則が当てはまれば、通さずに、規則のキーを押す
        // （修飾キーそのもの・ショートカット・規則のキーが出したものには、かけない）
        if (has_position_rules && emitting == 0 && !shortcut_mods(mods) &&
            !is_mod(kc->usage_page, kc->keycode)) {
            uint32_t positions[KEY_ORIGIN_MAX];
            struct context_active *active = NULL;
            if (key_origin_positions(kc->timestamp, positions) == 1 &&
                positions[0] < ZMK_KEYMAP_LEN && position_has_rules(positions[0]) &&
                keycode_from_keymap(positions[0], kc->timestamp)) {
                const struct context_rule *rule =
                    position_rule(positions[0], kc->timestamp, &active);
                if (rule != NULL) {
                    active->swallowed_key = true;
                    active->swallowed_page = kc->usage_page;
                    active->swallowed_id = kc->keycode;
                    active->pressed_ts = kc->timestamp;
                    const struct zmk_behavior_binding_event event = {
                        .position = positions[0],
                        .layer = zmk_keymap_highest_layer_active(),
                        .timestamp = kc->timestamp,
                    };
                    fire_rule(rule, &event, active);
                    return ZMK_EV_EVENT_HANDLED;
                }
            }
        }
        record_key(kc->usage_page, kc->keycode, mods, kc->timestamp);
        return ZMK_EV_EVENT_BUBBLE;
    }
    if (as_zmk_endpoint_changed(eh) != NULL) {
        k_work_submit(&reset_work);
    }
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(behavior_context, context_listener);
ZMK_SUBSCRIPTION(behavior_context, zmk_position_state_changed);
ZMK_SUBSCRIPTION(behavior_context, zmk_keycode_state_changed);
ZMK_SUBSCRIPTION(behavior_context, zmk_endpoint_changed);

/* クリック: カーソルが動いたかもしれないので、履歴を空にする。ZMK v0.3.0 のマウスのボタン（&mkp。
 * zmk,behavior-mouse-key-press）は、ボタンを入力の出来事（INPUT_EV_KEY）として自分のデバイスから出すので、それを
 * 受け取る（トラックパッドのタップも、キー位置を通って &mkp になる）。入力のスレッドで呼ばれることがあるので、ワークで行う */
static inline void context_click(struct input_event *evt) {
    if (evt->type == INPUT_EV_KEY && evt->value != 0) {
        k_work_submit(&reset_work);
    }
}

/* 受け取る関数は、デバイスごとに分ける（INPUT_CALLBACK_DEFINE は、関数の名前をそのまま貼り合わせて登録を作るので、
 * 名前は、先に 1 つの語にしてから渡す） */
#define CONTEXT_CLICK_DEFINE(node, name)                                                               static void name(struct input_event *evt) { context_click(evt); }                                  INPUT_CALLBACK_DEFINE(DEVICE_DT_GET(node), name);
#define CONTEXT_CLICK_CB(node)                                                                         CONTEXT_CLICK_DEFINE(node, _CONCAT(context_click_cb_, DT_DEP_ORD(node)))

DT_FOREACH_STATUS_OKAY(zmk_behavior_mouse_key_press, CONTEXT_CLICK_CB)

#define CONTEXT_INST(n)                                                                            \
    BEHAVIOR_DT_INST_DEFINE(n, NULL, NULL, NULL, NULL, POST_KERNEL,                                \
                            CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, &behavior_context_driver_api);

DT_INST_FOREACH_STATUS_OKAY(CONTEXT_INST)
