/*
 * Windows の Alt コードで文字を送る behavior（zmk,behavior-alt-code、引数 2 つ: 1 文字目と 2 文字目の文字コード）。
 * 送る文字は割り当てのときに引数で選ぶ（&alt 0x8E9E 0 で「時」。文字ごとにキーを定義しない）。
 * 2 文字目が 0 なら 1 文字だけ送る（&alt 0x815C 0x815C で「――」）。1 つ目の引数を ALT_PAIR(…) で包むと、
 * 送り終えた後に ← を 1 回送る（&alt ALT_PAIR(0x8167) 0x8168 で「“”」と打って、カーソルを中に。
 * dt-bindings/lalapad/alt.h。ALT_BACK(回数, …) で回数を選べる）。
 *
 * 引数の各値（文字コードは下 16 ビット）を「Alt を押したまま、テンキーでその10進数を打つ」操作として順に送り、
 * 最後に ← を、1 つ目の引数に入れた回数だけ送る（カッコの間にカーソルを置く用）。
 * IME の状態やローマ字テーブルに関係なく、確定済みの文字として入る（Windows の機能）。
 *
 * commit-ime を付けたインスタンスは、Alt コードの前に IME オフ (LANGUAGE_2)、後に IME オン (LANGUAGE_1) を送る。
 * Alt コードの文字は IME を通らずアプリに直接入るので、確定前の文字（下線付き）があるときに送ると、
 * IME のカーソルが確定前の文字の末尾に残り、続きがその文字の前に入ってしまう。IME オフで確定前の文字を
 * 確定させてから送ることで、これを防ぐ（Mozkey では IME オフで確定される。元になった Mozc・Google 日本語入力と同じ）。
 * IME がオフのときに押した場合も、送り終えた後は IME オンになる。
 *
 * テンキーの数字は Num Lock がオフだと矢印キーなどとして扱われるため、
 * PC から届いている Num Lock の点灯状態（HID インジケーター）を見て、オフのときだけ
 * 前後で Num Lock を押して一時的にオンにし、送り終わったら元に戻す。
 *
 * - Alt（左右どちらか）がすでに押されている間（Alt キーを押したまま、&lock LT_KP LALT などで固定 など）は
 *   送らずに捨てる。ZMK は押した数で修飾キーを数えるので、ここで Alt を離しても PC 側の Alt は離れず、
 *   Alt コードの区切りがつかない（2つ目以降の値が1つ目に続いて打たれ、違う文字になる）ため。
 *   Win（左右どちらか）が押されている間も、送らずに捨てる（Win+Alt+数字などのショートカットになるため。
 *   Win は隠さない: 隠すと PC には Win だけを押して離したように見え、スタートメニューが開くため）。
 * - 送る操作は開始時に一覧（steps）にまとめ、k_work で1つずつ順に送る。behavior queue を
 *   使わないので、キューが満杯で「離す」や Num Lock の復元が抜けることはない。
 * - 押したら、まず behavior queue の末尾に目印を並べ（kana_output_add_marker）、それより前に並んでいた
 *   &kana_key・記号・マクロの送信がすべて終わってから送り始める（先に打ったかなを追い越さない）。
 *   目印を並べられないとき（キューが満杯、または「離す」の再試行中）は、その押下は送らない
 *   （送り始める前なので後始末は要らない。かな・記号も、並べられなければ送らない）。
 *   かな入力のモジュールがないビルドでは、すぐに送り始める。
 * - かな配列モードの解除処理中に押されたら、送らずに捨てる（&kana_key・記号のキーと同じ。commit-ime の
 *   IME オンが、解除の IME オフの後に送られないように）。
 * - 送っている間は、押している Shift・Ctrl（&sk、&lock などの固定を含む）を PC へ送るレポートから隠す
 *   （ZMK の masked modifiers。隠すのは KANA_MASKED_MODS）。Shift を押したままだと Windows はテンキーを
 *   矢印キーなどとして扱い、Ctrl を押したままだと Ctrl+Alt+数字になるため。Alt・Win は隠さない
 *   （自分の Alt は隠せず、押している Alt・Win は上のとおり送らずに捨てる）。
 *   続けて押した Alt コードを続けて送るときは、間で戻さずに隠したままにする（間で戻すと、押したままの
 *   Shift・Ctrl が一瞬 PC に届くため）。間に通す預かった入力があるときだけ、戻してから通す。
 *   預かった入力は、預かったときにその入力にかかっていた隠す設定（かな・記号の打鍵の列、&morph の分。
 *   mod_mask_input）を覚えておき、通すときに、その設定だけを当てる（mod_mask_override。隠す設定も、入力と同じ
 *   順番で当てる）。送っている間に届いたかなの打鍵や、Shift で出すキーが変わる &morph のキーには、通す時点で
 *   押したままの Shift・Ctrl がかからず、隠していなかった入力には、後から押した &morph の設定がかからない。
 * - 送信中に押された分は待ち行列に入れ、前の送信が終わってから順に送る。
 * - 送信中にほかから届いたキー入力（通常のキー、&kana_key やマクロの送信など）は、いったん預かり
 *   （ZMK の zmk_keycode_state_changed を capture する）、送り終えてから届いた順のまま通す。
 *   Alt を押したままの間に通常のキーが PC に届くと Alt+キー（メニュー操作など）になってしまうため。
 *   - 「押す」も「離す」も、届いた順のまま預かって、そのまま通す（押した数を数える修飾キーも崩れない）。
 *   - 次の送信が待っているときは、その送信の目印より前に届いた分だけを先に通してから、次を送り始める
 *     （預かった入力と、続けて押した Alt コードのキーの順番を守る）。次の送信の目印がまだ処理されて
 *     いなければ、預かった分をすべて通し、目印が処理されて送り始めるまでは預からない。
 *   - 例外として、PC 側ですでに押されているキーの「離す」で、同じキーのイベントが待ち行列に
 *     （通している最中のものも含めて）ないものは、預からずにそのまま通す（送信を始める前から押して
 *     いたキーが、押しっぱなしのまま Alt と重ならないように）。固定の behavior の「次のキーまで」が離す
 *     修飾キーは、預かっている入力があれば、その後ろに並べる（alt_code_keep_release_order）。PC 側で押されているキーは、この
 *     listener を通った入力と、預かって通し終えた入力から数えておく（held）。
 *   - 待ち行列（MAX_CAPTURED 件）があふれたら、その分は預からずにそのまま通す（1回の送信の間に
 *     これほどの入力は届かないので、あふれたときの順番の崩れには備えない）。
 *   - 制約: 送信中（数十〜数百 ms）に押したキーの behavior は、押した時点の PC 側の状態（押されている
 *     修飾キーなど）を見る。預かった入力はまだ反映されていないので、ZMK の mod-morph や &kt のように押した
 *     時点の修飾キーの状態で動きを変える behavior は、送信中に押すと違う動きになることがある
 *     （このキーマップでは使っていない。自作の固定の behavior（zmk,behavior-latch）は
 *     自分で状態を持つので影響を受けない）。自作の &morph・&ctx の履歴・文字を送る behavior の履歴は、
 *     預かった入力を通し終えたときの修飾キーの状態（alt_code_explicit_mods）を見るので、影響を受けない。
 *   - 自分で送るキーは、ZMK の hold-tap・sticky key と自作モジュールのキー入力の listener に届かない（hold-tap の
 *     quick-tap の判定や、auto mouse の「直前のキー入力」には数えられない。auto mouse は、送信中かを
 *     alt_code_is_sending で見る）。
 *   - 自分で送るキーは sticky key（&sk）を通らないので、&sk を押した直後に Alt コードのキーを押すと、&sk は
 *     Alt コードには使われず、送り終えた後に打つキーにかかる（kana_key・kana-seq は使い切る）。
 * - 送信の途中で接続先（USB・BLE プロファイル）が変わったら、残りは送らずに中止する
 *   （別の PC に数字や Num Lock の復元を送らないため。操作を1つ送るたびに、始めたときの接続先と比べる）。
 *   送信中に押されて待っていた分も、押したときと接続先が違えば送らない。
 *   制約: ZMK v0.3.0 の BLE 送信（app/src/hog.c）はレポートをキューに入れ、取り出す時点の
 *   アクティブなプロファイルへ送るので、切り替えの直前に送った数操作は切り替え先に届くことがある
 *   （通常のキーやマクロと同じ ZMK 本体の動作）。そのため中止したときは、下の Num Lock の記録を消して
 *   PC から届く点灯状態に従う。
 * - Num Lock を切り替えた直後は、PC からの点灯状態の報告が遅れて古い状態が残っていることがある
 *   （続けて押したときに、オンにした報告が残っていると、オフなのに切り替えずに送ってしまう）。
 *   そのため、Num Lock をオンにして最後まで送り、オフに戻したときは「この接続先は ASSUME_MS の間
 *   Num Lock オフ」と記録し、その間は PC の報告より記録を使う
 *   （この間にこのキーボードの Num Lock キー（&kp KP_NUMLOCK など）を押したら記録を消して報告に従う。
 *   別のキーボードなどで Num Lock を切り替えた場合は反映されない）。
 *
 * behavior のコールバックと k_work はどちらもシステムワークキューで動くので、送信の状態の排他は不要。
 */

#define DT_DRV_COMPAT zmk_behavior_alt_code

#include <string.h>
#include <zephyr/device.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <drivers/behavior.h>

#include <zmk/behavior.h>
#include <zmk/endpoints.h>
#include <zmk/event_manager.h>
#include <zmk/events/keycode_state_changed.h>
#include <zmk/hid.h>

#include <dt-bindings/zmk/hid_usage.h>
#include <dt-bindings/zmk/hid_usage_pages.h>
#include <dt-bindings/zmk/keys.h>

#include <dt-bindings/lalapad/alt.h>

#if IS_ENABLED(CONFIG_ZMK_HID_INDICATORS)
#include <zmk/hid_indicators.h>
#endif

/* KANA_CHECK_MS は、かな入力のモジュールがないビルドでも使う（関数はかな入力のモジュールがあるときだけ呼ぶ） */
#include "context.h"
#include "kana_output.h"
#include "kanji_chord.h"
#include "alt_code.h"
#include "mod_mask.h"
#include "word_layer.h"

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

/* HID の LED レポートのビット0 が Num Lock（HID Usage Tables: LED Page 0x01） */
#define HID_INDICATOR_NUM_LOCK BIT(0)

/* 1つの値の最大桁数（uint32_t の10進数） */
#define MAX_DIGITS 10
/* 1回の送信で送る操作（押す／離す）の上限。設定がこれに収まるかはビルド時に確かめる */
#define MAX_STEPS 128
/* 1つの値で送る操作の最大数（Alt の押す・離すと、最大 MAX_DIGITS 桁のタップ） */
#define MAX_STEPS_PER_CODE (2 + 2 * MAX_DIGITS)
/* IME オフ・オンと Num Lock の前後のタップで送る操作の最大数 */
#define MAX_STEPS_EXTRA 8
/* 送信中に押された分を待たせておける数 */
#define MAX_PENDING 4
/* Num Lock を切り替えてから、PC の報告より自分の記録を優先する時間 */
#define ASSUME_MS 3000

/* 1 回に送る文字の数の上限（キーの引数は 2 つ。文の表（behavior_text.c）は、この数までまとめて渡す） */
#define MAX_CODES ALT_CODE_SEND_MAX

struct behavior_alt_code_config {
    uint32_t tap_ms;
    uint32_t wait_ms;
    /* 2 文字送るときの時間（送る操作が多いので、Bluetooth の送信待ちがあふれないように間隔を空ける） */
    uint32_t multi_tap_ms;
    uint32_t multi_wait_ms;
    bool commit_ime;
    uint32_t ime_wait_ms;
};

struct step {
    uint32_t keycode;
    bool press;
    /* この操作の後に、通常の待ち時間に加えて待つ時間（IME の切り替えが済むのを待つ用） */
    uint32_t extra_wait_ms;
};

static const uint32_t keypad_digits[10] = {
    KP_N0, KP_N1, KP_N2, KP_N3, KP_N4, KP_N5, KP_N6, KP_N7, KP_N8, KP_N9,
};

/* ---- 送信中に預かるキー入力 ---- */

/* 預かれるイベントの数（送信中に、&kana_key の送信待ちがまとめて流れてくることもあるので多めに持つ） */
#define MAX_CAPTURED 128
/* PC 側で押されているキーとして数えておける種類の数 */
#define MAX_HELD 32

/* キー（usage page とキーコード）ごとの数 */
struct key_count {
    uint16_t usage_page;
    uint32_t keycode;
    uint8_t count;
};

/* 以下はすべて capture_lock で守る（キー入力はほかのスレッドから届くこともあるため） */
static struct k_spinlock capture_lock;
/* 預かる状態か（送信中と、預かったものを通し終えるまで） */
static bool capturing;
/* 預かったイベント（ZMK のイベントは送り手のスタックにあるので、中身を写して持つ）。
 * 先頭 captured_head から captured_count 個の輪状の待ち行列。先頭は、通し終えるまで取り除かない */
static struct zmk_keycode_state_changed_event captured[MAX_CAPTURED];
/* 預かったときに、その入力にかかっていた隠す設定（mod_mask_input。captured と同じ位置）。通すときに、これだけを当てる */
static uint8_t captured_mask[MAX_CAPTURED];
static size_t captured_head;
static size_t captured_count;
/* これまでに預かった入力の通し番号（次に預かる入力の番号）。先頭の番号は captured_pushed - captured_count */
static uint32_t captured_pushed;
/* PC 側で押されているキーの数（この listener を通した入力と、預かって通し終えた入力から数える） */
static struct key_count held[MAX_HELD];

/* 自分のキー入力を送っているスレッド（送っている間だけ。それ以外は NULL）と、送っているキー入力。
 * 自分のキー入力は、ふつうは ZMK 本体の hold-tap・sticky key より後から流すので、自作モジュールの listener には
 * 届かない（raise_own）。どちらもないビルドでは、ここで見分ける（alt_code_is_own_event）。
 * スレッドだけでなくキーと「押す／離す」も比べる（自分のキー入力の処理の中で、ほかの behavior が同じスレッドで
 * 別のキー入力を出すことがある。それは自分のものとして扱わず、ほかの入力と同じく預かるか数える） */
static k_tid_t raising_thread;
static uint16_t raising_usage_page;
static uint32_t raising_keycode;
static bool raising_state;

/* ---- 送信の状態 ---- */

static bool busy;
static const struct behavior_alt_code_config *active_cfg;
/* この送信の、キーを押している時間と離した後の待ち時間 */
static uint32_t active_tap_ms;
static uint32_t active_wait_ms;
static struct step steps[MAX_STEPS];
static size_t step_count;
static size_t step_index;
/* この送信で、前後に Num Lock を押して一時的にオンにする */
static bool num_lock_toggled;
static struct zmk_endpoint_instance active_endpoint;
/* この送信でいま押したままにしているキー（中止するときに離す） */
static bool alt_down;
static uint32_t key_down;

/* Num Lock をオフに戻した記録: assumed_endpoint は assume_until まで Num Lock オフとみなす。
 * assumed_off は、Num Lock キーが通ったときに listener（ほかのスレッドのこともある）からも false にする
 * （bool を1つ書くだけなので、送信側の読み取りとの排他はしない） */
static bool assumed_off;
static struct zmk_endpoint_instance assumed_endpoint;
static int64_t assume_until;

/* 押されて送信を待っている分（押した順。目印も押した順に並べるので、目印が処理されるのも押した順） */
struct pending_press {
    const struct behavior_alt_code_config *cfg;
    /* 送る文字コード（割り当ての引数） */
    uint32_t codes[MAX_CODES];
    size_t codes_len;
    /* 送り終えた後に ← を送る回数（1 つ目の引数に入れた回数） */
    uint8_t cursor_left;
    struct zmk_endpoint_instance endpoint; /* 押したときの接続先 */
    bool ready;    /* 目印が処理された（それより前の送信が終わった） */
    uint32_t mark; /* 目印が処理されたときまでに預かった入力の数（これより前の分を先に通す） */
};

static struct pending_press pending[MAX_PENDING];
static size_t pending_count;

static void alt_code_work_handler(struct k_work *work);
static K_WORK_DELAYABLE_DEFINE(alt_code_work, alt_code_work_handler);

/* PC 側で押されているキーの欄を探す。なければ NULL。ロックを取った状態で呼ぶ */
static struct key_count *find_held(const struct zmk_keycode_state_changed *ev) {
    for (size_t i = 0; i < ARRAY_SIZE(held); i++) {
        if (held[i].count > 0 && held[i].usage_page == ev->usage_page &&
            held[i].keycode == ev->keycode) {
            return &held[i];
        }
    }
    return NULL;
}

/* 待ち行列に（通している最中の先頭も含めて）同じキーのイベントがあるか。ロックを取った状態で呼ぶ */
static bool same_key_queued(const struct zmk_keycode_state_changed *ev) {
    for (size_t i = 0; i < captured_count; i++) {
        const struct zmk_keycode_state_changed *c =
            &captured[(captured_head + i) % MAX_CAPTURED].data;
        if (c->usage_page == ev->usage_page && c->keycode == ev->keycode) {
            return true;
        }
    }
    return false;
}

/* PC 側へ通した入力で、押されているキーの数を合わせる。ロックを取った状態で呼ぶ */
static void track_held(const struct zmk_keycode_state_changed *ev) {
    struct key_count *k = find_held(ev);
    if (!ev->state) {
        if (k != NULL) {
            k->count--;
        }
        return;
    }
    for (size_t i = 0; i < ARRAY_SIZE(held) && k == NULL; i++) {
        if (held[i].count == 0) {
            k = &held[i];
            k->usage_page = ev->usage_page;
            k->keycode = ev->keycode;
        }
    }
    if (k == NULL || k->count == UINT8_MAX) {
        LOG_WRN("Too many held keys to track (0x%02X)", ev->keycode);
        return;
    }
    k->count++;
}

/* Num Lock キー（KP_NUMLOCK）の「押す」か */
static bool is_num_lock_press(const struct zmk_keycode_state_changed *ev) {
    return ev->state && ev->usage_page == HID_USAGE_KEY &&
           ev->keycode == HID_USAGE_KEY_KEYPAD_NUM_LOCK_AND_CLEAR;
}

#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_STICKY_KEY)
extern const struct zmk_listener zmk_listener_behavior_sticky_key;
#elif IS_ENABLED(CONFIG_ZMK_BEHAVIOR_HOLD_TAP)
extern const struct zmk_listener zmk_listener_behavior_hold_tap;
#endif

/* 自分の送るキー入力。押して離すので held には数えない。
 * ZMK 本体の hold-tap・sticky key の listener より後から流す（ZMK v0.3.0 はどちらもリンクの順で sticky key が後）。
 * hold-tap は、まだ決まっていない間に届いた修飾キー（Alt）を預かり、sticky key は、次に届いたキーに一度だけ
 * 修飾キーをかけて使い切るので、通すと、Alt だけが後から PC に届いたり（数字がそのまま入り、Alt だけの押下で
 * メニューに移る）、送信中に押した &sk が Alt コードの数字に使われたりするため。
 * そのため、このモジュールの listener（預かる処理）やほかの自作モジュールの listener も通らない
 * （どれも ZMK 本体より前にリンクされる）。どちらもないビルドでは、ふつうに出して、印（raising_*）で見分ける */
static void raise_own(uint32_t keycode, bool pressed, int64_t timestamp) {
    struct zmk_keycode_state_changed_event ev = {
        .header = {.event = &zmk_event_zmk_keycode_state_changed},
        .data = zmk_keycode_state_changed_from_encoded(keycode, pressed, timestamp),
    };
    raising_usage_page = ev.data.usage_page;
    raising_keycode = ev.data.keycode;
    raising_state = ev.data.state;
    raising_thread = k_current_get();
#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_STICKY_KEY)
    ZMK_EVENT_RAISE_AFTER(ev, behavior_sticky_key);
#elif IS_ENABLED(CONFIG_ZMK_BEHAVIOR_HOLD_TAP)
    ZMK_EVENT_RAISE_AFTER(ev, behavior_hold_tap);
#else
    ZMK_EVENT_RAISE(ev);
#endif
    raising_thread = NULL;
}

/* raise_own で送っている自分のキー入力か */
static bool is_own(const struct zmk_keycode_state_changed *ev) {
    return raising_thread == k_current_get() && ev->usage_page == raising_usage_page &&
           ev->keycode == raising_keycode && ev->state == raising_state;
}

bool alt_code_is_own_event(const struct zmk_keycode_state_changed *ev) { return is_own(ev); }

bool alt_code_is_sending(void) { return busy; }

/* 修飾キーそのもののキー入力なら、その番号（0〜7。左 Ctrl から右 Win）。そうでなければ -1 */
static int explicit_mod_index(const struct zmk_keycode_state_changed *ev) {
    if (ev->usage_page != HID_USAGE_KEY || ev->keycode < HID_USAGE_KEY_KEYBOARD_LEFTCONTROL ||
        ev->keycode > HID_USAGE_KEY_KEYBOARD_RIGHT_GUI) {
        return -1;
    }
    return ev->keycode - HID_USAGE_KEY_KEYBOARD_LEFTCONTROL;
}

uint8_t alt_code_explicit_mods(void) {
    // ほかから届いた修飾キーの入力だけで数える: PC へ通した分（held）に、預かっている「押す」「離す」を足す。
    // ZMK の状態（zmk_hid_get_explicit_mods）は使わない（自分が送っている Alt が入っていて、押していない Alt を
    // 押していることにしてしまう。自分のキー入力は、held にも預かった入力にも入らない）
    int16_t count[8] = {0};
    k_spinlock_key_t key = k_spin_lock(&capture_lock);
    for (size_t i = 0; i < ARRAY_SIZE(held); i++) {
        if (held[i].count > 0 && held[i].usage_page == HID_USAGE_KEY &&
            held[i].keycode >= HID_USAGE_KEY_KEYBOARD_LEFTCONTROL &&
            held[i].keycode <= HID_USAGE_KEY_KEYBOARD_RIGHT_GUI) {
            count[held[i].keycode - HID_USAGE_KEY_KEYBOARD_LEFTCONTROL] += held[i].count;
        }
    }
    for (size_t i = 0; i < captured_count; i++) {
        const int m = explicit_mod_index(&captured[(captured_head + i) % MAX_CAPTURED].data);
        if (m >= 0) {
            count[m] += captured[(captured_head + i) % MAX_CAPTURED].data.state ? 1 : -1;
        }
    }
    k_spin_unlock(&capture_lock, key);

    uint8_t mods = 0;
    for (int m = 0; m < 8; m++) {
        WRITE_BIT(mods, m, count[m] > 0);
    }
    return mods;
}

/* 預かっている入力があれば、「離す」もその後ろに並べる（alt_code.h） */
static bool keep_release_order;

void alt_code_keep_release_order(bool on) { keep_release_order = on; }

/* 送信を始める: ここからのほかのキー入力を預かる */
static void start_capturing(void) {
    k_spinlock_key_t key = k_spin_lock(&capture_lock);
    capturing = true;
    k_spin_unlock(&capture_lock, key);
}

/* 預かったキー入力を、届いた順のまま PC へ通す。
 * all = true: 全部通して、預かるのをやめる（送信がすべて終わったとき）。
 * all = false: 通し番号が mark より前の分だけ通す（次の送信の目印より前に届いた分）。預かるのは続ける。
 * 先頭を写してロックの外で通し、通し終えてから待ち行列から取り除いて held に数える。
 * その間に届いた入力は後ろに並ぶ。
 * どの入力も、預かったときの隠す設定だけを当てて通す（mod_mask_override。通し終えたら、使い手の設定に戻す） */
static void release_captured(bool all, uint32_t mark) {
    while (true) {
        struct zmk_keycode_state_changed_event ev;
        uint8_t mask;
        k_spinlock_key_t key = k_spin_lock(&capture_lock);
        const uint32_t head_seq = captured_pushed - captured_count;
        if (captured_count == 0 || (!all && (int32_t)(head_seq - mark) >= 0)) {
            if (all) {
                capturing = false;
                captured_head = 0;
            }
            k_spin_unlock(&capture_lock, key);
            mod_mask_override(false, 0);
            return;
        }
        ev = captured[captured_head];
        mask = captured_mask[captured_head];
        k_spin_unlock(&capture_lock, key);

        // 預かったときの設定だけを当てる（変わるときは、その場で PC に知らせる。変わらなければ何も送らない）
        mod_mask_override(true, mask);
        // 預かったところ（このモジュールの listener）の次から、残りの listener に通す
        ZMK_EVENT_RELEASE(ev);

        key = k_spin_lock(&capture_lock);
        captured_head = (captured_head + 1) % MAX_CAPTURED;
        captured_count--;
        track_held(&ev.data);
        if (is_num_lock_press(&ev.data)) {
            // 預かっていた Num Lock キーを PC へ通した: Num Lock オフとみなす記録を消して、PC の報告に従う
            assumed_off = false;
        }
        k_spin_unlock(&capture_lock, key);
    }
}

/* 通し番号が mark より前の、預かった入力があるか（release_captured(false, mark) で通すものがあるか） */
static bool has_captured_before(uint32_t mark) {
    k_spinlock_key_t key = k_spin_lock(&capture_lock);
    const uint32_t head_seq = captured_pushed - captured_count;
    const bool ret = captured_count > 0 && (int32_t)(head_seq - mark) < 0;
    k_spin_unlock(&capture_lock, key);
    return ret;
}

static bool reported_num_lock(struct zmk_endpoint_instance endpoint) {
#if IS_ENABLED(CONFIG_ZMK_HID_INDICATORS)
    return (zmk_hid_indicators_get_profile(endpoint) & HID_INDICATOR_NUM_LOCK) != 0;
#else
    // 点灯状態を受け取れない設定ではオンとみなし、そのまま送る
    ARG_UNUSED(endpoint);
    return true;
#endif
}

/* 接続先 endpoint の今の Num Lock の状態。オフに戻してから ASSUME_MS の間は記録を使う
 * （一時的にオンにした報告が、元に戻した報告より後から届くこともあるため、途中で報告に切り替えない） */
static bool current_num_lock(struct zmk_endpoint_instance endpoint) {
    if (assumed_off && zmk_endpoint_instance_eq(endpoint, assumed_endpoint) &&
        k_uptime_get() < assume_until) {
        return false;
    }
    return reported_num_lock(endpoint);
}

/* 送っている間、押している Shift・Ctrl を PC へ送るレポートから隠す（on = false で戻す。
 * 隠している状態のまま、もう一度 on = true で呼んでも PC へは何も送らない） */
static void mask_mods(bool on) {
    // かなの打鍵の列・&morph も同じ仕組みで隠すので、設定をまとめる mod_mask.c に任せる
    mod_mask_set(MOD_MASK_ALT_CODE, on ? KANA_MASKED_MODS : 0);
}

static void add_step(uint32_t keycode, bool press) {
    steps[step_count++] = (struct step){.keycode = keycode, .press = press};
}

/* タップして、離した後に extra_wait_ms だけ余分に待つ */
static void add_tap_then_wait(uint32_t keycode, uint32_t extra_wait_ms) {
    add_step(keycode, true);
    steps[step_count++] =
        (struct step){.keycode = keycode, .press = false, .extra_wait_ms = extra_wait_ms};
}

static void add_tap(uint32_t keycode) {
    add_step(keycode, true);
    add_step(keycode, false);
}

/* 送る操作の一覧を作る（MAX_STEPS に収まることはビルド時に確かめてある） */
static void build_steps(const struct behavior_alt_code_config *cfg, const uint32_t *codes,
                        size_t codes_len, uint32_t cursor_left) {
    step_count = 0;
    if (cfg->commit_ime) {
        // 確定前の文字を確定させる（IME オフ）。IME の処理が済むのを少し待つ
        add_tap_then_wait(LANGUAGE_2, cfg->ime_wait_ms);
    }
    if (num_lock_toggled) {
        add_tap(KP_NUM);
    }
    for (size_t i = 0; i < codes_len; i++) {
        uint8_t digits[MAX_DIGITS];
        size_t count = 0;
        uint32_t code = codes[i];
        do {
            digits[count++] = code % 10;
            code /= 10;
        } while (code > 0 && count < MAX_DIGITS);

        add_step(LALT, true);
        // 上の桁から順に打つ
        while (count > 0) {
            add_tap(keypad_digits[digits[--count]]);
        }
        add_step(LALT, false);
    }
    for (uint32_t i = 0; i < cursor_left; i++) {
        add_tap(LEFT);
    }
    if (num_lock_toggled) {
        add_tap(KP_NUM);
    }
    if (cfg->commit_ime) {
        // 続きを日本語で打てるように IME オンに戻す。IME が切り替わるまで待ってから、預かった入力や続きの
        // かなを通す（切り替わる前に届いた打鍵は、ローマ字のまま入るため）
        add_tap_then_wait(LANGUAGE_1, cfg->ime_wait_ms);
    }
}

/* 送信をやめて待機状態に戻る: 隠していた修飾キーを戻し、預かった入力をすべて届いた順に通して、預かるのをやめる */
static void go_idle(void) {
    mask_mods(false);
    busy = false;
    active_cfg = NULL;
    release_captured(true, 0);
}

/* 待ち行列の先頭から次の送信を始める。先頭の目印がまだ処理されていなければ、処理されるまで待つ。
 * 待ち行列が空なら、預かった入力をすべて通して待機状態に戻る */
static void start_next(void) {
    // 前の送信が終わった（または中止した）。隠していた修飾キーは、続けて送るときは隠したままにし
    // （間で戻すと、押したままの Shift・Ctrl が一瞬 PC に届く）、預かった入力を通す前と、待機状態に戻る
    // ときに戻す（預かった入力は隠さずに通す）
    while (pending_count > 0) {
        if (!pending[0].ready) {
            // 先頭の目印がまだ（それより前に並んだかななどの送信が終わっていない）: 目印の処理で呼び直される。
            // 待っている間は預からない（預かったままだと、その間に流れてくるかななどが、目印の処理の後に
            // 隠さずにまとめて通される）。いま預かっている分を届いた順に通して、預かるのをやめる。
            // 預かっている分は、どれもこの目印が処理されるより前に届いたもので、目印が処理されたときにも
            // （mark より前の分として）この送信より先に通すものなので、ここで通しても順番は変わらない。
            // 目印が処理されたときの mark は、その後に預かった分だけを指す
            go_idle();
            return;
        }
        // この送信の目印より前に届いて預かっていた入力を、先に通す（あれば、修飾キーを戻してから）
        if (has_captured_before(pending[0].mark)) {
            mask_mods(false);
            release_captured(false, pending[0].mark);
        }

        const struct behavior_alt_code_config *cfg = pending[0].cfg;
        const struct pending_press press = pending[0];
        const struct zmk_endpoint_instance pressed_endpoint = pending[0].endpoint;
        pending_count--;
        memmove(&pending[0], &pending[1], pending_count * sizeof(pending[0]));

        active_endpoint = zmk_endpoints_selected();
        if (!zmk_endpoint_instance_eq(pressed_endpoint, active_endpoint)) {
            // 押した後に接続先が切り替わった: 押し直していない入力は送らない
            LOG_WRN("Endpoint changed since alt code key press, dropping");
            continue;
        }
        if (zmk_hid_get_explicit_mods() & (MOD_LALT | MOD_RALT)) {
            // Alt がすでに押されている: 自分の Alt を離しても区切れないので送らない
            LOG_WRN("Alt is already held, dropping alt code");
            continue;
        }
        if (zmk_hid_get_explicit_mods() & (MOD_LGUI | MOD_RGUI)) {
            // Win が押されている: Win+Alt+数字などのショートカットになるので送らない（Win は隠さない）
            LOG_WRN("Win is held, dropping alt code");
            continue;
        }
        num_lock_toggled = !current_num_lock(active_endpoint);
        build_steps(cfg, press.codes, press.codes_len, press.cursor_left);
        active_tap_ms = press.codes_len > 1 ? cfg->multi_tap_ms : cfg->tap_ms;
        active_wait_ms = press.codes_len > 1 ? cfg->multi_wait_ms : cfg->wait_ms;
        start_capturing();
        mask_mods(true);
        busy = true;
        active_cfg = cfg;
        step_index = 0;
        alt_down = false;
        key_down = 0;
        k_work_schedule(&alt_code_work, K_NO_WAIT);
        return;
    }
    go_idle();
}

/* 目印が処理された（それより前に並んだ送信がすべて終わった）: まだ目印が処理されていない最初の分
 * （目印は押した順に処理されるので、この目印のもの）の送信を始められる */
static void alt_code_on_marker(void) {
    for (size_t i = 0; i < pending_count; i++) {
        if (!pending[i].ready) {
            k_spinlock_key_t key = k_spin_lock(&capture_lock);
            pending[i].mark = captured_pushed;
            k_spin_unlock(&capture_lock, key);
            pending[i].ready = true;
            break;
        }
    }
    if (!busy) {
        start_next();
    }
}

static void alt_code_work_handler(struct k_work *work) {
    if (!zmk_endpoint_instance_eq(zmk_endpoints_selected(), active_endpoint)) {
        // 途中（最後の操作の後の待ち時間も含む）で接続先が変わった: 残りは送らず、記録も消す。
        // 押したままのキーは離しておく（ZMK は切り替えで PC へ送る状態を消すが、修飾キーの押した数は
        // 残るので、離して数を戻す）
        LOG_WRN("Endpoint changed during alt code sequence, aborting");
        const int64_t now = k_uptime_get();
        if (key_down != 0) {
            raise_own(key_down, false, now);
        }
        if (alt_down) {
            raise_own(LALT, false, now);
        }
        key_down = 0;
        alt_down = false;
        assumed_off = false;
        start_next();
        return;
    }

    if (step_index < step_count) {
        const struct step *s = &steps[step_index++];
        raise_own(s->keycode, s->press, k_uptime_get());
        if (s->keycode == LALT) {
            alt_down = s->press;
        } else {
            key_down = s->press ? s->keycode : 0;
        }
        const uint32_t delay =
            (s->press ? active_tap_ms : active_wait_ms) + s->extra_wait_ms;
        k_work_schedule(&alt_code_work, K_MSEC(delay));
        return;
    }

    if (num_lock_toggled) {
        // 最後まで送って Num Lock をオフに戻した: PC の報告が追いつくまで、オフとみなす
        assumed_off = true;
        assumed_endpoint = active_endpoint;
        assume_until = k_uptime_get() + ASSUME_MS;
    }
    start_next();
}

/* 送信中に届いたほかのキー入力を預かる。送信中でないときは、PC 側で押されているキーを数えるだけ。
 * この listener は ZMK 本体の HID への反映（hid_listener）より前に呼ばれる（このモジュールの
 * listener は ZMK 本体より先にリンクされるため）。 */
static int alt_code_keycode_listener(const zmk_event_t *eh) {
    const struct zmk_keycode_state_changed *ev = as_zmk_keycode_state_changed(eh);
    if (ev == NULL) {
        return ZMK_EV_EVENT_BUBBLE;
    }
    if (is_own(ev)) {
        return ZMK_EV_EVENT_BUBBLE;
    }

    int ret = ZMK_EV_EVENT_BUBBLE;
    k_spinlock_key_t key = k_spin_lock(&capture_lock);
    if (!capturing) {
        track_held(ev);
    } else if (!ev->state && find_held(ev) != NULL && !same_key_queued(ev) &&
               !(keep_release_order && captured_count > 0)) {
        // PC 側で押されているキーの「離す」で、同じキーのイベントが待ち行列にないもの: そのまま通す
        // （送信を始める前から押していたキーが、Alt と重なって押しっぱなしにならないように）。
        // 同じキーのイベントが待っていれば、それを追い越さないよう後ろに並べる（下）。
        // 固定の「次のキーまで」が修飾キーを離すとき（keep_release_order）も、預かっている入力があれば後ろに並べる
        // （先に預けたキーに修飾キーがかかったまま通るように）
        track_held(ev);
    } else if (captured_count < MAX_CAPTURED) {
        // 「押す」と、それ以外の「離す」: 届いた順に後ろに並べる
        const size_t tail = (captured_head + captured_count) % MAX_CAPTURED;
        captured[tail] = copy_raised_zmk_keycode_state_changed(ev);
        // 通すときに当てる分: この入力を出した側（かな・記号の打鍵の列、&morph）が、いま隠している分
        captured_mask[tail] = mod_mask_input();
        captured_count++;
        captured_pushed++;
        ret = ZMK_EV_EVENT_CAPTURED;
    } else {
        // 待ち行列があふれた（1回の送信の間には現実には起きない）: 預からずに通す
        LOG_WRN("Alt code capture queue full, passing 0x%02X", ev->keycode);
        track_held(ev);
    }
    if (ret == ZMK_EV_EVENT_BUBBLE && is_num_lock_press(ev)) {
        // このキーボードの Num Lock キーが PC へ通る（Num Lock が切り替わる）: Num Lock オフとみなす記録を消して、
        // PC の報告に従う（記録のままだと、Num Lock がオンになったのに切り替えて送り、数字が矢印キーになる）
        assumed_off = false;
    }
    k_spin_unlock(&capture_lock, key);
    return ret;
}

ZMK_LISTENER(behavior_alt_code_keys, alt_code_keycode_listener);
ZMK_SUBSCRIPTION(behavior_alt_code_keys, zmk_keycode_state_changed);

/* 文字コードの並び codes（1〜MAX_CODES 個。0 は書けない）を送る分として、待ち行列に並べる（キーを押したときと、
 * 文の表（alt_code_send）から使う）。戻り値: 0 = 並べた / 負の値 = 並べていない（何も送らない） */
static int enqueue_press(const struct behavior_alt_code_config *cfg,
                         const struct zmk_behavior_binding_event *event, const uint32_t *codes,
                         size_t codes_len, uint8_t cursor_left) {
#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_KANA)
    if (kana_mode_exiting()) {
        // かな配列モードの解除処理中（IME オフの後に Alt コードや IME オンが送られないよう捨てる）
        LOG_DBG("Kana mode exiting, dropped alt code press");
        return -EPERM;
    }
#endif
    if (codes_len == 0 || codes_len > MAX_CODES) {
        LOG_WRN("Alt code: no character code");
        return -EINVAL;
    }
    if (pending_count >= MAX_PENDING) {
        LOG_WRN("Too many pending alt code presses, ignoring");
        return -ENOSPC;
    }
#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_KANA)
    // 同時押しの判定で預かっているかなを、先に決めて送る（その履歴を、下で空にした後に入れないように）
    kanji_chord_flush();
#endif
    // Alt コードで送る文字は、直前の文字の履歴（&ctx）に入れられないので、履歴を空にする
    context_reset();
    struct pending_press *press = &pending[pending_count++];
    *press = (struct pending_press){
        .cfg = cfg,
        .codes_len = codes_len,
        .cursor_left = cursor_left,
        .endpoint = zmk_endpoints_selected(),
    };
    memcpy(press->codes, codes, codes_len * sizeof(codes[0]));
#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_KANA)
    // behavior queue の末尾に目印を並べる。それより前の送信（かななど）が終わったら alt_code_on_marker が
    // 呼ばれる（キューの処理が待ち時間で止まっていなければ、この中ですぐ呼ばれる）。並べられなければ、この押下は
    // 取り消す（並べられないのは満杯か「離す」の再試行中で、目印は処理されていないので、この分は待ち行列の末尾に
    // 残っている）。alt_code_on_marker は初期化のときに登録してある
    if (kana_output_add_marker(event) < 0) {
        pending_count--;
        LOG_WRN("Behavior queue busy/full, dropped alt code press");
        return -ENOSPC;
    }
#else
    // かな入力のモジュールがない: 待つ送信もないので、すぐに送り始めてよい
    alt_code_on_marker();
#endif
    // Num Word などを終える（送る Alt とテンキーの数字では終わらないため。「3時」のように打ったら、元のレイヤーに
    // 戻す）。押下を受け付けて並べられたときだけ（受け付けなかった押下では、レイヤーをそのままにする。
    // 並べた後に、Alt・Win が押されていたり接続先が変わったりして送らずに捨てた場合は、もう終えている）
    word_layer_finish_all();
    return 0;
}

int alt_code_send(const struct device *dev, const struct zmk_behavior_binding_event *event,
                  const uint32_t *codes, size_t codes_len, uint8_t cursor_left) {
    return enqueue_press(dev->config, event, codes, codes_len, cursor_left);
}

bool alt_code_is_idle(void) { return !busy && pending_count == 0; }

static int on_alt_code_binding_pressed(struct zmk_behavior_binding *binding,
                                       struct zmk_behavior_binding_event event) {
    const struct device *dev = zmk_behavior_get_binding(binding->behavior_dev);

    // 1 つ目の引数は、下 16 ビットが文字コード、その上が ← を送る回数（ALT_BACK・ALT_PAIR）。
    // 2 文字目が 0 なら、1 文字だけ送る
    const uint32_t codes[] = {binding->param1 & ALT_CODE_MASK, binding->param2 & ALT_CODE_MASK};
    if (codes[0] == 0) {
        LOG_WRN("Alt code: no character code");
        return ZMK_BEHAVIOR_OPAQUE;
    }
    enqueue_press(dev->config, &event, codes, codes[1] != 0 ? 2 : 1,
                  (binding->param1 >> ALT_BACK_SHIFT) & ALT_BACK_MASK);
    return ZMK_BEHAVIOR_OPAQUE;
}

static int on_alt_code_binding_released(struct zmk_behavior_binding *binding,
                                        struct zmk_behavior_binding_event event) {
    return ZMK_BEHAVIOR_OPAQUE;
}

static const struct behavior_driver_api behavior_alt_code_driver_api = {
    .binding_pressed = on_alt_code_binding_pressed,
    .binding_released = on_alt_code_binding_released,
};

/* 目印が処理されたときに呼ぶ関数を登録する（インスタンスごとに呼ばれるが、登録する関数は同じ） */
static int behavior_alt_code_init(const struct device *dev) {
    ARG_UNUSED(dev);
#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_KANA)
    kana_output_set_marker_handler(alt_code_on_marker);
#endif
    return 0;
}

/* ← を引数に入れられるだけ送っても、送る操作の一覧に収まる */
BUILD_ASSERT(MAX_CODES * MAX_STEPS_PER_CODE + 2 * ALT_BACK_MASK + MAX_STEPS_EXTRA <= MAX_STEPS,
             "alt code: too many steps");

/* 時間の設定は 0〜10 秒（負の値や大きすぎる値で、待ち時間の計算がおかしくならないように） */
#define ALT_CODE_INST(n)                                                                           \
    KANA_CHECK_MS(n, tap_ms, 10000)                                                                \
    KANA_CHECK_MS(n, wait_ms, 10000)                                                               \
    KANA_CHECK_MS(n, multi_tap_ms, 10000)                                                          \
    KANA_CHECK_MS(n, multi_wait_ms, 10000)                                                         \
    KANA_CHECK_MS(n, ime_wait_ms, 10000)                                                           \
    static const struct behavior_alt_code_config behavior_alt_code_config_##n = {                 \
        .tap_ms = DT_INST_PROP(n, tap_ms),                                                         \
        .wait_ms = DT_INST_PROP(n, wait_ms),                                                       \
        .multi_tap_ms = DT_INST_PROP(n, multi_tap_ms),                                             \
        .multi_wait_ms = DT_INST_PROP(n, multi_wait_ms),                                           \
        .commit_ime = DT_INST_PROP(n, commit_ime),                                                 \
        .ime_wait_ms = DT_INST_PROP(n, ime_wait_ms),                                               \
    };                                                                                             \
    BEHAVIOR_DT_INST_DEFINE(n, behavior_alt_code_init, NULL, NULL, &behavior_alt_code_config_##n,  \
                            POST_KERNEL, CONFIG_KERNEL_INIT_PRIORITY_DEFAULT,                      \
                            &behavior_alt_code_driver_api);

DT_INST_FOREACH_STATUS_OKAY(ALT_CODE_INST)
