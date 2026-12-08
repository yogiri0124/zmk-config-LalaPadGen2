/*
 * 文を送る behavior（zmk,behavior-text、引数 1 つ: 文の表 zmk,texts の番号）。
 *
 * 文は、送るものの並び（steps。dt-bindings/lalapad/text.h）: キー（修飾キーつきも）、Alt コードの文字（TX_ALT）、
 * かな（TX_KANA）、漢字（TX_KANJI）、くり返し（TX_REP）、待ち（TX_WAIT）。長さは引数に縛られない（表に書くため）。
 *
 * 送り方:
 * - キー・かな・漢字は、かなと同じ送信の列（kana_output）に並べる。押したその場で並べるので、先に打ったかなを
 *   追い越さず、後から打ったかなにも追い越されない。送る間は、押している Shift・Ctrl を隠す（&seq と同じ）。
 * - Alt コードの文字は、Alt コードのキー（&alt）と同じ仕組み（alt_code_send）に渡す。続いた TX_ALT は ALT_CHUNK 個ずつ
 *   まとめる（IME オフ・オンを 1 文字ごとに送らないように）。
 * - 並べるのは「区切り」まで。区切りは、Alt コードの文字のかたまりの後、待ち（TX_WAIT）、キーが KEY_CHUNK 個を
 *   超えたところ。区切りでは、そこまでが送り終わるのを待ってから、続きを並べる（送信の列の目印
 *   kana_output_add_text_marker が処理され、Alt コードの送信が終わるまで）。
 *   制約: 区切りの後の分は、待っている間に打ったキー・かなより後になる（区切りのない文は、押したその場で全部並ぶ）。
 * - かな配列モードの解除処理中に押されたら、送らずに捨てる。押した後に解除が始まったとき（待っている間に解除処理が
 *   終わっていても。待っている文も）・接続先が変わったときは、残りを送らない。送信の列が満杯などで並べられなかったときも、残りを送らない（順番を守る）。
 * - 送っている途中に押した &text は、MAX_PENDING 個まで後ろに並べ、順に送る。どの文も、押したときの接続先に送る
 *   （始めるまでに接続先が変わっていたら、送らない）。
 * - キーは、直前の文字の履歴（&ctx）に、ふつうのキーと同じ決まりで入れる（かな・漢字は送る側が入れる。
 *   Alt コードの文字は履歴を空にする）。並べられなかったときは、履歴を空にする（kana_output_send_recorded）。
 * - かな・漢字は、かな配列モードでないときは、その 1 文字だけ飛ばす（&kana_key・&kanji_key と同じ）。
 *
 * 状態はシステムワークキューで触る（behavior のコールバック、ワーク、送信の列の目印の処理）。
 */

#define DT_DRV_COMPAT zmk_behavior_text

#include <string.h>
#include <zephyr/device.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <drivers/behavior.h>

#include <zmk/behavior.h>
#include <zmk/endpoints.h>

#include <dt-bindings/zmk/hid_usage_pages.h>
#include <dt-bindings/zmk/keys.h>

#include <dt-bindings/lalapad/text.h>

#include "alt_code.h"
#include "kana_output.h"
#include "kanji_output.h"

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

#define TEXTS_NODE DT_COMPAT_GET_ANY_STATUS_OKAY(zmk_texts)

#if !DT_NODE_EXISTS(TEXTS_NODE)
#error "zmk,behavior-text needs a zmk,texts node in the keymap"
#endif

/* かな・漢字のキーの定義があるビルドか（なければ、送る関数もないので、TX_KANA・TX_KANJI は飛ばす） */
#define TEXT_HAS_KANA DT_HAS_COMPAT_STATUS_OKAY(zmk_behavior_kana)
#define TEXT_HAS_KANJI DT_HAS_COMPAT_STATUS_OKAY(zmk_behavior_kanji)

/* 文 1 つの steps の数の上限 */
#define MAX_STEPS 200
/* 一度に並べるキーの数（かな・漢字は KANA_COST 個ぶんと数える）。これを超えたら区切る */
#define KEY_CHUNK 48
#define KANA_COST 3
/* まとめて Alt コードに渡す文字の数（alt_code_send の上限） */
#define ALT_CHUNK ALT_CODE_SEND_MAX
/* 送っている途中に押された分を待たせておける数 */
#define MAX_PENDING 4
/* 目印を並べ直す・Alt コードの送信が終わるのを見に行く間隔 */
#define POLL_MS 10

struct text {
    const uint32_t *steps;
    uint16_t len;
    bool ime;
};

#define TEXT_STEPS_NAME(node) _CONCAT(text_steps_, DT_DEP_ORD(node))

#define TEXT_CHECK(node)                                                                           \
    BUILD_ASSERT(DT_PROP_LEN(node, steps) >= 1 && DT_PROP_LEN(node, steps) <= MAX_STEPS,           \
                 "text: steps must have 1 to 200 entries");

#define TEXT_STEPS_DEFINE(node) static const uint32_t TEXT_STEPS_NAME(node)[] = DT_PROP(node, steps);

/* 最後のコンマまで含める（表の終わりに、使わない 1 行を足して、文が 0 個でも配列を作れるようにする） */
#define TEXT_ENTRY(node)                                                                           \
    {                                                                                              \
        .steps = TEXT_STEPS_NAME(node),                                                            \
        .len = DT_PROP_LEN(node, steps),                                                           \
        .ime = DT_PROP(node, ime),                                                                 \
    },

DT_FOREACH_CHILD(TEXTS_NODE, TEXT_CHECK)
DT_FOREACH_CHILD(TEXTS_NODE, TEXT_STEPS_DEFINE)

static const struct text texts[] = {DT_FOREACH_CHILD(TEXTS_NODE, TEXT_ENTRY){0}};

#define TEXT_COUNT (ARRAY_SIZE(texts) - 1)

/* TX_ALT の文字を送るのに使う Alt コードのキーの定義（なければ NULL） */
static const struct device *const alt_dev =
    COND_CODE_1(DT_NODE_HAS_PROP(TEXTS_NODE, alt_code),
                (DEVICE_DT_GET(DT_PHANDLE(TEXTS_NODE, alt_code))), (NULL));

#define TOKEN_PAGE(token) (((token) >> 16) & 0xFF)
#define TOKEN_ARG(token) ((token)&0xFFFF)
#define TOKEN_MODS(token) ((token) >> 24)

enum run_state {
    /* 続きを並べてよい */
    RUN_READY,
    /* 区切りの目印を並べられなかった（並べ直す） */
    RUN_NEED_MARKER,
    /* 区切りの目印が処理されるのを待っている */
    RUN_AWAIT_MARKER,
};

/* 押された文 1 つ（押したときの出来事・接続先・かな配列モードの解除を始めた回数） */
struct text_job {
    const struct text *text;
    struct zmk_behavior_binding_event event;
    struct zmk_endpoint_instance endpoint;
    uint32_t exit_count;
};

static bool running;
static enum run_state state;
/* いま送っている文 */
static struct text_job job;
/* 次に送る steps の位置と、その 1 つをあと何回送るか（0 なら、まだ数えていない＝1 回） */
static uint16_t idx;
static uint16_t rep_left;
/* IME オンつきの文で、IME オンをもう送ったか */
static bool ime_done;

static struct text_job pending[MAX_PENDING];
static size_t pending_count;

static void run_work_cb(struct k_work *work);
static K_WORK_DELAYABLE_DEFINE(run_work, run_work_cb);

/* 次に送るもの（なければ false）。くり返し（TX_REP）は、ここで数に直す */
static bool peek(uint32_t *token) {
    while (idx < job.text->len) {
        const uint32_t t = job.text->steps[idx];
        if (TOKEN_PAGE(t) == TX_PAGE_REP && TOKEN_MODS(t) == 0) {
            // 次の 1 つをくり返す（続けて書いた TX_REP は、後のものを使う。最後に書いた TX_REP は何もしない）
            rep_left = MAX(t & 0xFF, 1);
            idx++;
            continue;
        }
        *token = t;
        return true;
    }
    return false;
}

static void advance(void) {
    if (rep_left > 1) {
        rep_left--;
        return;
    }
    rep_left = 0;
    idx++;
}

static bool is_alt(uint32_t token) { return TOKEN_PAGE(token) == TX_PAGE_ALT && TOKEN_MODS(token) == 0; }
static bool is_wait(uint32_t token) {
    return TOKEN_PAGE(token) == TX_PAGE_WAIT && TOKEN_MODS(token) == 0;
}
static bool is_kana(uint32_t token) {
    return TOKEN_PAGE(token) == CX_PAGE_KANA && TOKEN_MODS(token) == 0;
}
static bool is_kanji(uint32_t token) {
    return TOKEN_PAGE(token) == CX_PAGE_KANJI && TOKEN_MODS(token) == 0;
}
static bool is_key(uint32_t token) {
    return (TOKEN_PAGE(token) == HID_USAGE_KEY || TOKEN_PAGE(token) == HID_USAGE_CONSUMER) &&
           TOKEN_ARG(token) != 0;
}

static void run(void);

/* 今の文を終える（残りは送らない）。待っている文があれば、次を始める（始めた文がその場で終われば、その次も） */
static void finish(void) {
    running = false;
    k_work_cancel_delayable(&run_work);
    if (pending_count == 0) {
        return;
    }
    job = pending[0];
    pending_count--;
    memmove(&pending[0], &pending[1], pending_count * sizeof(pending[0]));
    running = true;
    state = RUN_READY;
    idx = 0;
    rep_left = 0;
    ime_done = false;
    // 最初の区切りまでは、その場で並べる（後から打ったキー・かなに追い越されないように）
    run();
}

/* たまったキーを、送信の列に並べる。並べられなければ false */
static bool flush_keys(const uint32_t *keys, size_t *keys_len) {
    if (*keys_len == 0) {
        return true;
    }
    enum kana_ime ime = KANA_IME_NONE;
    if (kana_input_enabled()) {
        ime = KANA_IME_RESYNC;
    } else if (job.text->ime && !ime_done) {
        ime = KANA_IME_ALWAYS;
    }
    ime_done = true;
    // キーは、直前の文字の履歴（&ctx）に、ふつうのキーと同じ決まりで入れる（送れたときだけ）
    const int ret = kana_output_send_recorded(&job.event, keys, *keys_len, ime, 0);
    *keys_len = 0;
    if (ret < 0) {
        LOG_WRN("Text: behavior queue busy/full (err %d), dropped the rest", ret);
        return false;
    }
    return true;
}

/* かな・漢字 1 文字を、それぞれの送り方で並べる。false なら、並べられなかった（残りを送らない）。
 * かな配列モードでないとき・知らない番号・その定義がないビルドでは、その 1 文字だけ飛ばす（何も送っていないので、
 * 順番は崩れない） */
static bool send_char(uint32_t token) {
    int ret = -ENOTSUP;
#if TEXT_HAS_KANA
    if (is_kana(token)) {
        ret = kana_output_send_kana(&job.event, TOKEN_ARG(token));
    }
#endif
#if TEXT_HAS_KANJI
    if (is_kanji(token)) {
        ret = kanji_output_send(&job.event, TOKEN_ARG(token));
    }
#endif
    if (ret == -EINVAL || ret == -EPERM || ret == -ENOTSUP) {
        LOG_DBG("Text: skipped step 0x%08x (err %d)", token, ret);
        return true;
    }
    if (ret < 0) {
        LOG_WRN("Text: behavior queue busy/full (err %d), dropped the rest", ret);
        return false;
    }
    return true;
}

/* 区切りの目印を並べる（処理されたら、続きを並べる） */
static void add_marker(void) {
    state = RUN_AWAIT_MARKER;
    // 並べたその場で処理されることがある（text_on_marker が、state を RUN_READY に戻してワークを予約する）
    if (kana_output_add_text_marker(&job.event) < 0) {
        state = RUN_NEED_MARKER;
        k_work_schedule(&run_work, K_MSEC(POLL_MS));
    }
}

/* 続きを、次の区切りまで並べる */
static void run(void) {
    if (!running) {
        return;
    }
    if (state == RUN_AWAIT_MARKER) {
        return;
    }
    if (state == RUN_NEED_MARKER) {
        add_marker();
        return;
    }
    if (!alt_code_is_idle()) {
        // Alt コードの送信が終わるのを待つ（送っている間に並べたキーは、預けられて、隠さずに後から通されるため）
        k_work_schedule(&run_work, K_MSEC(POLL_MS));
        return;
    }
    // 押した後に、かな配列モードの解除が始まった（待っている間に解除処理が終わっていても）か、接続先が変わった
    if (kana_mode_exit_count() != job.exit_count ||
        !zmk_endpoint_instance_eq(zmk_endpoints_selected(), job.endpoint)) {
        LOG_DBG("Text: kana mode exited or endpoint changed, dropped the rest");
        finish();
        return;
    }

    uint32_t token;
    if (!peek(&token)) {
        finish();
        return;
    }

    if (is_wait(token)) {
        // ここまでは送り終えている（区切りの後か、文の頭）
        advance();
        k_work_schedule(&run_work, K_MSEC(MAX(TOKEN_ARG(token), 1)));
        return;
    }

    if (is_alt(token)) {
        uint32_t codes[ALT_CHUNK];
        size_t codes_len = 0;
        while (codes_len < ALT_CHUNK && peek(&token) && is_alt(token)) {
            if (TOKEN_ARG(token) != 0) {
                codes[codes_len++] = TOKEN_ARG(token);
            }
            advance();
        }
        if (codes_len > 0) {
            if (alt_dev == NULL) {
                LOG_WRN("Text: no alt-code in the texts node, skipped Alt-code characters");
            } else if (alt_code_send(alt_dev, &job.event, codes, codes_len, 0) < 0) {
                LOG_WRN("Text: could not send Alt-code characters, dropped the rest");
                finish();
                return;
            }
        }
        add_marker();
        return;
    }

    // キー・かな・漢字: 次の区切りまで並べる
    uint32_t keys[KEY_CHUNK];
    size_t keys_len = 0;
    size_t cost = 0;
    while (cost < KEY_CHUNK && peek(&token) && !is_alt(token) && !is_wait(token)) {
        if (is_kana(token) || is_kanji(token)) {
            // かな・漢字は、それぞれの送り方で並べる（先に、たまったキーを並べる）
            if (!flush_keys(keys, &keys_len) || !send_char(token)) {
                finish();
                return;
            }
            cost += KANA_COST;
        } else if (is_key(token)) {
            keys[keys_len++] = token;
            cost++;
        } else {
            LOG_WRN("Text: unknown step 0x%08x", token);
        }
        advance();
    }
    if (!flush_keys(keys, &keys_len)) {
        finish();
        return;
    }
    if (!peek(&token)) {
        // 最後まで並べた（送り終わるのは待たない。次の文も、この後ろに並ぶ）
        finish();
        return;
    }
    add_marker();
}

static void run_work_cb(struct k_work *work) {
    ARG_UNUSED(work);
    run();
}

/* 区切りの目印が処理された（そこまでに並べた送信が終わった）。behavior queue の処理の中で呼ばれるので、
 * ここでは並べない（ワークで続ける） */
static void text_on_marker(void) {
    if (running && state == RUN_AWAIT_MARKER) {
        state = RUN_READY;
        k_work_schedule(&run_work, K_NO_WAIT);
    }
}

static int on_text_binding_pressed(struct zmk_behavior_binding *binding,
                                   struct zmk_behavior_binding_event event) {
    if (binding->param1 >= TEXT_COUNT) {
        LOG_WRN("Text: no text %u", binding->param1);
        return ZMK_BEHAVIOR_OPAQUE;
    }
    if (kana_mode_exiting()) {
        // かな配列モードの解除処理中（IME オフの後に打鍵が出ないよう捨てる）
        LOG_DBG("Kana mode exiting, dropped text");
        return ZMK_BEHAVIOR_OPAQUE;
    }
    if (pending_count >= MAX_PENDING) {
        LOG_WRN("Text: too many pending texts, ignoring");
        return ZMK_BEHAVIOR_OPAQUE;
    }
    // 待ちの列に並べる。送っている文がなければ、すぐに始める（finish が、列の先頭を始める）
    pending[pending_count++] = (struct text_job){
        .text = &texts[binding->param1],
        .event = event,
        .endpoint = zmk_endpoints_selected(),
        .exit_count = kana_mode_exit_count(),
    };
    if (!running) {
        finish();
    }
    return ZMK_BEHAVIOR_OPAQUE;
}

static int on_text_binding_released(struct zmk_behavior_binding *binding,
                                    struct zmk_behavior_binding_event event) {
    return ZMK_BEHAVIOR_OPAQUE;
}

static const struct behavior_driver_api behavior_text_driver_api = {
    .binding_pressed = on_text_binding_pressed,
    .binding_released = on_text_binding_released,
};

/* 目印が処理されたときに呼ぶ関数を登録する（インスタンスごとに呼ばれるが、登録する関数は同じ） */
static int behavior_text_init(const struct device *dev) {
    ARG_UNUSED(dev);
    kana_output_set_text_marker_handler(text_on_marker);
    return 0;
}

#define TEXT_INST(n)                                                                               \
    BEHAVIOR_DT_INST_DEFINE(n, behavior_text_init, NULL, NULL, NULL, POST_KERNEL,                  \
                            CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, &behavior_text_driver_api);

DT_INST_FOREACH_STATUS_OKAY(TEXT_INST)
