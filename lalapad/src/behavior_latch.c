/*
 * 固定の behavior（zmk,behavior-latch、引数なし）。
 * keymap で bindings = <&kp LSHFT> などの中のキーと、mode = <LATCH_TOGGLE> などを付けたインスタンスを作って使う。
 *
 * 中のキーを「指で押し続けているのと同じ」状態にする。固定するときに中のキーの「押した」を、やめるときに
 * 「離した」を送るだけで、中のキーが何かは見ない。そのため、押している間だけ効くキーなら何でも入れられる
 * （&kp の修飾キー・文字、&mkp、&mo、&tp_arrow、&cur_slow_hold など）。押した瞬間に 1 回動くだけのキー
 * （マクロ・記号のキーなど）を入れても、1 回動くだけで固定にはならない。
 *
 * 状態は中のキー（behavior と引数の組）ごとに 1 つ持ち、bindings が同じインスタンスどうしで共有する:
 *   オフ ／ 次のキーまで（待ち。次のキーを押した後は、そのキーを離すのを待つ）／ 固定
 * mode ごとの、押したときの動き:
 *   LATCH_TOGGLE  : オフなら固定に、それ以外はオフに
 *   LATCH_ON      : 固定に（固定していれば何もしない。待ちなら固定に上げる）
 *   LATCH_OFF     : オフに
 *   LATCH_ONESHOT : オフなら待ちに、固定ならオフに。待ちの間にもう一度押したら、lock-on-repeat があれば固定に
 *                   （なければ待ちのまま）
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
 * 時間では切らない。
 *
 * 次のときは、すべてオフにする:
 * - 接続先（USB・BLE プロファイル）が変わった（ZMK は接続先が変わると PC へ送る状態を消すが、修飾キーの押した数は
 *   残るので、「離した」を送って数を合わせる）
 * - zmk,behavior-lock-clear のキーを押した（latch_clear_all）
 * release-with-layer を付けたインスタンスで固定したものは、押したときのレイヤーが解除されたときもオフにする。
 *
 * 中のキーに渡すレイヤー: release-with-layer がなければ Default として渡す（combos・hold-tap の中のキーと同じ）。
 * 押したレイヤーの解除で自分から終わるキー（tp_ のキーなど）も、レイヤーを離した後まで続く。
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

#define DT_DRV_COMPAT zmk_behavior_latch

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

#include <dt-bindings/lalapad/latch.h>

#include "alt_code.h"
#include "latch.h"
#include "layer_lock.h"

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

#if DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT)

struct behavior_latch_config {
    struct zmk_behavior_binding binding;
    uint8_t mode;
    bool lock_on_repeat;
    bool release_with_layer;
};

enum latch_state {
    STATE_OFF,
    /* 次のキーまで: 次のキーを待っている */
    STATE_PENDING,
    /* 次のキーまで: 次のキー（key_page・key_id）が押された。そのキーを離すのを待っている */
    STATE_APPLIED,
    STATE_LOCKED,
};

struct latch_slot {
    bool used;
    /* 中のキーに「押した」「離した」を送っている最中（その中で届いた出来事では、状態を動かさない） */
    bool busy;
    /* busy の間に「やめる」ことになった（送り終えてからやめる） */
    bool end_after_invoke;
    enum latch_state state;
    struct zmk_behavior_binding binding;
    /* 中のキーに「押した」を送ったときの出来事（「離した」も同じキー位置・レイヤーで送る） */
    struct zmk_behavior_binding_event event;
    /* 押したレイヤー（release_with_layer のとき、このレイヤーが解除されたらやめる） */
    int layer;
    bool release_with_layer;
    uint16_t key_page;
    uint32_t key_id;
    /* 待ちにしたときの番号（クリックより前に待ちにしたものだけを、そのクリックでやめる） */
    uint32_t arm_seq;
};

/* クリックで「次のキーまで」をやめる（&mkp の入力デバイスを見る） */
#define LATCH_WATCH_CLICKS (IS_ENABLED(CONFIG_ZMK_POINTING) && DT_NODE_EXISTS(DT_NODELABEL(mkp)))

#if LATCH_WATCH_CLICKS
#define MKP_DEV DEVICE_DT_GET(DT_NODELABEL(mkp))
/* クリックと同じ入力の列（&mkp の入力デバイス）に並べる目印の code（INPUT_EV_MSC、同期なし。ZMK の入力リスナーは
 * 何もしない。ほかのモジュールは &mkp の入力デバイスに INPUT_EV_MSC を出さない） */
#define LATCH_MARK_ARMED 0x4C /* 待ちにした（value: 待ちにした番号） */
#define LATCH_MARK_OWN 0x4D   /* 中のキーに送り始めた（value 1）／送り終えた（0）。間のクリックは自分が出したもの */
#define LATCH_MARK_SYNC 0x4E  /* ここまで処理したら知らせて（value: 確かめの番号） */
static void put_mark(uint16_t code, uint32_t value);
static void sync_clicks(void);
#else
static inline void sync_clicks(void) {}
#endif

/* 待ちにするたびに増やす番号（システムワークキューでだけ触る。0 は「まだない」） */
static uint32_t arm_seq;

/* 番号は一周しない前提で、差で比べる（a が b 以降なら true） */
static inline bool seq_reached(uint32_t a, uint32_t b) { return (int32_t)(a - b) >= 0; }

/* 中のキーごとに 1 つ（インスタンスの数を超えない） */
static struct latch_slot slots[DT_NUM_INST_STATUS_OKAY(DT_DRV_COMPAT)];

static struct latch_slot *slot_for(const struct zmk_behavior_binding *binding) {
    struct latch_slot *free_slot = NULL;
    for (size_t i = 0; i < ARRAY_SIZE(slots); i++) {
        if (!slots[i].used) {
            if (free_slot == NULL) {
                free_slot = &slots[i];
            }
            continue;
        }
        if (strcmp(slots[i].binding.behavior_dev, binding->behavior_dev) == 0 &&
            slots[i].binding.param1 == binding->param1 &&
            slots[i].binding.param2 == binding->param2) {
            return &slots[i];
        }
    }
    // インスタンスの数だけあるので、必ず空きがある
    free_slot->used = true;
    free_slot->binding = *binding;
    return free_slot;
}

static void invoke(struct latch_slot *slot, bool pressed, int64_t timestamp) {
    struct zmk_behavior_binding_event event = slot->event;
    event.timestamp = timestamp;
    slot->busy = true;
#if LATCH_WATCH_CLICKS
    // 中のキーが &mkp などでクリックを出すとき、そのクリックを「次のキー」に数えないよう、前後に目印を並べる
    put_mark(LATCH_MARK_OWN, 1);
#endif
    const int err = zmk_behavior_invoke_binding(&slot->binding, event, pressed);
#if LATCH_WATCH_CLICKS
    put_mark(LATCH_MARK_OWN, 0);
#endif
    slot->busy = false;
    if (err < 0) {
        LOG_WRN("Latch: failed to %s %s (err %d)", pressed ? "press" : "release",
                slot->binding.behavior_dev, err);
    }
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
    slot->end_after_invoke = false;
}

static void set_on(struct latch_slot *slot, enum latch_state state,
                   const struct behavior_latch_config *cfg,
                   const struct zmk_behavior_binding_event *event) {
    if (slot->state != STATE_OFF) {
        // もう押してある（待ちを固定に上げるとき）: 状態だけ変える
        slot->state = state;
        return;
    }
    slot->state = state;
    slot->event = *event;
    slot->layer = event->layer;
    slot->release_with_layer = cfg->release_with_layer;
    if (!cfg->release_with_layer) {
        slot->event.layer = zmk_keymap_layer_default();
    }
    slot->end_after_invoke = false;
    if (state == STATE_PENDING) {
        slot->arm_seq = ++arm_seq;
#if LATCH_WATCH_CLICKS
        put_mark(LATCH_MARK_ARMED, slot->arm_seq);
#endif
    }
    invoke(slot, true, event->timestamp);
    if (slot->end_after_invoke) {
        set_off(slot, event->timestamp);
    }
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

static int on_latch_binding_pressed(struct zmk_behavior_binding *binding,
                                    struct zmk_behavior_binding_event event) {
    const struct device *dev = zmk_behavior_get_binding(binding->behavior_dev);
    const struct behavior_latch_config *cfg = dev->config;
    struct latch_slot *slot = slot_for(&cfg->binding);
    sync_clicks();
    if (slot->busy) {
        // 中のキーの処理の中から、同じ中のキーの固定が押された（中のキーに固定のキー自身を入れたなど）: 何もしない
        return ZMK_BEHAVIOR_OPAQUE;
    }

    switch (cfg->mode) {
    case LATCH_TOGGLE:
        if (slot->state == STATE_OFF) {
            set_on(slot, STATE_LOCKED, cfg, &event);
        } else {
            set_off(slot, event.timestamp);
        }
        break;
    case LATCH_ON:
        set_on(slot, STATE_LOCKED, cfg, &event);
        break;
    case LATCH_OFF:
        set_off(slot, event.timestamp);
        break;
    case LATCH_ONESHOT:
        if (slot->state == STATE_OFF) {
            set_on(slot, STATE_PENDING, cfg, &event);
        } else if (slot->state == STATE_LOCKED) {
            set_off(slot, event.timestamp);
        } else if (cfg->lock_on_repeat) {
            set_on(slot, STATE_LOCKED, cfg, &event);
        }
        break;
    default:
        break;
    }
    return ZMK_BEHAVIOR_OPAQUE;
}

static int on_latch_binding_released(struct zmk_behavior_binding *binding,
                                     struct zmk_behavior_binding_event event) {
    return ZMK_BEHAVIOR_OPAQUE;
}

static const struct behavior_driver_api behavior_latch_driver_api = {
    .binding_pressed = on_latch_binding_pressed,
    .binding_released = on_latch_binding_released,
#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA)
    // 引数なしの behavior として ZMK Studio から割り当てられるようにする
    .get_parameter_metadata = zmk_behavior_get_empty_param_metadata,
#endif // IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA)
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

/* 次の 3 つは入力スレッドで書き、システムワークキューで読む */
/* クリックを押した: この番号までに待ちにしたものは、クリックに使った（大きいほうへだけ進める） */
static atomic_t click_pressed_seq;
/* クリックを離した: この番号までに待ちにしたものは、やめる（大きいほうへだけ進める） */
static atomic_t click_released_seq;
/* 処理し終えた LATCH_MARK_SYNC の番号 */
static atomic_t synced_seq;

static K_SEM_DEFINE(sync_sem, 0, 1);

/* 列を処理し終えるのを待つ時間の上限（ふつうは 1ms もかからない。入力スレッドが止まっていても、ここで
 * システムワークキューを止め続けないためのもの。切れたときは、その時点で分かっている範囲で決める） */
#define SYNC_TIMEOUT_MS 10

/* 次のキーを待っているものがあるか */
static bool any_pending(void) {
    for (size_t i = 0; i < ARRAY_SIZE(slots); i++) {
        if (slots[i].used && slots[i].state == STATE_PENDING) {
            return true;
        }
    }
    return false;
}

/* 入力の列を、ここまでに並んだクリックまで処理し終えるのを待つ（次のキーを待っているものがあるときだけ。
 * システムワークキューから呼ぶ。待っているものがなければ、クリックとの前後は要らない） */
static void sync_clicks(void) {
    static uint32_t sync_seq;
    if (!any_pending() || !on_system_workqueue()) {
        return;
    }
    const uint32_t seq = ++sync_seq;
    put_mark(LATCH_MARK_SYNC, seq);
    const k_timepoint_t end = sys_timepoint_calc(K_MSEC(SYNC_TIMEOUT_MS));
    while ((uint32_t)atomic_get(&synced_seq) != seq) {
        if (k_sem_take(&sync_sem, sys_timepoint_timeout(end)) != 0) {
            LOG_WRN("Latch: input queue did not catch up");
            return;
        }
    }
}

static void advance_seq(atomic_t *target, uint32_t seq) {
    if (!seq_reached((uint32_t)atomic_get(target), seq)) {
        atomic_set(target, (atomic_val_t)seq);
    }
}

/* 次のキーを待っている slot を、クリックに使ったか（待ちにした後で押したクリックがある） */
static bool used_by_click(const struct latch_slot *slot) {
    return slot->state == STATE_PENDING &&
           seq_reached((uint32_t)atomic_get(&click_pressed_seq), slot->arm_seq);
}

/* クリックを離した: そのボタンを押す前から次のキーを待っていたものをやめる（クリックに使った）。
 * クリックの後で待ちにしたものは、やめない */
static void click_work_handler(struct k_work *work) {
    const int64_t now = k_uptime_get();
    const uint32_t released = (uint32_t)atomic_get(&click_released_seq);
    for (size_t i = 0; i < ARRAY_SIZE(slots); i++) {
        if (slots[i].used && !slots[i].busy && slots[i].state == STATE_PENDING &&
            seq_reached(released, slots[i].arm_seq)) {
            set_off(&slots[i], now);
        }
    }
}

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
        return;
    }
    advance_seq(&click_released_seq, press_seq[button]);
    k_work_submit(&click_work);
}

INPUT_CALLBACK_DEFINE(MKP_DEV, latch_mkp_input_callback);

#else

static bool used_by_click(const struct latch_slot *slot) { return false; }

#endif // LATCH_WATCH_CLICKS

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
        if (is_mod(kc->usage_page, kc->keycode) || alt_code_is_own_event(kc)) {
            return ZMK_EV_EVENT_BUBBLE;
        }
        // この後で出来事を通し直すことがある（通し直すと元の出来事は使えない）ので、写しを見る
        const struct zmk_keycode_state_changed ev = *kc;
        if (ev.state) {
            sync_clicks();
        }
        bool end_after_key_up = false;
        for (size_t i = 0; i < ARRAY_SIZE(slots); i++) {
            struct latch_slot *slot = &slots[i];
            // busy: 中のキーが自分で送ったキー入力（次のキーではない）
            if (!slot->used || slot->busy) {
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
            return ZMK_EV_EVENT_BUBBLE;
        }
        sync_clicks();
        // 使った後（使ったキー・クリックを離す前）に、別のキー位置が押された: その処理より先にやめる。
        // キーコードを送らないもの（クリックなど）にも、2 つ目にはかからない。トラックパッドのタップ・クリックも
        // キー位置の出来事として届く（position_relay.c がシステムワークキューに回した後で、ここに届く）
        for (size_t i = 0; i < ARRAY_SIZE(slots); i++) {
            struct latch_slot *slot = &slots[i];
            if (slot->used && !slot->busy && (slot->state == STATE_APPLIED || used_by_click(slot))) {
                end_oneshot(slot, pos->timestamp);
            }
        }
        return ZMK_EV_EVENT_BUBBLE;
    }
    const struct zmk_layer_state_changed *ly = as_zmk_layer_state_changed(eh);
    if (ly != NULL) {
        if (ly->state) {
            return ZMK_EV_EVENT_BUBBLE;
        }
        for (size_t i = 0; i < ARRAY_SIZE(slots); i++) {
            struct latch_slot *slot = &slots[i];
            // 解除の出来事でも、まだ有効なら終えない（固定したレイヤーは、&to などで解除されても固定の listener が
            // 有効にし直す。listener の呼ばれる順番に頼らないように、固定しているかも見る）
            if (slot->used && slot->release_with_layer && slot->layer == ly->layer &&
                (slot->state != STATE_OFF || slot->busy) && !zmk_keymap_layer_active(ly->layer) &&
                !layer_lock_is_locked(ly->layer)) {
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


#define LATCH_INST(n)                                                                              \
    BUILD_ASSERT(DT_INST_PROP_LEN(n, bindings) == 1, "latch: bindings must have exactly one key"); \
    BUILD_ASSERT(DT_INST_PROP(n, mode) == LATCH_ONESHOT || !DT_INST_PROP(n, lock_on_repeat),       \
                 "latch: lock-on-repeat is only for mode = <LATCH_ONESHOT>");                      \
    BUILD_ASSERT(DT_INST_PROP(n, mode) != LATCH_OFF || !DT_INST_PROP(n, release_with_layer),       \
                 "latch: release-with-layer has no effect with mode = <LATCH_OFF>");               \
    static const struct behavior_latch_config behavior_latch_config_##n = {                        \
        .binding = ZMK_KEYMAP_EXTRACT_BINDING(0, DT_DRV_INST(n)),                                  \
        .mode = DT_INST_PROP(n, mode),                                                             \
        .lock_on_repeat = DT_INST_PROP(n, lock_on_repeat),                                         \
        .release_with_layer = DT_INST_PROP(n, release_with_layer),                                 \
    };                                                                                             \
    BEHAVIOR_DT_INST_DEFINE(n, NULL, NULL, NULL, &behavior_latch_config_##n, POST_KERNEL,          \
                            CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, &behavior_latch_driver_api);

DT_INST_FOREACH_STATUS_OKAY(LATCH_INST)

#endif // DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT)
