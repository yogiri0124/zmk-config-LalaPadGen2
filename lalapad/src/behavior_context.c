/*
 * 直前の文字で出すものが変わるキー（zmk,behavior-context、引数 1 つ: このキーの名前）と、直前に出した文字の履歴。
 * 何のあとで何を出すかは、keymap のルートの規則の表（zmk,context-rules）に書く（キーごとには定義しない）:
 *   context_rules {
 *       compatible = "zmk,context-rules";
 *       r1 { key = <CX(0)>; after = <A>;            bindings = <&kp O>; };
 *       r2 { key = <CX(0)>; after = <T H>;          bindings = <&kp E>; };       // 長い並びが優先
 *       r3 { key = <F>;     after = <J>;            bindings = <&kp U>; within-ms = <150>; };
 *       r4 { key = <CX(1)>; after = <CX_KANA(KN_KA)>; bindings = <&kana_key KN_NN>; };
 *       r5 { key = <CX(0)>; repeat; };                                           // ほかに当たらなければ、直前をもう一度
 *       r6 { key = <CX(0)>; layers = <2 3>; after = <A>; bindings = <&kp I>; };  // レイヤー 2 か 3 が有効な間は、こちら
 *   };
 * キーは &ctx CX(0)・&ctx F・&ctx CX(1) のように置く（書き方は dt-bindings/lalapad/ctx.h）。
 *
 * 押したとき:
 * 1. 同じ key の規則のうち、after が履歴の終わりと一致する（within-ms があれば、直前の文字からその時間以内の、
 *    idle-ms があれば、最後のキー入力からその時間以上あいた）ものを探す（after のない規則は、いつでも当てはまる）。
 *    layers のある規則は、書いたレイヤーのどれかが有効なときだけ使う（リーダーキーの並びと同じ決まり）。
 *    いくつも当てはまるときは、layers に書いた有効なレイヤーがいちばん上のもの（layers のない規則は、いちばん下）。
 *    同じなら after がいちばん長いもの。それも同じなら、先に書いたもの。
 * 2. 見つかれば、その bindings のキーを押す（離したら離す）。repeat の規則なら、直前の文字をもう一度出す。
 * 3. 見つからなければ、引数の文字をそのまま出す（&ctx F なら F、&ctx CX_KANA(KN_KA) なら「か」。CX(n) なら何も出さない）。
 * 出したものは、ほかのキーと同じく履歴に入る（T H のあとに E を出したら、履歴は T H E）。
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
#include <zmk/keymap.h>
#if IS_ENABLED(CONFIG_ZMK_POINTING)
#endif

#include <dt-bindings/zmk/hid_usage_pages.h>
#include <dt-bindings/zmk/keys.h>
#include <dt-bindings/zmk/modifiers.h>

#include <dt-bindings/lalapad/ctx.h>

#include "alt_code.h"
#include "context.h"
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
    uint32_t key;
    /* 直前に出した文字の並び（古い順）。after_len が 0 なら、いつでも当てはまる */
    const uint32_t *after;
    uint8_t after_len;
    /* 使うレイヤー（どれかが有効なときだけ使う。layers_len が 0 なら、いつでも） */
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
#define RULE_AFTER_NAME(node) _CONCAT(context_rule_after_, DT_DEP_ORD(node))
#define RULE_HAS_LAYERS(node) DT_NODE_HAS_PROP(node, layers)
#define RULE_LAYERS_NAME(node) _CONCAT(context_rule_layers_, DT_DEP_ORD(node))
#define RULE_LAYER_OK(node, prop, i) &&(DT_PROP_BY_IDX(node, prop, i) < ZMK_KEYMAP_LAYERS_LEN)

#define RULE_CHECK(node)                                                                           \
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
    COND_CODE_1(RULE_HAS_LAYERS(node),                                                             \
                (static const uint8_t RULE_LAYERS_NAME(node)[] = DT_PROP(node, layers);), ())

/* 最後のコンマまで含める（表の終わりに、使わない 1 行を足して、規則が 0 個でも配列を作れるようにする） */
#define RULE_ENTRY(node)                                                                           \
    {                                                                                              \
        .key = DT_PROP(node, key),                                                                 \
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

static bool rule_matches(const struct context_rule *rule, int64_t timestamp) {
    if (rule->after_len > history_len) {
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

/* 規則を今のレイヤーで使えるなら、優先の度合い（1 以上。layers のうち有効ないちばん上のレイヤー + 2。layers の
 * ない規則は 1）。使えなければ 0 */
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

/* key のキーを押したときに使う規則（なければ NULL）。当てはまる規則のうち、レイヤーの優先の度合いがいちばん
 * 高いもの。同じなら after がいちばん長いもの。それも同じなら、先に書いたもの */
static const struct context_rule *find_rule(uint32_t key, int64_t timestamp) {
    const struct context_rule *best = NULL;
    uint32_t best_rank = 0;
    for (size_t i = 0; i < RULE_COUNT; i++) {
        const struct context_rule *rule = &rules[i];
        if (rule->key != key) {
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

/* 押している &ctx のキー（離したときに、押したものを離す）。同時に押しておける数 */
#define ACTIVE_MAX 8

struct context_active {
    bool used;
    uint32_t position;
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

    const struct context_rule *rule = find_rule(key, event.timestamp);
    if (rule == NULL) {
        emit_token(&event, key, active);
    } else if (rule->repeat) {
        if (history_len > 0) {
            emit_token(&event, history[history_len - 1], active);
        }
    } else {
        const int err = zmk_behavior_invoke_binding(&rule->binding, event, true);
        if (err < 0) {
            LOG_WRN("Context: failed to press %s (err %d)", rule->binding.behavior_dev, err);
        } else if (active != NULL) {
            active->binding = &rule->binding;
        } else {
            // 覚える置き場所が足りない（&ctx をたくさん同時に押した）: すぐ離す
            zmk_behavior_invoke_binding(&rule->binding, event, false);
        }
    }
    return ZMK_BEHAVIOR_OPAQUE;
}

static int on_context_binding_released(struct zmk_behavior_binding *binding,
                                       struct zmk_behavior_binding_event event) {
    struct context_active *active = find_active(event.position);
    if (active == NULL) {
        return ZMK_BEHAVIOR_OPAQUE;
    }
    // 先に空ける（離す処理の中から、同じ位置のキーが押されても覚えられるように）
    const struct context_active held = *active;
    active->used = false;
    if (held.binding != NULL) {
        const int err = zmk_behavior_invoke_binding(held.binding, event, false);
        if (err < 0) {
            LOG_WRN("Context: failed to release %s (err %d)", held.binding->behavior_dev, err);
        }
    } else if (held.keycode != 0) {
        raise_zmk_keycode_state_changed_from_encoded(held.keycode, false, event.timestamp);
    }
    return ZMK_BEHAVIOR_OPAQUE;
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
    const struct zmk_keycode_state_changed *kc = as_zmk_keycode_state_changed(eh);
    if (kc != NULL) {
        if (!kc->state) {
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
        record_key(kc->usage_page, kc->keycode,
                   kc->implicit_modifiers | (alt_code_explicit_mods() & ~mod_mask_input()),
                   kc->timestamp);
        return ZMK_EV_EVENT_BUBBLE;
    }
    if (as_zmk_endpoint_changed(eh) != NULL) {
        k_work_submit(&reset_work);
    }
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(behavior_context, context_listener);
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
