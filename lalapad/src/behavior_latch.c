/*
 * 固定の behavior（zmk,behavior-latch。引数 2 つ: 対象の番号、対象に渡す引数）。
 * keymap には、形ごとのインスタンスを 1 つずつ置く（mode = <LATCH_HOLD> の hold、LATCH_TOGGLE の lock、LATCH_ON の on、
 * LATCH_OFF の off、LATCH_ONESHOT の once、LATCH_WORD の word）。何に効かせるかは、対象の一覧（zmk,latch-targets の
 * 子ノード）から番号で選ぶ: &lock LT_KP LSHFT、&once LT_MKP LCLK、&on LT_TP TP_DIAL、&word LT_MO 2。対象を足すときは、
 * 一覧に 1 つ足すだけで、どの形でも使える（キーの定義は足さない）。
 * 対象と引数は、1 つ目の引数にまとめても書ける（LATCH(対象, 引数)。dt-bindings/lalapad/latch.h。2 つ目は 0）。
 * 引数を 1 つしか渡せないところ（hold-tap の中のキーなど）に、どの形のキーも入れられる。
 * 対象の書き方は 3 つ:
 *   bindings = <&tp TP_ARROW>;              押している間だけ効くキー（引数は使わない。0 を書く）
 *   param-bindings = <&kp>;                 押している間だけ効くキーで、引数を割り当てのときに選ぶ（&lock LT_KP LSHFT）
 *   bindings = <&kana_sw KANA_SW_ON>, <&kana_sw KANA_SW_OFF>;
 *                                           オンにするキーとオフにするキーの組（それぞれ 1 回押して離す）
 *
 * 押している間だけ効くキーは、「指で押し続けているのと同じ」状態にする。固定するときに中のキーの「押した」を、
 * やめるときに「離した」を送るだけで、中のキーが何かは見ない（&kp の修飾キー・文字、&mkp、&lyr_hold、&tp など）。押した瞬間に 1 回動くだけのキー（マクロ・記号のキーなど）を入れても、1 回動くだけで
 * 固定にはならない。オンとオフの組は、オンにするときにオンのキーを、やめるときにオフのキーを 1 回押して離す。
 *
 * 状態は中のキー（behavior と引数の組）ごとに 1 つ持ち、どの形のキーからも同じ状態を見る
 * （同時に固定しておけるのは CONFIG_ZMK_BEHAVIOR_LATCH_MAX_ACTIVE 個まで。超えた分は固定しない）:
 *   オフ ／ 次のキーまで（待ち。次のキーを押した後は、そのキーを離すのを待つ）／ 続けて打つ間だけ ／ 固定
 * mode ごとの、押したときの動き:
 *   LATCH_HOLD    : オフなら、押している間だけオンに（離したらオフに。続けて打つ間だけのオンなら、引き継いで、
 *                   離したらオフに。ほかの形でオンなら何もしない）
 *   LATCH_TOGGLE  : オフなら固定に、それ以外はオフに
 *   LATCH_ON      : 固定に（固定していれば何もしない。待ちなら固定に上げる）
 *   LATCH_OFF     : オフに
 *   LATCH_ONESHOT : オフなら待ちに、固定・続けて打つ間だけのオンならオフに。待ちの間にもう一度押したら、
 *                   lock-on-repeat があれば固定に（なければ待ちのまま）
 *   LATCH_WORD    : オフなら、すぐにオンに。離したときに、タップか長押しかを決める:
 *                   - タップ（離すまでにほかのキー位置を押していなくて、押していた時間が tap-ms 以内）: 続けて打つ間
 *                     だけのオンにする（続ける条件は latch_word.c の表。条件に合わないキーを打ったら終える）。
 *                     終えるレイヤー（exit-layers）が有効なら、始めずにオフにする
 *                   - 長押し: オフにする（押している間だけのオン。押している間は、続ける条件を見ない）
 *                   続けて打つ間だけのオンのときに押したら、引き継ぐ（押している間は終えない）。離したら、タップでも
 *                   長押しでもオフにする。ほかの形でオンなら、オフにする
 *                   押していた時間は、behavior が呼ばれた時刻で測る（出来事の時刻ではない）: hold-tap のタップ側や
 *                   コンボ・マクロから、押してすぐ離す形で呼ばれたときは、もとのキーを長く押していてもタップになる
 * 「次のキーまで」は ZMK 標準の &sk（既定の設定）と同じ決め方: 修飾キー以外のキーコードの「押す」が届いたら
 * そのキーに使い、そのキーを離したときにやめる。離す前に別のキーが押されたら（キーコードの「押す」か、キー位置の
 * 「押す」が届いたら。クリック・レイヤーのキー・修飾キーも含む）、その処理より先にやめる
 * （続けて打った 2 つ目にはかからない。この listener は ZMK 本体のキーマップの処理・HID への反映より前に呼ばれる）。
 * 修飾キーは次のキーに数えない（待ちを重ねたり、ほかの修飾キーと組み合わせたりできる）。
 * キーコードを送らないキー（レイヤーのキーなど）も数えない。使ったキーの「離す」は、PC へ先に通してからやめる
 * （キーを離した時点でも修飾キーがかかっている）。
 * クリック（&mkp。トラックパッドのタップも含む）も次のキーとして使う: 待ちの後で押したクリックを離したときに
 * やめる（Ctrl を次のキーまでにしてクリックすると、Ctrl+クリックになる）。クリックを離す前に別のキーが押されたら、
 * そのキーより先にやめる。クリックは入力スレッドで処理されるので、待ちにしたことを、クリックと同じ入力の列に
 * 目印として並べ、状態を見る前には、列をそこまで処理し終えるのを待って、キーとクリックの前後を見分ける。
 * 中のキーが自分で出すクリック（中のキーが &mkp のとき）は、次のキーに数えない。
 * オンとオフの組の「次のキーまで」は、キーコードではなくキー位置で決める（中のキーが自分でキーコードを送る
 * ことがあるので。かなモードは IME のキーや、かなのローマ字を送る）: 次に押したキー位置を離したときにやめる。
 * 離す前に押した別のキーにも、そのままかかる（オフのキーは、送り終えるまで時間がかかることがある。かなモードは
 * 抜ける処理の間の入力を捨てるので、別のキーを押した時点でやめ始めると、そのキーが失われる）。
 * 時間では切らない。
 *
 * 「続けて打つ間だけ」を終えるとき（キーマップが処理し終えたキーの位置で終えるのは、キーマップの listener より
 * 後ろの listener（keymap_tail.c）から知らせてもらう。キーコードで終えるのは、この listener で見る。終える
 * レイヤーが有効になったときは、その出来事の中でオフにするので、後に続く conditional layer の listener は、両方が
 * 有効な状態を見ない）は、中のキーにすぐ「離した」を送る。Alt コードのキーを押したときも終える（latch_end_words。
 * Alt コードは Alt とテンキーの数字を送るので、数字・修飾キーで続く条件だと、送っても終わらないため）。
 * Alt コードのキーが自分で送るキーでは終えない。
 *
 * 次のときは、すべてオフにする:
 * - 接続先（USB・BLE プロファイル）が変わった（ZMK は接続先が変わると PC へ送る状態を消すが、修飾キーの押した数は
 *   残るので、「離した」を送って数を合わせる）
 * - zmk,behavior-lock-clear のキーを押した（latch_clear_all）
 * release-with-layer を付けた対象は、押したときのレイヤーが解除されたときもオフにする。
 * 中のキーが &mkp の対象は、同じボタンのクリック（ほかのキー・トラックパッドのタップの &mkp）を押したときも
 * オフにする。ZMK はマウスボタンを押した数で数えるので、
 * ここでやめないと、クリックしてもボタンが押されたままになる（やめれば、そのクリックを離したときにボタンが離れる）。
 * 制約: ZMK v0.3.0 は接続先を切り替えるとき、マウスのボタンの「離した」を切り替え前の PC に送らないので、
 * 切り替え前の PC ではボタンが押されたままに見えることがある（&mkp で押したままにした場合も同じ。その PC に
 * 戻ってクリックすれば直る）。
 *
 * state-layer を付けた対象（オンとオフの組）は、そのレイヤーが有効かどうかをオンの印として使う: ほかのキーで
 * オフにされたら（レイヤーが解除されたら）状態もオフに戻し、ほかのキーでオンにされていたら、lock・off・once は
 * オフにする（かなモード: かな単打面のレイヤー）。オンのキーを送ってもレイヤーが有効にならなかったときは、
 * オンにならなかったものとして、状態をオフのままにする（かなモードは、送信待ちがあふれていると入らない）。
 * param-is-state-layer を付けた対象（param-bindings の対象）は、割り当ての引数のレイヤーを、オンの印として使う
 * （レイヤーの固定 &lyr_hold: 固定するレイヤー）: ほかのモジュールにオフにされたら（そのレイヤーが解除されたら。
 * かなモードを抜けると、かなのレイヤーの固定はやめる）、中のキーに「離した」を送って状態をオフに戻す。
 * 中のキーの「押した」がエラーを返したとき（固定できないレイヤー。Default など）は、どの対象でも、オンに
 * ならなかったものとして、状態をオフのままにする（「離した」は送らない）。
 * こちらは、ほかの操作でレイヤーが有効になっていても、オフとして扱う（&mo やオートマウスレイヤーで有効な
 * レイヤーを、その上から固定できる）。
 *
 * 中のキーに渡すレイヤー: release-with-layer がなければ Default として渡す（combos・hold-tap の中のキーと同じ）。
 * 押したレイヤーの解除で自分から終わるキー（&tp のキーなど）も、レイヤーを離した後まで続く。
 * release-with-layer があれば押したレイヤーのまま渡す（中のキーも、こちらも、そのレイヤーの解除で終わる）。
 * キー位置は、固定したキーの位置を渡す（「離した」も同じ位置で送る）。
 *
 * ほかのキーで同じ修飾キーを押していても、それとは別に切り替わる（押しているかは自分で覚える。ZMK 標準の &kt の
 * ように PC 側の状態は見ない）。Alt コードの送信中（behavior_alt_code.c がキー入力を預かっている間）に押しても、
 * 正しく切り替わる。Alt コードの送信が自分で送るキーは、次のキーに数えない（&sk と同じく、待ちは送り終えた後に
 * 打つキーにかかる）。送信中に打った次のキーは Alt コードに預けられるので、使い終えて中のキーを離すときは、
 * 預けられた入力の後ろに並べてもらう（alt_code_keep_release_order。次のキーを追い越して離さない）。
 *
 * 状態はシステムワークキューで触る（behavior のコールバック、listener、接続先の切り替え・クリックのワーク。
 * キー位置の出来事は、position_relay.c が入力スレッドの分をシステムワークキューに回した後で届く）。
 * クリックは入力スレッドで見て、やめるのはワークに回す。
 */

#include <string.h>

#include <zephyr/device.h>
#include <zephyr/input/input.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/atomic.h>
#include <drivers/behavior.h>

#include <zmk/behavior.h>
#include <zmk/event_manager.h>
#include <zmk/events/endpoint_changed.h>
#include <zmk/events/keycode_state_changed.h>
#include <zmk/events/layer_state_changed.h>
#include <zmk/events/position_state_changed.h>
#include <zmk/hid.h>
#include <zmk/keymap.h>
#include <zmk/keys.h>
#include <zmk/matrix.h>

#include <dt-bindings/lalapad/latch.h>

#include "alt_code.h"
#include "latch.h"
#include "latch_word.h"
#include "layer_lock.h"

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

struct behavior_latch_config {
    uint8_t mode;
    bool lock_on_repeat;
    /* LATCH_WORD: 押してから離すまでがこの時間以内ならタップ */
    uint16_t tap_ms;
};

/* 対象（zmk,latch-targets の子ノード 1 つ） */
struct latch_target {
    /* 押している間だけ効くキー。組のときは、オンにするキー */
    struct zmk_behavior_binding on;
    /* 組のときの、オフにするキー */
    struct zmk_behavior_binding off;
    /* オンにするキーとオフにするキーの組（それぞれ 1 回押して離す） */
    bool pair;
    /* 割り当てるときの引数を、中のキーの引数にする（param-bindings） */
    bool param;
    bool release_with_layer;
    /* 中のキーが &mkp: 同じボタンのクリックを押したら、やめる */
    bool release_on_click;
    /* このレイヤーが有効かどうかを、オンの印として使う（なければ -1）。組の対象だけ */
    int16_t state_layer;
    /* 割り当ての引数のレイヤーを、オンの印として使う（param-bindings の対象だけ） */
    bool param_is_state_layer;
};

enum latch_state {
    STATE_OFF,
    /* 次のキーまで: 次のキーを待っている */
    STATE_PENDING,
    /* 次のキーまで: 次のキー（key_page・key_id）が押された。そのキーを離すのを待っている */
    STATE_APPLIED,
    /* 次のキーまで（オンとオフの組）: 次のキー位置（key_position）が押された。その位置を離すのを待っている */
    STATE_APPLIED_POS,
    /* 続けて打つ間だけ（word_down の間は、&word のキーを押している最中: タップか長押しかは、離したときに決める） */
    STATE_WORD,
    STATE_LOCKED,
};

struct latch_slot {
    bool used;
    /* 中のキーに「押した」「離した」を送っている最中（その中で届いた出来事では、状態を動かさない） */
    bool busy;
    /* busy の間に「やめる」ことになった（送り終えてからやめる） */
    bool end_after_invoke;
    enum latch_state state;
    const struct latch_target *target;
    /* 中のキー（組のときは、オンにするキー。引数を入れたもの） */
    struct zmk_behavior_binding binding;
    /* LATCH_HOLD で押している間だけオンにしている（held_position を離したらやめる） */
    bool held;
    uint32_t held_position;
    /* STATE_APPLIED_POS: 待っているキー位置と、その位置が離された（ワークでやめる）印 */
    uint32_t key_position;
    bool end_pending;
    /* 中のキーに「押した」を送ったときの出来事（「離した」も同じキー位置・レイヤーで送る） */
    struct zmk_behavior_binding_event event;
    /* 押したレイヤー（対象が release_with_layer のとき、このレイヤーが解除されたらやめる） */
    int layer;
    /* オンの印のレイヤー（対象の state-layer、または割り当ての引数。なければ -1） */
    int32_t state_layer;
    uint16_t key_page;
    uint32_t key_id;
    /* オンにしたときの番号（その後のクリックだけを、このオンに対するクリックとして見る） */
    uint32_t arm_seq;
    /* このボタン（ビット）のクリックを押したら、やめる（中のキーが &mkp の対象。なければ 0） */
    uint32_t release_buttons;
    /* STATE_WORD: 続ける条件（表になければ NULL）と、始めた &word のキーの位置（続ける条件では数えない） */
    const struct latch_word_rule *word_rule;
    uint32_t word_position;
    /* STATE_WORD: &word のキー（word_position）を押している最中。この間は、続ける条件を見ない */
    bool word_down;
    /* word_down の間: 押す前から続けて打つ間だけのオンだった（離したら、タップでもオフにする） */
    bool word_was_on;
    /* word_down の間: ほかのキー位置が押された（長押しとして扱う） */
    bool word_interrupted;
    /* word_down の間: &word のキーが押された時刻（behavior が呼ばれた時刻） */
    int64_t word_pressed_at;
};

/* クリックで「次のキーまで」をやめる（&mkp の入力デバイスを見る） */
#define LATCH_WATCH_CLICKS (IS_ENABLED(CONFIG_ZMK_POINTING) && DT_NODE_EXISTS(DT_NODELABEL(mkp)))

#if LATCH_WATCH_CLICKS
#define MKP_DEV DEVICE_DT_GET(DT_NODELABEL(mkp))
/* クリックと同じ入力の列（&mkp の入力デバイス）に並べる目印の code（INPUT_EV_MSC、同期なし。ZMK の入力リスナーは
 * 何もしない。ほかのモジュールは &mkp の入力デバイスに INPUT_EV_MSC を出さない） */
#define LATCH_MARK_ARMED 0x4C /* オンにした（value: オンにした番号） */
#define LATCH_MARK_OWN 0x4D   /* 中のキーに送り始めた（value 1）／送り終えた（0）。間のクリックは自分が出したもの */
#define LATCH_MARK_SYNC 0x4E  /* ここまで処理したら知らせて（value: 確かめの番号） */
static void put_mark(uint16_t code, uint32_t value);
static void sync_clicks(void);
#else
static inline void sync_clicks(void) {}
#endif

/* オンにするたびに増やす番号（システムワークキューでだけ触る。0 は「まだない」） */
static uint32_t arm_seq;

/* 番号は一周しない前提で、差で比べる（a が b 以降なら true） */
static inline bool seq_reached(uint32_t a, uint32_t b) { return (int32_t)(a - b) >= 0; }

/* オンにしている中のキーごとに 1 つ（オフに戻したら空ける） */
static struct latch_slot slots[CONFIG_ZMK_BEHAVIOR_LATCH_MAX_ACTIVE];

/* 中のキーの slot（オンにしていなければ NULL） */
static struct latch_slot *find_slot(const struct zmk_behavior_binding *binding) {
    for (size_t i = 0; i < ARRAY_SIZE(slots); i++) {
        if (slots[i].used && strcmp(slots[i].binding.behavior_dev, binding->behavior_dev) == 0 &&
            slots[i].binding.param1 == binding->param1 &&
            slots[i].binding.param2 == binding->param2) {
            return &slots[i];
        }
    }
    return NULL;
}

static struct latch_slot *alloc_slot(const struct zmk_behavior_binding *binding) {
    for (size_t i = 0; i < ARRAY_SIZE(slots); i++) {
        if (!slots[i].used) {
            slots[i] = (struct latch_slot){.used = true, .binding = *binding};
            return &slots[i];
        }
    }
    return NULL;
}

/* 中のキーに送る。on: オンにする（押している間だけ効くキーは「押した」、組はオンのキーを 1 回）。
 * on でなければ、やめる（「離した」、組はオフのキーを 1 回）。中のキーが返したエラー（なければ 0 以上）を返す */
static int invoke(struct latch_slot *slot, bool on, int64_t timestamp) {
    struct zmk_behavior_binding_event event = slot->event;
    event.timestamp = timestamp;
    slot->busy = true;
#if LATCH_WATCH_CLICKS
    // 中のキーが &mkp などでクリックを出すとき、そのクリックを「次のキー」に数えないよう、前後に目印を並べる
    put_mark(LATCH_MARK_OWN, 1);
#endif
    int err;
    if (slot->target->pair) {
        const struct zmk_behavior_binding *binding = on ? &slot->binding : &slot->target->off;
        err = zmk_behavior_invoke_binding(binding, event, true);
        if (err >= 0) {
            err = zmk_behavior_invoke_binding(binding, event, false);
        }
    } else {
        err = zmk_behavior_invoke_binding(&slot->binding, event, on);
    }
#if LATCH_WATCH_CLICKS
    put_mark(LATCH_MARK_OWN, 0);
#endif
    slot->busy = false;
    if (err < 0) {
        LOG_WRN("Latch: failed to turn %s %s (err %d)", on ? "on" : "off",
                slot->binding.behavior_dev, err);
    }
    return err;
}

static void set_off(struct latch_slot *slot, int64_t timestamp) {
    if (slot->busy) {
        // 「押した」を送っている最中にやめることになった（送った先でレイヤーが解除されたなど）: 送り終えてから
        // やめる（途中で「離した」を送ると、「押した」が PC に届く前に離してしまう）
        slot->end_after_invoke = true;
        return;
    }
    if (slot->state == STATE_OFF) {
        return;
    }
    // 先に印を外す（「離した」を送った先から、もう一度やめようとしないように）
    slot->state = STATE_OFF;
    invoke(slot, false, timestamp);
    // 空ける（次にオンにするときは、新しく取る）
    slot->used = false;
}

/* オンの印のレイヤー layer が有効か（キーマップにないレイヤーは、有効でない） */
static bool state_layer_active(int32_t layer) {
    return layer >= 0 && layer < ZMK_KEYMAP_LAYERS_LEN && zmk_keymap_layer_active(layer);
}

/* 中のキー binding をオンにする（オフのときに呼ぶ）。オンにできたら slot を返す */
static struct latch_slot *set_on(const struct latch_target *target,
                                 const struct zmk_behavior_binding *binding, enum latch_state state,
                                 const struct zmk_behavior_binding_event *event) {
    struct latch_slot *slot = alloc_slot(binding);
    if (slot == NULL) {
        LOG_WRN("Latch: too many latched keys, ignored %s", binding->behavior_dev);
        return NULL;
    }
    slot->target = target;
    slot->state = state;
    slot->event = *event;
    slot->layer = event->layer;
    slot->state_layer = target->param_is_state_layer ? (int32_t)binding->param1 : target->state_layer;
    if (!target->release_with_layer) {
        slot->event.layer = zmk_keymap_layer_default();
    }
#if LATCH_WATCH_CLICKS
    if (target->release_on_click) {
        slot->release_buttons = binding->param1 & BIT_MASK(ZMK_HID_MOUSE_NUM_BUTTONS);
    }
#endif
    slot->arm_seq = ++arm_seq;
#if LATCH_WATCH_CLICKS
    put_mark(LATCH_MARK_ARMED, slot->arm_seq);
#endif
    if (invoke(slot, true, event->timestamp) < 0) {
        // 中のキーがオンにするのを断った（固定できないレイヤーなど）: オンにならなかった（状態はオフのまま。
        // 「押した」が受け付けられていないので、「離した」は送らない）
        slot->state = STATE_OFF;
        slot->end_after_invoke = false;
        slot->used = false;
        return NULL;
    }
    if (slot->state_layer >= 0 && !state_layer_active(slot->state_layer)) {
        // オンにしても、オンの印のレイヤーが有効にならなかった: オンにならなかった（状態はオフのまま）
        slot->end_after_invoke = false;
        if (target->pair) {
            // 組: オンのキーが効かなかっただけなので、オフのキーは送らない
            slot->state = STATE_OFF;
            slot->used = false;
        } else {
            // 押している間だけ効くキー: 「離した」を送って、押した分を戻す
            set_off(slot, event->timestamp);
        }
        return NULL;
    }
    if (slot->end_after_invoke) {
        slot->end_after_invoke = false;
        set_off(slot, event->timestamp);
        return NULL;
    }
    return slot;
}

/* 「次のキーまで」を使い終えた: やめる。Alt コードの送信中は、使ったキーが預けられている（送り終えてから
 * 通される）ので、中のキーの「離す」がそれを追い越さないよう、預けられた入力の後ろに並べてもらう */
static void end_oneshot(struct latch_slot *slot, int64_t timestamp) {
    alt_code_keep_release_order(true);
    set_off(slot, timestamp);
    alt_code_keep_release_order(false);
}

void latch_clear_all(void) {
    const int64_t now = k_uptime_get();
    for (size_t i = 0; i < ARRAY_SIZE(slots); i++) {
        if (slots[i].used) {
            set_off(&slots[i], now);
        }
    }
}

/* ---- 対象の一覧（zmk,latch-targets の子ノードを、書いた順に。番号は 0 から） ---- */

#define LATCH_TARGETS_NODE DT_COMPAT_GET_ANY_STATUS_OKAY(zmk_latch_targets)

/* 引数を割り当てのときに選ぶ対象（param-bindings）か */
#define LT_PARAM(node) DT_NODE_HAS_PROP(node, param_bindings)
/* オンとオフの組（bindings に 2 つ）か */
#define LT_PAIR(node)                                                                              \
    COND_CODE_1(DT_NODE_HAS_PROP(node, bindings), (IS_EQ(DT_PROP_LEN(node, bindings), 2)), (0))
/* 中のキー（組のときはオンのキー）の behavior のノード */
#define LT_FIRST(node)                                                                             \
    COND_CODE_1(LT_PARAM(node), (DT_PHANDLE_BY_IDX(node, param_bindings, 0)),                      \
                (DT_PHANDLE_BY_IDX(node, bindings, 0)))
/* 中のキーが &mkp か（同じボタンのクリックでやめる） */
#define LT_IS_MKP(node)                                                                            \
    UTIL_AND(DT_NODE_EXISTS(DT_NODELABEL(mkp)), DT_SAME_NODE(LT_FIRST(node), DT_NODELABEL(mkp)))

#define LATCH_TARGET_CHECK(node)                                                                   \
    BUILD_ASSERT(DT_NODE_HAS_PROP(node, bindings) != DT_NODE_HAS_PROP(node, param_bindings),       \
                 "latch target: write either bindings or param-bindings");                         \
    BUILD_ASSERT(COND_CODE_1(LT_PARAM(node), (DT_PROP_LEN(node, param_bindings) == 1),             \
                             (DT_PROP_LEN(node, bindings) == 1 || DT_PROP_LEN(node, bindings) == 2)), \
                 "latch target: one key, or a pair of on and off keys");                           \
    BUILD_ASSERT(LT_PAIR(node) || !DT_NODE_HAS_PROP(node, state_layer),                            \
                 "latch target: state-layer is only for a pair of on and off keys");               \
    BUILD_ASSERT(LT_PARAM(node) || !DT_PROP(node, param_is_state_layer),                           \
                 "latch target: param-is-state-layer is only for param-bindings");

#define LATCH_TARGET(node)                                                                         \
    {                                                                                              \
        .on = COND_CODE_1(LT_PARAM(node),                                                          \
                          ({.behavior_dev = DEVICE_DT_NAME(DT_PHANDLE_BY_IDX(node, param_bindings, 0))}), \
                          (ZMK_KEYMAP_EXTRACT_BINDING(0, node))),                                  \
        .off = COND_CODE_1(LT_PAIR(node), (ZMK_KEYMAP_EXTRACT_BINDING(1, node)),                   \
                           ({.behavior_dev = NULL})),                                              \
        .pair = LT_PAIR(node),                                                                     \
        .param = LT_PARAM(node),                                                                   \
        .release_with_layer = DT_PROP(node, release_with_layer),                                   \
        .release_on_click = LT_IS_MKP(node),                                                       \
        .state_layer = DT_PROP_OR(node, state_layer, -1),                                          \
        .param_is_state_layer = DT_PROP(node, param_is_state_layer),                               \
    }

DT_FOREACH_CHILD(LATCH_TARGETS_NODE, LATCH_TARGET_CHECK)

static const struct latch_target targets[] = {
    DT_FOREACH_CHILD_SEP(LATCH_TARGETS_NODE, LATCH_TARGET, (, ))};
static const size_t targets_len = ARRAY_SIZE(targets);

/* 対象の番号と引数から、対象と中のキーを決める（対象の番号が一覧になければ NULL） */
static const struct latch_target *resolve_target(uint32_t index, uint32_t arg,
                                                 struct zmk_behavior_binding *inner) {
    if (index >= targets_len) {
        LOG_WRN("Latch: no target %d", index);
        return NULL;
    }
    const struct latch_target *target = &targets[index];
    *inner = target->on;
    if (target->param) {
        inner->param1 = arg;
    }
    return target;
}

bool latch_resolve(uint32_t target, uint32_t arg, struct zmk_behavior_binding *inner) {
    return resolve_target(target, arg, inner) != NULL;
}

/* 割り当ての引数から、対象と中のキーを決める。1 つ目の引数の上の 8 ビットが 0 でなければ、対象と引数を 1 つに
 * まとめた書き方（LATCH(対象, 引数): 上の 8 ビットが対象の番号 + 1、下の 24 ビットが引数。2 つ目の引数は見ない） */
static const struct latch_target *resolve(const struct zmk_behavior_binding *binding,
                                          struct zmk_behavior_binding *inner) {
    const uint32_t packed_target = binding->param1 >> 24;
    if (packed_target != 0) {
        return resolve_target(packed_target - 1, binding->param1 & BIT_MASK(24), inner);
    }
    return resolve_target(binding->param1, binding->param2, inner);
}

/* 固定の behavior からはオンにしていないが、ほかのキーでオンになっている（組の対象の state-layer のレイヤーが有効） */
static bool on_elsewhere(const struct latch_target *target) {
    return target->pair && state_layer_active(target->state_layer);
}

/* ほかのキーでオンになっているものを、オフにする（オフのキーを 1 回押して離す） */
static void turn_off_elsewhere(const struct latch_target *target,
                               const struct zmk_behavior_binding_event *event) {
    struct zmk_behavior_binding_event ev = *event;
    ev.layer = zmk_keymap_layer_default();
    if (zmk_behavior_invoke_binding(&target->off, ev, true) >= 0) {
        zmk_behavior_invoke_binding(&target->off, ev, false);
    }
}

static int on_latch_binding_pressed(struct zmk_behavior_binding *binding,
                                    struct zmk_behavior_binding_event event) {
    const struct device *dev = zmk_behavior_get_binding(binding->behavior_dev);
    const struct behavior_latch_config *cfg = dev->config;
    struct zmk_behavior_binding inner;
    const struct latch_target *target = resolve(binding, &inner);
    if (target == NULL) {
        return ZMK_BEHAVIOR_OPAQUE;
    }
    sync_clicks();
    // オフなら slot はない
    struct latch_slot *slot = find_slot(&inner);
    if (slot != NULL && slot->busy) {
        // 中のキーの処理の中から、同じ中のキーの固定が押された（中のキーに固定のキー自身を入れたなど）: 何もしない
        return ZMK_BEHAVIOR_OPAQUE;
    }
    if (slot == NULL && on_elsewhere(target)) {
        // ほかのキーでオンになっている: 固定しているのと同じに扱う（on・hold は何もしない。ほかはオフにする）
        if (cfg->mode != LATCH_ON && cfg->mode != LATCH_HOLD) {
            turn_off_elsewhere(target, &event);
        }
        return ZMK_BEHAVIOR_OPAQUE;
    }

    switch (cfg->mode) {
    case LATCH_HOLD:
        if (slot == NULL) {
            slot = set_on(target, &inner, STATE_LOCKED, &event);
            if (slot != NULL) {
                slot->held = true;
                slot->held_position = event.position;
            }
        } else if (slot->state == STATE_WORD) {
            // 続けて打つ間だけのオンを引き継ぐ（もうオンなので、状態だけ変える。離したらオフにする）
            slot->state = STATE_LOCKED;
            slot->word_down = false;
            slot->held = true;
            slot->held_position = event.position;
        }
        break;
    case LATCH_TOGGLE:
        if (slot == NULL) {
            set_on(target, &inner, STATE_LOCKED, &event);
        } else {
            set_off(slot, event.timestamp);
        }
        break;
    case LATCH_ON:
        if (slot == NULL) {
            set_on(target, &inner, STATE_LOCKED, &event);
        } else {
            // 次のキーまでの待ち・続けて打つ間だけのオン・押している間だけのオンを、固定に上げる
            // （もうオンなので、状態だけ変える）
            slot->state = STATE_LOCKED;
            slot->held = false;
            slot->word_down = false;
        }
        break;
    case LATCH_OFF:
        if (slot != NULL) {
            set_off(slot, event.timestamp);
        }
        break;
    case LATCH_ONESHOT:
        if (slot == NULL) {
            set_on(target, &inner, STATE_PENDING, &event);
        } else if (slot->state == STATE_LOCKED || slot->state == STATE_WORD) {
            set_off(slot, event.timestamp);
        } else if (cfg->lock_on_repeat) {
            slot->state = STATE_LOCKED;
        }
        break;
    case LATCH_WORD:
        if (slot == NULL) {
            // 押した瞬間にオンにする。タップか長押しかは、離したときに決める
            slot = set_on(target, &inner, STATE_WORD, &event);
            if (slot == NULL) {
                break;
            }
            slot->word_rule = latch_word_find_rule(&inner);
        } else if (slot->state == STATE_WORD && !slot->word_down) {
            // 続けて打つ間だけのオンを引き継ぐ（押している間は終えない。離したらオフにする）
            slot->word_was_on = true;
        } else {
            // ほかの形でオン（固定・次のキーまで・押している間だけ）: オフにする
            set_off(slot, event.timestamp);
            break;
        }
        slot->word_down = true;
        slot->word_position = event.position;
        slot->word_interrupted = false;
        slot->word_pressed_at = k_uptime_get();
        break;
    default:
        break;
    }
    return ZMK_BEHAVIOR_OPAQUE;
}

static int on_latch_binding_released(struct zmk_behavior_binding *binding,
                                     struct zmk_behavior_binding_event event) {
    const struct device *dev = zmk_behavior_get_binding(binding->behavior_dev);
    const struct behavior_latch_config *cfg = dev->config;
    if (cfg->mode != LATCH_HOLD && cfg->mode != LATCH_WORD) {
        return ZMK_BEHAVIOR_OPAQUE;
    }
    struct zmk_behavior_binding inner;
    if (resolve(binding, &inner) == NULL) {
        return ZMK_BEHAVIOR_OPAQUE;
    }
    struct latch_slot *slot = find_slot(&inner);
    if (slot == NULL || slot->busy) {
        return ZMK_BEHAVIOR_OPAQUE;
    }
    if (cfg->mode == LATCH_HOLD) {
        // 押している間だけオンにしたものを、やめる（押している間に lock・on で固定に上げたものは、やめない）
        if (slot->held && slot->held_position == event.position) {
            set_off(slot, event.timestamp);
        }
        return ZMK_BEHAVIOR_OPAQUE;
    }
    // &word のキーを離した（押している間にほかの形のキーで状態が変わったものは、そのまま）
    if (slot->state != STATE_WORD || !slot->word_down || slot->word_position != event.position) {
        return ZMK_BEHAVIOR_OPAQUE;
    }
    slot->word_down = false;
    const bool held = slot->word_interrupted || k_uptime_get() - slot->word_pressed_at > cfg->tap_ms;
    if (held || slot->word_was_on || latch_word_exit_layer_active(slot->word_rule)) {
        // 長押し（押している間だけのオン）だった／続いていたものをタップでやめる／終えるレイヤーが有効で始めない
        set_off(slot, event.timestamp);
    }
    // それ以外はタップ: 続けて打つ間だけのオンにする（もうオンなので、そのまま）
    return ZMK_BEHAVIOR_OPAQUE;
}

/* ---- 続けて打つ間だけ（STATE_WORD）を終える ---- */

/* 続ける条件を見る slot か（&word のキーを押している最中は見ない。中のキーに送っている最中も見ない） */
static bool word_watching(const struct latch_slot *slot) {
    return slot->used && !slot->busy && slot->state == STATE_WORD && !slot->word_down;
}

void latch_end_words(void) {
    const int64_t now = k_uptime_get();
    for (size_t i = 0; i < ARRAY_SIZE(slots); i++) {
        if (word_watching(&slots[i])) {
            set_off(&slots[i], now);
        }
    }
}

void latch_position_resolved(uint32_t position) {
    if (position >= ZMK_KEYMAP_LEN) {
        return;
    }
    const int64_t now = k_uptime_get();
    for (size_t i = 0; i < ARRAY_SIZE(slots); i++) {
        struct latch_slot *slot = &slots[i];
        // 始めたキー: もう一度押したときにやめるのは、そのキーの behavior が行う
        if (word_watching(slot) && position != slot->word_position &&
            latch_word_ends_on_position(slot->word_rule, position)) {
            // このキーは、オンのまま処理された後。次のキーからは効かない
            set_off(slot, now);
        }
    }
}

/* キーコードの「押す」が届いた: キーコードで見る条件のものを、続けるか終えるか決める */
static void end_words_on_keycode(const struct zmk_keycode_state_changed *kc) {
    for (size_t i = 0; i < ARRAY_SIZE(slots); i++) {
        struct latch_slot *slot = &slots[i];
        // 組の対象は、位置でだけ見る（中のキーが自分でキーコードを後から送ることがある）
        if (word_watching(slot) && !slot->target->pair &&
            latch_word_ends_on_keycode(slot->word_rule, kc, slot->word_position)) {
            set_off(slot, kc->timestamp);
        }
    }
}

/* layer が有効になった: 終えるレイヤー（exit-layers）なら終える */
static void end_words_on_layer(zmk_keymap_layer_id_t layer, int64_t timestamp) {
    for (size_t i = 0; i < ARRAY_SIZE(slots); i++) {
        struct latch_slot *slot = &slots[i];
        if (word_watching(slot) && latch_word_exits_on_layer(slot->word_rule, layer)) {
            set_off(slot, timestamp);
        }
    }
}

static const struct behavior_driver_api behavior_latch_driver_api = {
    .binding_pressed = on_latch_binding_pressed,
    .binding_released = on_latch_binding_released,
};

/* 接続先が変わった: すべてやめる。通知は別のスレッドから届くことがあるので、ワークで行う */
static void clear_work_handler(struct k_work *work) { latch_clear_all(); }

static K_WORK_DEFINE(clear_work, clear_work_handler);

#if LATCH_WATCH_CLICKS

/* ---- クリックを「次のキー」として使う ----
 * &mkp のクリックは、キーと同じシステムワークキューから入力の列（&mkp の入力デバイス）に入り、入力スレッドで
 * 処理される。待ちにしたこと（LATCH_MARK_ARMED）と、中のキーに送っている間（LATCH_MARK_OWN）を同じ列に目印として
 * 並べるので、列の中ではクリックと操作した順に並ぶ。状態を見る前には、列をここまで処理し終えるのを待つ
 * （sync_clicks）ので、キーとクリックの前後も、操作した順のとおりに見える */

static bool on_system_workqueue(void) {
    return k_current_get() == k_work_queue_thread_get(&k_sys_work_q);
}

static void put_mark(uint16_t code, uint32_t value) {
    // システムワークキューからは、&mkp と同じく列の空きを待つ。ほかのスレッド（入力スレッドなど）から呼ばれた
    // ときは待たない（入力スレッドが自分の列の空きを待って止まらないように。ふつうは通らない）
    input_report(MKP_DEV, INPUT_EV_MSC, code, (int32_t)value, false,
                 on_system_workqueue() ? K_FOREVER : K_NO_WAIT);
}

/* 次の 3 つは入力スレッドでだけ触る */
/* 列の中で、ここまでに届いた「待ちにした」の番号 */
static uint32_t marked_seq;
/* 中のキーに送っている間（この間のクリックは、固定が自分で出したもの。次のキーに数えない） */
static bool own_input;
/* ボタンごとの、押した時点の marked_seq */
static uint32_t press_seq[ZMK_HID_MOUSE_NUM_BUTTONS];

/* 次の 4 つは入力スレッドで書き、システムワークキューで読む */
/* クリックを押した: この番号までに待ちにしたものは、クリックに使った（大きいほうへだけ進める） */
static atomic_t click_pressed_seq;
/* ボタンごとの、最後にクリックを押した時点の番号（この番号までにオンにしたものは、その後でクリックされた） */
static atomic_t button_pressed_seq[ZMK_HID_MOUSE_NUM_BUTTONS];
/* クリックを離した: この番号までに待ちにしたものは、やめる（大きいほうへだけ進める） */
static atomic_t click_released_seq;
/* 処理し終えた LATCH_MARK_SYNC の番号 */
static atomic_t synced_seq;

static K_SEM_DEFINE(sync_sem, 0, 1);

/* 列を処理し終えるのを待つ時間の上限（ふつうは 1ms もかからない。入力スレッドが止まっていても、ここで
 * システムワークキューを止め続けないためのもの。切れたときは、その時点で分かっている範囲で決める） */
#define SYNC_TIMEOUT_MS 10

/* クリックでやめるものがあるか（次のキーを待っているもの、中のキーが &mkp のもの） */
static bool any_click_watched(void) {
    for (size_t i = 0; i < ARRAY_SIZE(slots); i++) {
        if (slots[i].used && (slots[i].state == STATE_PENDING || slots[i].release_buttons != 0)) {
            return true;
        }
    }
    return false;
}

static void apply_clicks(void);

/* 入力の列を、ここまでに並んだクリックまで処理し終えるのを待ち、そのクリックでやめる分を先にやめる
 * （クリックでやめるものがあるときだけ。システムワークキューから呼ぶ。なければ、クリックとの前後は要らない）。
 * やめるのはふつうクリックのワークが行うが、ワークより先にキーの処理が来ても、操作した順のとおりになるようにする */
static void sync_clicks(void) {
    static uint32_t sync_seq;
    if (!any_click_watched() || !on_system_workqueue()) {
        return;
    }
    const uint32_t seq = ++sync_seq;
    put_mark(LATCH_MARK_SYNC, seq);
    const k_timepoint_t end = sys_timepoint_calc(K_MSEC(SYNC_TIMEOUT_MS));
    while ((uint32_t)atomic_get(&synced_seq) != seq) {
        if (k_sem_take(&sync_sem, sys_timepoint_timeout(end)) != 0) {
            LOG_WRN("Latch: input queue did not catch up");
            break;
        }
    }
    apply_clicks();
}

static void advance_seq(atomic_t *target, uint32_t seq) {
    if (!seq_reached((uint32_t)atomic_get(target), seq)) {
        atomic_set(target, (atomic_val_t)seq);
    }
}

/* 次のキーを待っている slot を、クリックに使ったか（待ちにした後で押したクリックがある） */
static bool used_by_click(const struct latch_slot *slot) {
    return slot->state == STATE_PENDING && !slot->target->pair &&
           seq_reached((uint32_t)atomic_get(&click_pressed_seq), slot->arm_seq);
}

/* オンにした後で、release_buttons のボタンのクリックが押されたか */
static bool released_by_click(const struct latch_slot *slot) {
    for (int b = 0; b < ZMK_HID_MOUSE_NUM_BUTTONS; b++) {
        if ((slot->release_buttons & BIT(b)) &&
            seq_reached((uint32_t)atomic_get(&button_pressed_seq[b]), slot->arm_seq)) {
            return true;
        }
    }
    return false;
}

/* クリックを押した・離した:
 * - 中のキーが &mkp のもので、オンにした後に同じボタンのクリックが押されたものをやめる
 * - クリックを離したら、そのボタンを押す前から次のキーを待っていたものをやめる（クリックに使った。
 *   クリックの後で待ちにしたものは、やめない） */
static void apply_clicks(void) {
    const int64_t now = k_uptime_get();
    const uint32_t released = (uint32_t)atomic_get(&click_released_seq);
    for (size_t i = 0; i < ARRAY_SIZE(slots); i++) {
        struct latch_slot *slot = &slots[i];
        if (!slot->used || slot->busy) {
            continue;
        }
        if (released_by_click(slot) ||
            (slot->state == STATE_PENDING && !slot->target->pair &&
             seq_reached(released, slot->arm_seq))) {
            set_off(slot, now);
        }
    }
}

static void click_work_handler(struct k_work *work) { apply_clicks(); }

static K_WORK_DEFINE(click_work, click_work_handler);

/* &mkp の入力（入力スレッド）。状態はシステムワークキューで触るので、やめるのはワークに回す */
static void latch_mkp_input_callback(struct input_event *evt) {
    if (evt->type == INPUT_EV_MSC) {
        switch (evt->code) {
        case LATCH_MARK_ARMED:
            marked_seq = (uint32_t)evt->value;
            break;
        case LATCH_MARK_OWN:
            own_input = evt->value != 0;
            break;
        case LATCH_MARK_SYNC:
            atomic_set(&synced_seq, (atomic_val_t)evt->value);
            k_sem_give(&sync_sem);
            break;
        default:
            break;
        }
        return;
    }
    if (own_input || evt->type != INPUT_EV_KEY || evt->code < INPUT_BTN_0 ||
        evt->code >= INPUT_BTN_0 + ZMK_HID_MOUSE_NUM_BUTTONS) {
        return;
    }
    const int button = evt->code - INPUT_BTN_0;
    if (evt->value != 0) {
        press_seq[button] = marked_seq;
        advance_seq(&click_pressed_seq, marked_seq);
        advance_seq(&button_pressed_seq[button], marked_seq);
    } else {
        advance_seq(&click_released_seq, press_seq[button]);
    }
    k_work_submit(&click_work);
}

INPUT_CALLBACK_DEFINE(MKP_DEV, latch_mkp_input_callback);

#else

static bool used_by_click(const struct latch_slot *slot) { return false; }

#endif // LATCH_WATCH_CLICKS

/* 組の「次のキーまで」で、使ったキー位置が離された: やめる */
static void position_end_work_handler(struct k_work *work) {
    const int64_t now = k_uptime_get();
    for (size_t i = 0; i < ARRAY_SIZE(slots); i++) {
        struct latch_slot *slot = &slots[i];
        if (slot->used && !slot->busy && slot->end_pending && slot->state == STATE_APPLIED_POS) {
            set_off(slot, now);
        }
    }
}

static K_WORK_DEFINE(position_end_work, position_end_work_handler);

static int latch_listener(const zmk_event_t *eh);

ZMK_LISTENER(behavior_latch, latch_listener);
ZMK_SUBSCRIPTION(behavior_latch, zmk_keycode_state_changed);
ZMK_SUBSCRIPTION(behavior_latch, zmk_position_state_changed);
ZMK_SUBSCRIPTION(behavior_latch, zmk_layer_state_changed);
ZMK_SUBSCRIPTION(behavior_latch, zmk_endpoint_changed);

static int latch_listener(const zmk_event_t *eh) {
    const struct zmk_keycode_state_changed *kc = as_zmk_keycode_state_changed(eh);
    if (kc != NULL) {
        // 修飾キーは次のキーに数えない。Alt コードの送信が自分で送るキーも数えない（ふつうは ZMK 本体の hold-tap・
        // sticky key より後から流れてここには届かない。届くビルドのために見分ける）。この listener は Alt コードの
        // listener より前にある（CMakeLists.txt）ので、どの入力も届いた時点で見る
        if (alt_code_is_own_event(kc)) {
            return ZMK_EV_EVENT_BUBBLE;
        }
        // この後で出来事を通し直すことがある（通し直すと元の出来事は使えない）ので、写しを見る
        const struct zmk_keycode_state_changed ev = *kc;
        if (ev.state) {
            // 続けて打つ間だけ: 修飾キーも見る（条件に合わなければ、修飾キーでも終える）
            end_words_on_keycode(&ev);
        }
        if (is_mod(ev.usage_page, ev.keycode)) {
            return ZMK_EV_EVENT_BUBBLE;
        }
        if (ev.state) {
            sync_clicks();
        }
        bool end_after_key_up = false;
        for (size_t i = 0; i < ARRAY_SIZE(slots); i++) {
            struct latch_slot *slot = &slots[i];
            // busy: 中のキーが自分で送ったキー入力（次のキーではない）。組は、キー位置で決める
            if (!slot->used || slot->busy || slot->target->pair) {
                continue;
            }
            if (ev.state) {
                if (slot->state == STATE_APPLIED || used_by_click(slot)) {
                    // 使ったキーを離す前（使ったクリックを離す前）に、別のキーが押された: そのキーより先にやめる
                    end_oneshot(slot, ev.timestamp);
                } else if (slot->state == STATE_PENDING) {
                    slot->state = STATE_APPLIED;
                    slot->key_page = ev.usage_page;
                    slot->key_id = ev.keycode;
                }
            } else if (slot->state == STATE_APPLIED && slot->key_page == ev.usage_page &&
                       slot->key_id == ev.keycode) {
                end_after_key_up = true;
            }
        }
        if (!end_after_key_up) {
            return ZMK_EV_EVENT_BUBBLE;
        }
        // 使ったキーを離した: そのキーの「離す」を先に後ろの listener（PC への反映）へ通してから、やめる
        // （キーを離した時点でも修飾キーがかかっているように。ZMK 標準の &sk と同じ順番）
        struct zmk_keycode_state_changed_event dupe_ev = copy_raised_zmk_keycode_state_changed(kc);
        ZMK_EVENT_RAISE_AFTER(dupe_ev, behavior_latch);
        for (size_t i = 0; i < ARRAY_SIZE(slots); i++) {
            struct latch_slot *slot = &slots[i];
            // 通している間に状態が変わったものは、やめない
            if (slot->used && !slot->busy && slot->state == STATE_APPLIED &&
                slot->key_page == ev.usage_page && slot->key_id == ev.keycode) {
                end_oneshot(slot, ev.timestamp);
            }
        }
        return ZMK_EV_EVENT_CAPTURED;
    }
    const struct zmk_position_state_changed *pos = as_zmk_position_state_changed(eh);
    if (pos != NULL) {
        if (!pos->state) {
            // 組の「次のキーまで」: 使ったキー位置を離した。その位置の「離す」をキーマップが処理した後で
            // やめるよう、ワークに回す（この listener はキーマップより前に呼ばれる）
            bool end = false;
            for (size_t i = 0; i < ARRAY_SIZE(slots); i++) {
                struct latch_slot *slot = &slots[i];
                if (slot->used && slot->state == STATE_APPLIED_POS &&
                    slot->key_position == pos->position) {
                    slot->end_pending = true;
                    end = true;
                }
            }
            if (end) {
                k_work_submit(&position_end_work);
            }
            return ZMK_EV_EVENT_BUBBLE;
        }
        sync_clicks();
        // 使った後（使ったキー・クリックを離す前）に、別のキー位置が押された: その処理より先にやめる。
        // キーコードを送らないもの（クリックなど）にも、2 つ目にはかからない。トラックパッドのタップ・クリックも
        // キー位置の出来事として届く（position_relay.c がシステムワークキューに回した後で、ここに届く）
        for (size_t i = 0; i < ARRAY_SIZE(slots); i++) {
            struct latch_slot *slot = &slots[i];
            if (!slot->used || slot->busy) {
                continue;
            }
            if (slot->state == STATE_WORD) {
                // &word のキーを押している間に、ほかのキー位置が押された: 長押しとして扱う（離したらオフにする）
                if (slot->word_down && pos->position != slot->word_position) {
                    slot->word_interrupted = true;
                }
                continue;
            }
            if (slot->state == STATE_APPLIED || used_by_click(slot)) {
                end_oneshot(slot, pos->timestamp);
            } else if (slot->state == STATE_PENDING && slot->target->pair &&
                       pos->position != slot->event.position) {
                // 組の「次のキーまで」: このキー位置に使う（固定のキー自身の位置は数えない）。この位置を
                // 離すまでは、別のキー位置を押してもやめない
                slot->state = STATE_APPLIED_POS;
                slot->key_position = pos->position;
            }
        }
        return ZMK_EV_EVENT_BUBBLE;
    }
    const struct zmk_layer_state_changed *ly = as_zmk_layer_state_changed(eh);
    if (ly != NULL) {
        if (ly->state) {
            // 続けて打つ間だけ: 終えるレイヤーが有効になった（有効になった出来事の中でオフにする）
            if (zmk_keymap_layer_active(ly->layer)) {
                end_words_on_layer(ly->layer, ly->timestamp);
            }
            return ZMK_EV_EVENT_BUBBLE;
        }
        for (size_t i = 0; i < ARRAY_SIZE(slots); i++) {
            struct latch_slot *slot = &slots[i];
            // 解除の出来事でも、まだ有効なら終えない（固定したレイヤーは、&to などで解除されても固定の listener が
            // 有効にし直す。listener の呼ばれる順番に頼らないように、固定しているかも見る）
            if (!slot->used || zmk_keymap_layer_active(ly->layer) ||
                layer_lock_is_locked(ly->layer)) {
                continue;
            }
            if (slot->state_layer == (int32_t)ly->layer) {
                // オンの印のレイヤーが解除された（ほかのキー・ほかのモジュールでオフにされた）。
                // 自分で中のキーに送っている最中（busy）なら、送り終えたところで戻るので、何もしない
                if (slot->busy) {
                    continue;
                }
                if (slot->target->pair) {
                    // 組: もうオフになっているので、状態だけオフに戻す（オフのキーは送らない）
                    slot->state = STATE_OFF;
                    slot->used = false;
                } else {
                    // 押している間だけ効くキー: 「離した」を送って、押した分を戻す
                    set_off(slot, ly->timestamp);
                }
                continue;
            }
            if (slot->target->release_with_layer && slot->layer == ly->layer &&
                (slot->state != STATE_OFF || slot->busy)) {
                set_off(slot, ly->timestamp);
            }
        }
        return ZMK_EV_EVENT_BUBBLE;
    }
    if (as_zmk_endpoint_changed(eh) != NULL) {
        k_work_submit(&clear_work);
    }
    return ZMK_EV_EVENT_BUBBLE;
}

#define DT_DRV_COMPAT zmk_behavior_latch

#define LATCH_INST(n)                                                                              \
    BUILD_ASSERT(DT_INST_PROP(n, mode) == LATCH_ONESHOT || !DT_INST_PROP(n, lock_on_repeat),       \
                 "latch: lock-on-repeat is only for mode = <LATCH_ONESHOT>");                      \
    static const struct behavior_latch_config behavior_latch_config_##n = {                        \
        .mode = DT_INST_PROP(n, mode),                                                             \
        .lock_on_repeat = DT_INST_PROP(n, lock_on_repeat),                                         \
        .tap_ms = DT_INST_PROP(n, tap_ms),                                                         \
    };                                                                                             \
    BEHAVIOR_DT_INST_DEFINE(n, NULL, NULL, NULL, &behavior_latch_config_##n, POST_KERNEL,          \
                            CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, &behavior_latch_driver_api);

DT_INST_FOREACH_STATUS_OKAY(LATCH_INST)
