/*
 * トラックパッドをキー操作に変える入力処理 (zmk,input-processor-tp-keys)。
 *
 * トラックパッドのモードのキー（zmk,behavior-tp。&tp TP_ARROW など）で、動きをキーに変えるモードを押している間だけ、トラックパッドの動きを
 * カーソル・スクロールの代わりに、決めておいたキー（behavior）の入力に変える。押していない間は何もせず通す。
 * トラックパッドのリスナーの入力処理の並びの、基準の角度（zmk,input-processor-tp-angle）のすぐ後に入れる
 * （回しているときは、動きの量を、入力の値ではなく tp_angle_exact から受け取る。組の最後の入力で、その組の全部。
 * 捨てた動きは tp_angle_discard で知らせ、基準の角度が流す残り（tp_angle_is_leftover）は、そのまま通す）。
 * - タップ・ジェスチャー（BTN_0〜7。trackpad_key_behaviors がキー位置 52〜67 に変える）より前で、押している間の
 *   タップ・ジェスチャーを捨てる（矢印を出そうと軽く触れただけで、クリックにならないように）。捨てたボタンは
 *   「離した」も捨てる。押す前から押されていたボタンの「離した」は通す。
 * - 速度の調整（scaler）より前で、動きの量を、速度の設定に関係なく、生の値で数える。
 * - オートマウスレイヤーより前なので、変えた動きではマウスレイヤーはオンにならない。
 *
 * - 送るものは、モードの定義の表（子ノード）から、モードのキーを押したときに有効だったレイヤーと、動かした
 *   トラックパッドの左右で決める（resolve。表の書き方は tp_keys.h）。右は zmk,input-split で届くトラックパッド。
 * - 動かした量で送るモード（bindings が 8 つか 16）: 指を動かした量 step ごとに、その向きの binding を 1 回送る（矢印キー、ダイヤルなど）。
 *   向きは指を動かした向き（2 本指も、スクロールの向きではなく指の向き）。動き始めの向きで縦か横かを決め、
 *   指が触れ直す・離れるか、モードのキーを押す・離すまで変えない（斜めに動いても混ざらない）。
 *   16（8 方向）のときは、キーのある斜めの向き（&trans でない向き）へ動き始めたら、その斜めの線に決める（斜めの 1 回分は、
 *   線に沿った長さが step。逆向きにキーがなければ、そちらへ動かした分は捨てる）。キーのない斜めは、近いほうの縦・横になる。
 *   送るのが追いつかないとき、待っている分は MAX_PENDING_STEPS までにする（指を止めた後に長く出続けないように）。
 *   逆向きに動かしたら、まだ送っていない分は捨てる。
 * - 一筆書きのモード（strokes）: 1 本指で描いた向きの並び（最大 4 つ。斜めは、そのモードの strokes に書いた向きだけ見分ける）を覚え、指を離したとき（または先にキーを
 *   離したとき）に、並びが一致する binding を 1 回送る。どれにも一致しなければ何もしない。
 * - 指を離した後の慣性による動き（触れているかはドライバの INPUT_BTN_TOUCH で知る）は、キーにしない。
 *   変えた触れ方の後の慣性は、モードのキーを先に離していても捨てる（カーソルやスクロールが残って動かないように）。
 *   INPUT_BTN_TOUCH が一度も届いていないトラックパッドでは、慣性も動きとして数える。
 *   離れている間の動きが COAST_GAP_MS より長く途切れた後に届いたら、慣性ではなく、「触れた」が届かなかった
 *   （右のトラックパッドは分割の通信で取りこぼすことがある）新しい触れ方とみなし、次の INPUT_BTN_TOUCH まで
 *   触れているかわからない状態として扱う（その触れ方の間、ずっと慣性として扱って、動きを捨て続けないように）。
 *   離れてから COAST_MAX_MS より後の動きも同じ（慣性が途切れないうちに触れ直して「触れた」が届かなかったとき、
 *   ドライバの慣性の最長の時間で区切る。それまでの間は慣性として扱われる）。
 * - 「離れた」が届かなかったとき（右のトラックパッド）は、次の INPUT_BTN_TOUCH まで触れているとみなすので、
 *   離した後の慣性を指の動きとして扱う（モードのキーを押していると、キーに変わる。止まった指と慣性は見分けられない
 *   ので、時間では区切らない）。右との接続が切れたときは、右のトラックパッドは離れたとみなし、描きかけの一筆書きは
 *   捨てる（右のモードのキーが切断で離されたときも、描きかけの並びで送らない）。
 * - 2 本指でスクロールした後、1 本の指を残したまま止めると、ドライバはスクロールの慣性を送る（触れたままなので
 *   慣性と見分けられず、モードのキーを押していると、キーに変わる）。指をすべて離せば、慣性はキーにしない。
 *   カーソルとスクロールは別々に数える（一筆書きの後に 2 本指でスクロールしても、一筆書きの慣性は捨てる）。
 * - モードのキーを押したときのレイヤーが解除されたら（押したままでも）、そのモードは終わる（描きかけの
 *   一筆書きは送らずに捨てる）。トラックパッドが止まったままにならないように。
 * - INPUT_BTN_TOUCH は、見たあと常に止める（リスナーは使わず、通すと空のマウスのレポートを送るため。
 *   リスナーのレイヤーごとの上書き（子ノード）の中では STOP が伝わらないので、空のレポートが 1 回出る）。
 * - 捨てた動き・ボタンは、リスナーが何もしない入力（INPUT_EV_MSC、同期なし）に変えてから止める
 *   （ZMK_INPUT_PROC_STOP）。リスナーのレイヤーごとの上書き（子ノード。今は使っていない）の中では、STOP しても
 *   リスナー本体の集計・送信に進むため。
 * - ドライバが 1 組で送る動き（X と Y など）は、組の途中でモードが変わっても、組の最初と同じ扱いにする。
 *   組の続き（X の後の Y、横ホイールの後の縦ホイール）でない動きが届いたら、前の組の続き（同期つき）が
 *   届かなかったとみなして、新しい組にする。
 * - 2 本指のピンチ（BTN_7 と Ctrl＋ホイール）は考えていない（ドライバの設定でピンチを無効にしてある）。
 *
 * - 区画（zmk,tp-zones。一覧は tp_zones.c）: ドライバが触れ始めに 1 回送る位置（INPUT_EV_ABS の INPUT_ABS_X、続けて
 *   INPUT_ABS_Y。千分率。CONFIG_INPUT_IQS9151_REPORT_TOUCH_POSITION。「触れた」の直前に届く）が区画の中なら、その触れ方の間だけ、
 *   区画のモードを、そのトラックパッドだけで押しているのと同じにする（キーで押したモードより後に押した扱いなので、
 *   区画のモードが働く）。指を離したら、モードのキーを離したのと同じ（低速・スナップも戻す）。
 *   区画は、次に触れるまで覚えておき、その間に届くタップ・ジェスチャー（ドライバは、指を離した後にタップを送る）を、
 *   区画の bindings のキー（押してすぐ離す。Default のレイヤーで押したものとして渡す）に変える（&trans はそのまま通す）。
 *   位置が届かなかった触れ方（位置のない「触れた」）は、区画なし。位置の入力は、区画を使わないビルドでも、ここで止める
 *   （リスナーに通すと、カーソルの位置として扱われるため）。
 *
 * - 打鍵中の誤タッチ（keymap の表 zmk,tp-typing。tp_typing.c。表がなければ使わない）: 文字などのキー（キーボードの
 *   キーコード。修飾キーは除く）を押してから、表の時間（触れ始めたときのトラックパッドとレイヤーで引く。0 なら
 *   無視しない）のうちに始まった触れ方は、指を離して次に触れるまで、まるごと捨てる（動き・タップ・
 *   ジェスチャー・離した後の慣性・区画）。触れ方の始まりで決めるので、先に触れていた指は、後から打鍵しても止まらない
 *   （触れたままキーを押す操作はそのまま使える）。修飾キー・レイヤーのキー・モードのキー・マウスのボタンは打鍵に
 *   数えない（Ctrl を押しながらのクリック・スクロール、モードのキーを押しながらの操作のため）。トラックパッド由来の
 *   キー（タップ・ジェスチャーの位置 POS_TP_*、ここから送るキー）と、Alt コードの送信が自分で送るキーも数えない。
 *   打鍵の記録は typing_activity.c（Alt コードが送っている間に預かるキーも、押した時点で数えるために、
 *   Alt コードの listener より前に置いてある）。
 *   「触れた」が届かないトラックパッドでは、触れ方が分からないので、入力ごとに、直前の打鍵からの時間で捨てる。
 *
 * 入力処理は入力スレッドで呼ばれる。behavior はシステムワークキューで呼ぶ（自作の behavior は状態を
 * システムワークキューだけで触る前提のため）ので、送るものを列に預けてワークで送る。送るワークの予約も
 * システムワークキューだけで行う（入力スレッドから予約し直すと、押してから離すまでの待ち時間が飛ぶため）。
 * 押した behavior は、その binding を書いた表のレイヤー（既定ならモードのキーを押したときのレイヤー）と、モードの
 * キーの位置で呼ぶ（keymap のキーと同じく、&carry などが、そのレイヤーの解除で終わるように）。
 * まだ押していない分は、そのレイヤーが解除されていたら捨てる（解除の後に &carry を
 * 押し直して、Alt が押されたままにならないように）。動かした量で送る分は、そのモードのキーの押し方が
 * 終わっていても捨てる（一筆書きはキーを離して決めることがあるので捨てない）。押した分は必ず離す。
 */

#define DT_DRV_COMPAT zmk_input_processor_tp_keys

#include <stdlib.h>
#include <string.h>
#include <zephyr/device.h>
#include <zephyr/input/input.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <drivers/input_processor.h>

#include <zmk/behavior.h>
#include <zmk/event_manager.h>
#include <zmk/events/layer_state_changed.h>
#include <zmk/events/position_state_changed.h>
#include <zmk/keymap.h>

#include <dt-bindings/lalapad/tp_keys.h>

#include "cursor_slow.h"
#include "kana_output.h"
#include "layer_lock.h"
#include "scroll_snap_gate.h"
#include "split_link.h"
#include "tp_angle.h"
#include "tp_keys.h"
#include "tp_positions.h"
#include "tp_side.h"
#include "typing_activity.h"

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

#define TRANS_BEHAVIOR_NAME DEVICE_DT_NAME(DT_NODELABEL(trans))

/* 同時に押しておけるモードのキーの数（区画のモードの分を含む。トラックパッド 1 つに 1 つ） */
#define MAX_HELD_MODES 6
/* 区画のモード・タップ・ジェスチャーのキーを押すときに渡すキー位置（キーマップにない位置。左右で分ける） */
#define ZONE_POSITION(side) (ZMK_KEYMAP_LEN + 0x1000 + (side))
/* 区画のタップ・ジェスチャーのキーを、押してから離すまでの時間 */
#define ZONE_TAP_MS 10
/* 見分ける入力デバイス（トラックパッド）の数 */
#define MAX_SLOTS 4
/* 一筆書きで覚える向きの数（dt-bindings/lalapad/tp_keys.h の TP_STROKE4 まで） */
#define MAX_STROKE_LEN 4
/* strokes の向きの値（TP_UP など）は、向きの番号（TP_KEYS_UP など）に 1 を足したもの（track_stroke） */
BUILD_ASSERT(TP_UP == TP_KEYS_UP + 1 && TP_DOWN == TP_KEYS_DOWN + 1 && TP_LEFT == TP_KEYS_LEFT + 1 &&
                 TP_RIGHT == TP_KEYS_RIGHT + 1 && TP_UP_RIGHT == TP_KEYS_UP_RIGHT + 1 &&
                 TP_DOWN_RIGHT == TP_KEYS_DOWN_RIGHT + 1 && TP_UP_LEFT == TP_KEYS_UP_LEFT + 1 &&
                 TP_DOWN_LEFT == TP_KEYS_DOWN_LEFT + 1,
             "stroke directions must be the direction indexes plus one");
/* 送るのを待っておける数 */
#define QUEUE_LEN 16
/* 動かした量で送る分のうち、待っておける数 */
#define MAX_PENDING_STEPS 8
/* 離れている間の動きがこれより長く途切れたら、慣性ではない（ドライバの慣性は、続けて送られる） */
#define COAST_GAP_MS 300
/* 離れてからこれより長くたった動きも、慣性ではない（ドライバの慣性は最長 3000 ms。*_INERTIA_MAX_DURATION_MS） */
/* （ドライバは慣性の時間を少し多めに数え、送るのも少し遅れるので、余裕を足す） */
#define COAST_MAX_MS (3000 + COAST_GAP_MS)
/* 1 回の入力で数える回数の上限（大きな値が届いても、待っておける数を超えて数えない） */
#define MAX_STEPS_PER_EVENT MAX_PENDING_STEPS
/* 捨てるタップ・ジェスチャー（INPUT_BTN_0〜7） */
#define NUM_BUTTONS 8
/* 打鍵中の誤タッチを無視する時間の表（zmk,tp-typing。tp_typing.c）があるか */
#define TYPING_ENABLED IS_ENABLED(CONFIG_ZMK_TP_TYPING)

struct held_mode {
    const struct tp_keys_mode *mode;
    /* このトラックパッドだけで働く（区画のモード。NULL なら、どのトラックパッドでも） */
    const struct device *only_dev;
    int layer;
    uint32_t position;
    /* 押すたびに変わる番号（同じキーを離してすぐ押し直したとき、前の押し方の分と見分ける） */
    uint32_t seq;
    /* 押したときに有効だったレイヤー（zmk_keymap_layer_state。どの表を使うかを決める。resolve） */
    zmk_keymap_layers_state_t layer_state;
    /* MOTION: 左右それぞれ、1 本指・2 本指の、送るものがある向き（BIT(TP_KEYS_UP) など。0 なら、そちらは変えずに
     * 通す。斜めは、ここにビットのある向きだけ見分ける） */
    uint8_t cursor_dirs[TP_KEYS_SIDES];
    uint8_t scroll_dirs[TP_KEYS_SIDES];
};

/* 動かした量で送るモードで、決めた線（横・縦・右上がり・右下がり）。指が触れ直す・離れるか、モードが変わるまで変えない */
enum line_lock { LINE_NONE, LINE_X, LINE_Y, LINE_RISE, LINE_FALL };

struct axis_acc {
    /* 線を決める前: 動かした量 */
    int32_t x, y;
    enum line_lock line;
    /* 線を決めた後: その線に沿って動かした量（斜めの線は、x と y の和・差。1.414 倍の目盛り） */
    int32_t along;
};

struct slot {
    /* この入力デバイスの分（NULL なら空き） */
    const struct device *dev;
    /* 左右のどちらのトラックパッドか（TP_KEYS_SIDE_*。表の left-bindings・right-bindings のどちらを使うか） */
    uint8_t side;
    /* INPUT_BTN_TOUCH が届いたことがあるか、いま触れているか */
    bool touch_known;
    bool touching;
    /* 今の触れ方（指を離した後の慣性を含む）で、カーソル・スクロールの動きをキーに変えたか */
    bool converted_cursor;
    bool converted_scroll;
    /* 離れている間に最後に動きを受け取った時刻（慣性が途切れたかを見る）と、離れた時刻 */
    uint32_t last_coast_ms;
    uint32_t released_ms;
    /* 捨てたタップ・ジェスチャーのボタン（「離した」も捨てる。押すたびに決め直す） */
    uint8_t buttons_dropped;
    /* 打鍵中の誤タッチ: 今の触れ方（次に触れるまで）を捨てる。reject_fresh は、位置が届いたときに決めた
     * （次の「触れた」では決め直さない） */
    bool rejected;
    bool reject_fresh;
    /* 区画: 今の触れ方（指を離した後、次に触れるまでを含む）が始まった区画（NULL なら区画なし） */
    const struct tp_keys_zone *zone;
    /* 位置が届いて、まだ「触れた」が届いていない（次の「触れた」は、この位置の触れ方） */
    bool zone_fresh;
    /* 位置の X が届いて、Y を待っている（Y が届いたら、触れ始めの位置が決まる） */
    bool pos_x_valid;
    uint16_t pos_x;
    /* 区画のモードを働かせている（指を離すまで）。zone_seq は、押したことにしたモードの seq（キーを送らないモードは 0） */
    bool zone_on;
    uint32_t zone_seq;
    /* 同期（sync）のない動きを受け取った後で、同じ組の続きを待っているか、その組を捨てているか
     * （ドライバは X と Y、横と縦のホイールを 1 組で送る。組の途中でモードが変わっても、組ごとに同じ扱いにする） */
    bool in_frame;
    bool frame_dropped;
    /* 組の最初の動きの種類（INPUT_REL_*） */
    uint16_t frame_code;
    /* 最後に見たモードの切り替えの回数（変わったら、たまった量を捨てる） */
    uint32_t gen;
    struct axis_acc cursor;
    struct axis_acc scroll;

    /* 一筆書き: 描いているモード（mode が NULL なら描いていない） */
    struct held_mode stroke;
    int32_t sx, sy;
    uint16_t code;
    uint8_t len;
    uint8_t last_dir;
    bool overflow;
};

struct action {
    const struct zmk_behavior_binding *binding;
    int layer;
    uint32_t position;
    /* 送るきっかけになったモードのキーの押し方（held_mode の seq） */
    uint32_t seq;
    uint16_t tap_ms;
    /* 動かした量で送る分（そのキーを押している間だけ送る。待っておける数を限る） */
    bool motion;
    /* 動かした量で送る分の、動かしたトラックパッド（区画のモードに変わったとき、そのトラックパッドの分だけ捨てる） */
    const struct device *dev;
    /* 区画のタップ・ジェスチャーのキー（クリックなど。押すときに、IME の状態がわからなくなったと知らせる） */
    bool pointer;
};

/* 以下はすべて lock で守る（入力スレッドとシステムワークキューから触る） */
static struct k_spinlock lock;
static struct held_mode held[MAX_HELD_MODES];
static size_t held_len;
static uint32_t press_seq;
static uint32_t gen;
static struct slot slots[MAX_SLOTS];
static struct action queue[QUEUE_LEN];
static size_t queue_len;

/* 右との接続が切れたために出た、右のキーの「離した」か（ZMK は切断の知らせで、右で押されていたキーを離す。
 * 右のトラックパッドの位置（55〜57・63〜67）は position_relay が親機の出来事として離す） */
static bool released_by_split_loss(const struct zmk_behavior_binding_event *event) {
#if WATCH_SPLIT_LINK
    // 切断の後に ZMK・position_relay が出す「離した」は、切断のコールバックの後にシステムワークキューで処理され、
    // つながり直した後の区切りの合図（入力スレッド）が処理されるより前なので、印が立っている
    return split_link_input_lost() && (event->source != ZMK_POSITION_STATE_CHANGE_SOURCE_LOCAL ||
                                       tp_position_is_right(event->position));
#else
    ARG_UNUSED(event);
    return false;
#endif
}

/* 列がいっぱいで捨てた数（ログ用） */
static uint32_t dropped;

/* ---- 以下はロックを取った状態で呼ぶ ---- */

/* &trans（または送るものなし。resolve の NULL） */
static bool is_trans(const struct zmk_behavior_binding *b) {
    return b == NULL || b->behavior_dev == NULL || strcmp(b->behavior_dev, TRANS_BEHAVIOR_NAME) == 0;
}

/* layers に id を書いた表（なければ NULL） */
static const struct tp_keys_table *table_for_layer(const struct tp_keys_mode *mode,
                                                   zmk_keymap_layer_id_t id) {
    for (size_t t = 0; t < mode->num_tables; t++) {
        for (size_t i = 0; i < mode->tables[t].num_layers; i++) {
            if (mode->tables[t].layers[i] == id) {
                return &mode->tables[t];
            }
        }
    }
    return NULL;
}

/* 表の index 番目に送るもの。モードのキーを押したときに有効だったレイヤーを上から見て、そのレイヤーの表を使う。
 * &trans なら下のレイヤーの表、最後に既定（layers のない表）を見る。どれも &trans なら NULL。
 * *layer には、送るときのレイヤー（表のレイヤー。既定ならモードのキーを押したレイヤー）を入れる
 * （keymap のキーと同じく、そのレイヤーの解除で &carry などが終わり、まだ送っていない分は捨てる） */
static const struct zmk_behavior_binding *resolve(const struct held_mode *hm, uint8_t side,
                                                  size_t index, int *layer) {
    const struct tp_keys_mode *mode = hm->mode;
    const zmk_keymap_layer_id_t def = zmk_keymap_layer_default();
    for (int i = ZMK_KEYMAP_LAYERS_LEN - 1; i >= 0; i--) {
        const zmk_keymap_layer_id_t id = zmk_keymap_layer_index_to_id(i);
        if (id >= 32 || (!(hm->layer_state & BIT(id)) && id != def)) {
            continue;
        }
        const struct tp_keys_table *t = table_for_layer(mode, id);
        if (t != NULL && !is_trans(&t->sides[side][index])) {
            *layer = id;
            return &t->sides[side][index];
        }
    }
    for (size_t t = 0; t < mode->num_tables; t++) {
        const struct tp_keys_table *table = &mode->tables[t];
        if (table->num_layers == 0 && !is_trans(&table->sides[side][index])) {
            *layer = hm->layer;
            return &table->sides[side][index];
        }
    }
    return NULL;
}

/* 表の first からの向き（モードの向きの数だけ）のうち、送るものがある向き（BIT(TP_KEYS_UP) など） */
static uint8_t dirs_with_keys(const struct held_mode *hm, uint8_t side, size_t first) {
    uint8_t dirs = 0;
    for (uint8_t i = 0; i < hm->mode->dirs; i++) {
        int layer;
        if (resolve(hm, side, first + i, &layer) != NULL) {
            dirs |= BIT(i);
        }
    }
    return dirs;
}

/* 押したモード（mode・layer・layer_state を入れた後）の、動きの変え方を決めておく（表は、押したときのレイヤーで
 * 決まるので、押している間は変わらない） */
static void prepare_held(struct held_mode *hm) {
    if (hm->mode->kind != TP_KEYS_KIND_MOTION) {
        return;
    }
    for (uint8_t side = 0; side < TP_KEYS_SIDES; side++) {
        // 表の並び: 1 本指の分、続けて 2 本指の分
        hm->cursor_dirs[side] = dirs_with_keys(hm, side, 0);
        hm->scroll_dirs[side] = dirs_with_keys(hm, side, hm->mode->dirs);
    }
}

/* (x, y)（右・下が正）だけ動かしたら、1 つの向きとして数えるか。斜めを見分けるときは、斜めに動かした量でも数える
 * （縦・横だけで数えると、斜めは 1.4 倍動かさないと数えない） */
static bool moved_enough(int32_t x, int32_t y, uint16_t step, uint8_t diagonals) {
    const int32_t ax = abs(x), ay = abs(y);
    return MAX(ax, ay) >= step || (diagonals != 0 && (ax + ay) * 181 / 256 >= step);
}

/* (x, y)（右・下が正）の向き（TP_KEYS_UP など）。斜めは、diagonals にビットのある向きだけ見分ける。それ以外の斜めは、
 * 近いほうの縦・横にする（斜めとみなすのは、縦・横から 22.5 度より離れた向き。tan 22.5° ≒ 5/12） */
static uint8_t direction_of(int32_t x, int32_t y, uint8_t diagonals) {
    const int32_t ax = abs(x), ay = abs(y);
    if (MIN(ax, ay) * 12 > MAX(ax, ay) * 5) {
        const uint8_t dir = y < 0 ? (x > 0 ? TP_KEYS_UP_RIGHT : TP_KEYS_UP_LEFT)
                                  : (x > 0 ? TP_KEYS_DOWN_RIGHT : TP_KEYS_DOWN_LEFT);
        if ((diagonals & BIT(dir)) != 0) {
            return dir;
        }
    }
    if (ax >= ay) {
        return x > 0 ? TP_KEYS_RIGHT : TP_KEYS_LEFT;
    }
    return y > 0 ? TP_KEYS_DOWN : TP_KEYS_UP;
}

/* dev のトラックパッドで働くモード（最後に押したもの。dev が NULL なら、どのトラックパッドでも働くものだけ） */
static const struct held_mode *active_mode(const struct device *dev) {
    for (size_t i = held_len; i > 0; i--) {
        if (held[i - 1].only_dev == NULL || held[i - 1].only_dev == dev) {
            return &held[i - 1];
        }
    }
    return NULL;
}

static bool is_held(uint32_t seq) {
    for (size_t i = 0; i < held_len; i++) {
        if (held[i].seq == seq) {
            return true;
        }
    }
    return false;
}

static void remove_held(size_t i) {
    memmove(&held[i], &held[i + 1], (held_len - i - 1) * sizeof(held[0]));
    held_len--;
    gen++;
}

static void remove_queued(size_t i) {
    memmove(&queue[i], &queue[i + 1], (queue_len - i - 1) * sizeof(queue[0]));
    queue_len--;
}

/* 送る列から、動かした量で送る分（まだ送っていないもの）を捨てる。dev が NULL なら全部、そうでなければ、
 * そのトラックパッドで動かした分だけ（もう押したキーの「離す」は、列ではなく送る側が持っているので、そのまま出る） */
static void drop_queued_motion(const struct device *dev) {
    for (size_t i = queue_len; i > 0; i--) {
        if (queue[i - 1].motion && (dev == NULL || queue[i - 1].dev == dev)) {
            remove_queued(i - 1);
        }
    }
}

/* 送る列に足す。足したら true。motion は、dev のトラックパッドを動かした量で送る分か（そうでなければ dev は NULL） */
static bool enqueue(const struct held_mode *hm, const struct zmk_behavior_binding *b, int layer,
                    bool motion, const struct device *dev) {
    if (!motion && is_trans(b)) {
        return false;
    }
    if (motion) {
        // 違う向き（または違う押し方）の分が待っていたら捨てる。同じ向きの分は MAX_PENDING_STEPS まで。
        // &trans の向きに動かしたときも、ほかの向きの待っている分は捨てる（下で、足さずに戻る）
        size_t pending = 0;
        bool other = false;
        for (size_t i = 0; i < queue_len; i++) {
            if (queue[i].motion) {
                pending++;
                other |= queue[i].binding != b || queue[i].seq != hm->seq;
            }
        }
        if (other) {
            drop_queued_motion(NULL);
            pending = 0;
        }
        if (is_trans(b) || pending >= MAX_PENDING_STEPS) {
            return false;
        }
    }
    if (queue_len >= QUEUE_LEN) {
        dropped++;
        return false;
    }
    queue[queue_len++] = (struct action){
        .binding = b,
        .layer = layer,
        .position = hm->position,
        .seq = hm->seq,
        .tap_ms = hm->mode->tap_ms,
        .motion = motion,
        .dev = dev,
    };
    return true;
}

static void reset_stroke(struct slot *s) {
    s->stroke.mode = NULL;
    s->sx = s->sy = 0;
    s->code = 0;
    s->len = 0;
    s->last_dir = 0;
    s->overflow = false;
}

/* 描いた並びに一致するものを送り、一筆書きを終える。送るものを足したら true */
static bool finish_stroke(struct slot *s) {
    const struct tp_keys_mode *mode = s->stroke.mode;
    bool queued = false;
    if (mode != NULL && s->len > 0 && !s->overflow) {
        for (size_t i = 0; i < mode->num_bindings; i++) {
            if (mode->strokes[i] == s->code) {
                int layer;
                const struct zmk_behavior_binding *b = resolve(&s->stroke, s->side, i, &layer);
                if (b != NULL) {
                    queued = enqueue(&s->stroke, b, layer, false, NULL);
                }
                break;
            }
        }
    }
    reset_stroke(s);
    return queued;
}

/* ---- 送る（システムワークキュー） ---- */

static struct action current;
static bool current_pressed;

/* 打鍵中の誤タッチ: s のトラックパッドに今触れ始めたら、捨てる触れ方か（打鍵してから、表の時間のうちか。時間は、
 * トラックパッドと今のレイヤーで引く: tp_typing.c。打鍵の記録は typing_activity.c。入力スレッドからも呼ぶ） */
static bool typing_recent(const struct slot *s) {
    const uint32_t ms = tp_typing_ignore_ms(s->side);
    return ms != 0 && typing_activity_within(ms);
}

static void invoke(const struct action *a, bool pressed) {
    struct zmk_behavior_binding_event event = {
        .layer = a->layer,
        .position = a->position,
        .timestamp = k_uptime_get(),
#if IS_ENABLED(CONFIG_ZMK_SPLIT)
        .source = ZMK_POSITION_STATE_CHANGE_SOURCE_LOCAL,
#endif
    };
    if (pressed && a->pointer) {
        // 区画のタップ・ジェスチャーのキー: トラックパッドのクリック・ジェスチャーのキー位置（52〜67）を押したときと
        // 同じく、IME の状態がわからなくなったものとして扱う（キー位置の出来事を通らないので、ここで知らせる）
        kana_output_pointer_used();
    }
    // ここから送るキーは、打鍵に数えない（すぐに出るキーコードだけ見分けられる。マクロなど、後から出る分は数える）
    typing_activity_exclude(true);
    zmk_behavior_invoke_binding(a->binding, event, pressed);
    typing_activity_exclude(false);
}

/* 送ってよい次の分を取り出す。なければ false */
static bool next_action(struct action *out) {
    while (true) {
        k_spinlock_key_t key = k_spin_lock(&lock);
        if (queue_len == 0) {
            k_spin_unlock(&lock, key);
            return false;
        }
        *out = queue[0];
        remove_queued(0);
        const bool held_ok = !out->motion || is_held(out->seq);
        k_spin_unlock(&lock, key);
        if (held_ok && zmk_keymap_layer_active(out->layer)) {
            return true;
        }
    }
}

/* 1 回ごとに「押す → tap_ms → 離す → tap_ms → 次を押す」 */
static void runner_work_cb(struct k_work *work);
static K_WORK_DELAYABLE_DEFINE(runner_work, runner_work_cb);

static void runner_work_cb(struct k_work *work) {
    if (current_pressed) {
        invoke(&current, false);
        current_pressed = false;
        // 次を押す前に必ず待つ（この間に届いた分も、この予約で送る）
        k_work_schedule(&runner_work, K_MSEC(current.tap_ms));
        return;
    }
    if (!next_action(&current)) {
        return;
    }
    invoke(&current, true);
    current_pressed = true;
    k_work_schedule(&runner_work, K_MSEC(current.tap_ms));
}

/* 送っていなければ送り始める（システムワークキュー。送っている途中なら、その予約のまま続けて送る） */
static void kick_work_cb(struct k_work *work) {
    k_spinlock_key_t key = k_spin_lock(&lock);
    const uint32_t n = dropped;
    dropped = 0;
    k_spin_unlock(&lock, key);
    if (n > 0) {
        LOG_WRN("Trackpad keys: queue full, dropped %u", n);
    }

    if (!current_pressed && !k_work_delayable_is_pending(&runner_work)) {
        k_work_schedule(&runner_work, K_NO_WAIT);
    }
}

static K_WORK_DEFINE(kick_work, kick_work_cb);

/* ---- モードのキー（システムワークキュー） ---- */

void tp_keys_mode_pressed(const struct tp_keys_mode *mode,
                          const struct zmk_behavior_binding_event *event) {
    bool full = false;
    k_spinlock_key_t key = k_spin_lock(&lock);
    if (held_len < MAX_HELD_MODES) {
        struct held_mode *hm = &held[held_len++];
        *hm = (struct held_mode){
            .mode = mode,
            .layer = event->layer,
            .position = event->position,
            .seq = ++press_seq,
            .layer_state = zmk_keymap_layer_state(),
        };
        prepare_held(hm);
        gen++;
        // 前のモードで動かした量で送るはずだった、まだ送っていない分は捨てる（後から押したモードが働いている間に、
        // 前のモードの矢印などが送られ続けないように）
        drop_queued_motion(NULL);
        // 描きかけの一筆書きは捨てる（後から押したモードが働くので、前のモードで描いた分を、指を離したときに
        // 送らないように）
        for (size_t i = 0; i < MAX_SLOTS; i++) {
            if (slots[i].stroke.mode != NULL) {
                reset_stroke(&slots[i]);
            }
        }
    } else {
        full = true;
    }
    k_spin_unlock(&lock, key);

    if (full) {
        LOG_WRN("Trackpad keys: too many mode keys held");
    }
}

void tp_keys_mode_released(const struct tp_keys_mode *mode,
                           const struct zmk_behavior_binding_event *event) {
    bool queued = false;
    k_spinlock_key_t key = k_spin_lock(&lock);
    for (size_t i = held_len; i > 0; i--) {
        if (held[i - 1].mode == mode && held[i - 1].position == event->position) {
            const uint32_t seq = held[i - 1].seq;
            remove_held(i - 1);
            // 指より先にキーを離したら、そこまでに描いた並びで決める。右との接続が切れて離されたときは、
            // 描きかけのまま捨てる（離そうとして離したのではないので、途中の並びで送らない）
            const bool discard = released_by_split_loss(event);
            for (size_t j = 0; j < MAX_SLOTS; j++) {
                if (slots[j].stroke.mode != NULL && slots[j].stroke.seq == seq) {
                    if (discard) {
                        reset_stroke(&slots[j]);
                    } else {
                        queued |= finish_stroke(&slots[j]);
                    }
                }
            }
            break;
        }
    }
    k_spin_unlock(&lock, key);

    if (queued) {
        k_work_submit(&kick_work);
    }
}

/* レイヤーが解除されたら、そのレイヤーで押したモードを終える（描きかけの一筆書きは捨てる。システムワークキュー） */
static int tp_keys_layer_listener(const zmk_event_t *eh) {
    const struct zmk_layer_state_changed *ev = as_zmk_layer_state_changed(eh);
    if (ev == NULL || ev->state) {
        return ZMK_EV_EVENT_BUBBLE;
    }
    k_spinlock_key_t key = k_spin_lock(&lock);
    for (size_t i = held_len; i > 0; i--) {
        // 固定したレイヤーは、&to などで解除されても固定の listener が有効にし直す（listener の呼ばれる順番に
        // 頼らないように、固定しているかも見る）
        if (!zmk_keymap_layer_active(held[i - 1].layer) && !layer_lock_is_locked(held[i - 1].layer)) {
            const uint32_t seq = held[i - 1].seq;
            remove_held(i - 1);
            for (size_t j = 0; j < MAX_SLOTS; j++) {
                if (slots[j].stroke.mode != NULL && slots[j].stroke.seq == seq) {
                    reset_stroke(&slots[j]);
                }
            }
        }
    }
    k_spin_unlock(&lock, key);
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(tp_keys, tp_keys_layer_listener);
ZMK_SUBSCRIPTION(tp_keys, zmk_layer_state_changed);

/* ---- 入力処理（入力スレッド。以下もロックを取った状態で呼ぶ） ---- */

static void reset_motion(struct slot *s) {
    s->cursor = (struct axis_acc){0};
    s->scroll = (struct axis_acc){0};
}

static struct slot *find_slot(const struct device *dev) {
    for (size_t i = 0; i < MAX_SLOTS; i++) {
        if (slots[i].dev == dev) {
            return &slots[i];
        }
    }
    for (size_t i = 0; i < MAX_SLOTS; i++) {
        if (slots[i].dev == NULL) {
            slots[i].dev = dev;
            slots[i].side = tp_side_of(dev);
            return &slots[i];
        }
    }
    return NULL;
}

/* 線ごとの、正の向き・負の向き（TP_KEYS_UP など）と、(x, y) をその線に沿った量にしたもの */
static const struct {
    uint8_t pos, neg;
} line_dirs[] = {
    [LINE_X] = {TP_KEYS_RIGHT, TP_KEYS_LEFT},
    [LINE_Y] = {TP_KEYS_DOWN, TP_KEYS_UP},
    [LINE_RISE] = {TP_KEYS_UP_RIGHT, TP_KEYS_DOWN_LEFT},
    [LINE_FALL] = {TP_KEYS_DOWN_RIGHT, TP_KEYS_UP_LEFT},
};

static int32_t along_line(enum line_lock line, int32_t x, int32_t y) {
    switch (line) {
    case LINE_X:
        return x;
    case LINE_Y:
        return y;
    case LINE_RISE:
        return x - y;
    default:
        return x + y;
    }
}

static enum line_lock line_of(uint8_t dir) {
    for (enum line_lock line = LINE_X; line <= LINE_FALL; line++) {
        if (line_dirs[line].pos == dir || line_dirs[line].neg == dir) {
            return line;
        }
    }
    return LINE_NONE;
}

/* 線（横・縦・斜め）を決めて、step ごとにその向きの binding を送る。dx・dy は指を動かした向き（右・下が正）。
 * s は動かしたトラックパッド、first は表の先頭（1 本指か 2 本指の分）、dirs は送るものがある向き。
 * 線は、動き始めの向きで決める: 斜めの向きに送るものがあれば斜めの線、なければ近いほうの縦・横。
 * frame_end は、ドライバが 1 組で送る動き（X と Y）の最後の入力か。斜めを見分けるときは、組の X・Y が
 * そろってから線を決める（X だけを見て、横の線に決めてしまわないように）。斜めを見分けないときは、
 * 今までどおり、入力 1 つごとに決める。送るものを足したら true */
static bool convert_motion(struct axis_acc *acc, int32_t dx, int32_t dy, uint16_t step,
                           const struct held_mode *hm, const struct slot *s, size_t first,
                           uint8_t dirs, bool frame_end) {
    if (acc->line == LINE_NONE) {
        acc->x += dx;
        acc->y += dy;
        const uint8_t diagonals = dirs & TP_KEYS_DIAGONALS;
        if ((diagonals != 0 && !frame_end) || !moved_enough(acc->x, acc->y, step, diagonals)) {
            return false;
        }
        acc->line = line_of(direction_of(acc->x, acc->y, diagonals));
        acc->along = along_line(acc->line, acc->x, acc->y);
    } else {
        // 決めた線に沿わない動きは捨てる
        acc->along += along_line(acc->line, dx, dy);
        // 斜めの線は、組の X・Y がそろってから送る（線に垂直な動きは、X の分と Y の分が打ち消し合う。
        // X だけで送ると、右上の後に左下、のように行き来する）
        if ((acc->line == LINE_RISE || acc->line == LINE_FALL) && !frame_end) {
            return false;
        }
    }

    // 斜めの線は、沿った量を 1.414 倍の目盛りで持っている（x と y の和・差）ので、1 回分も 1.414 倍にする
    const int32_t unit =
        acc->line == LINE_X || acc->line == LINE_Y ? step : MAX((int32_t)step * 181 / 128, 1);
    // &trans（NULL）の向きは、送らずにその分を捨てる（enqueue。ほかの向きの待っている分も捨てる）
    int neg_layer = hm->layer, pos_layer = hm->layer;
    const struct zmk_behavior_binding *neg =
        resolve(hm, s->side, first + line_dirs[acc->line].neg, &neg_layer);
    const struct zmk_behavior_binding *pos =
        resolve(hm, s->side, first + line_dirs[acc->line].pos, &pos_layer);
    bool queued = false;
    for (int i = 0; i < MAX_STEPS_PER_EVENT && acc->along >= unit; i++) {
        acc->along -= unit;
        queued |= enqueue(hm, pos, pos_layer, true, s->dev);
    }
    for (int i = 0; i < MAX_STEPS_PER_EVENT && acc->along <= -unit; i++) {
        acc->along += unit;
        queued |= enqueue(hm, neg, neg_layer, true, s->dev);
    }
    // 上限で打ち切った残りは捨てる（後からまとめて出ないように）
    if (abs(acc->along) >= unit) {
        acc->along = 0;
    }
    return queued;
}

static void track_stroke(struct slot *s, const struct held_mode *hm, int32_t dx, int32_t dy,
                         bool frame_end) {
    if (s->stroke.mode == NULL || s->stroke.seq != hm->seq) {
        reset_stroke(s);
        s->stroke = *hm;
    }
    s->sx += dx;
    s->sy += dy;
    // 斜めは、このモードの strokes のどれかに出てくる向きだけ見分ける（ほかは、近いほうの縦・横）
    // 斜めを見分けるときは、組（X と Y）がそろってから向きを決める（convert_motion と同じ）
    const uint8_t diagonals = hm->mode->stroke_diagonals;
    if ((diagonals != 0 && !frame_end) ||
        !moved_enough(s->sx, s->sy, hm->mode->stroke_step, diagonals)) {
        return;
    }
    // strokes の向きの値（TP_UP など）は、向きの番号（TP_KEYS_UP など）に 1 を足したもの
    const uint8_t dir = direction_of(s->sx, s->sy, diagonals) + 1;
    s->sx = s->sy = 0;
    if (dir == s->last_dir) {
        return;
    }
    s->last_dir = dir;
    if (s->len >= MAX_STROKE_LEN) {
        s->overflow = true;
        return;
    }
    s->code |= (uint16_t)dir << (4 * s->len);
    s->len++;
}

static bool split_slot_lost(const struct slot *s);

/* REL の入力。捨てるなら true。*queued は送るものを足したら true にする */
static bool handle_rel(struct slot *s, const struct input_event *event, bool *queued) {
    // 右との接続が切れている間に処理される右の動き（切れる前に届いていたもの）は、キーに変えない。
    // モードのキーを押していれば捨て、押していなければカーソル・スクロールとして通す
    // （切断より後に初めて使われる右の slot でも同じ。tp_keys_split_disconnected が触れていない状態にできないため）
    if (split_slot_lost(s)) {
        return active_mode(s->dev) != NULL;
    }
    // 指を動かした向き（右・下が正）。ドライバは、ホイールを指を下へ動かした量、
    // 横ホイールを指を左へ動かした量で送る
    int32_t dx = 0, dy = 0;
    bool is_cursor;
    switch (event->code) {
    case INPUT_REL_X:
        dx = event->value;
        is_cursor = true;
        break;
    case INPUT_REL_Y:
        dy = event->value;
        is_cursor = true;
        break;
    case INPUT_REL_WHEEL:
        dy = event->value;
        is_cursor = false;
        break;
    case INPUT_REL_HWHEEL:
        dx = -event->value;
        is_cursor = false;
        break;
    default:
        return false;
    }

    // 基準の角度で回しているときは、入力の値（回した量を、入力 1 つずつに載せ直したもの。1 組ぶん遅れることがある）
    // ではなく、組ごとに正確に回した量を数える（組の最後の入力で、その組の全部が届く。tp_angle.h）
    bool frame_end = event->sync;
    tp_angle_exact(event->dev, &dx, &dy, &frame_end);

    if (s->gen != gen) {
        s->gen = gen;
        reset_motion(s);
    }

    // 慣性（触れていない間の動き）か。途切れた後の動きは、「触れた」が届かなかった新しい触れ方とみなす
    if (s->touch_known && !s->touching) {
        const uint32_t now = k_uptime_get_32();
        if (now - s->last_coast_ms > COAST_GAP_MS || now - s->released_ms > COAST_MAX_MS) {
            // 触れているかわからない状態に戻す（次の INPUT_BTN_TOUCH で知り直す）。動きとして数える
            s->touch_known = false;
            s->converted_cursor = false;
            s->converted_scroll = false;
        } else {
            s->last_coast_ms = now;
        }
    }
    const bool coasting = s->touch_known && !s->touching;
    bool *converted = is_cursor ? &s->converted_cursor : &s->converted_scroll;
    const struct held_mode *hm = active_mode(s->dev);

    if (hm != NULL && hm->mode->kind == TP_KEYS_KIND_STROKE && is_cursor) {
        if (!coasting) {
            track_stroke(s, hm, dx, dy, frame_end);
            *converted = true;
        }
        return true;
    }
    if (hm != NULL && hm->mode->kind == TP_KEYS_KIND_MOTION &&
        (is_cursor ? hm->cursor_dirs[s->side] : hm->scroll_dirs[s->side]) != 0) {
        if (!coasting) {
            *queued |= is_cursor ? convert_motion(&s->cursor, dx, dy, hm->mode->cursor_step, hm,
                                                  s, 0, hm->cursor_dirs[s->side], frame_end)
                                 : convert_motion(&s->scroll, dx, dy, hm->mode->scroll_step, hm,
                                                  s, hm->mode->dirs, hm->scroll_dirs[s->side],
                                                  frame_end);
            *converted = true;
        }
        return true;
    }
    if (!coasting) {
        // モードのキーを離した後に、触れたままふつうに動かしたら、その後の慣性はふつうに通す
        *converted = false;
        return false;
    }
    // 変えた触れ方の後の慣性は、モードのキーを離していても捨てる
    return *converted;
}

/* KEY の入力（触れている／離れた、タップ・ジェスチャー）。捨てるなら true */
/* 右との接続が切れている間の、右のトラックパッドの分か */
static bool split_slot_lost(const struct slot *s) {
#if WATCH_SPLIT_LINK
    return split_link_input_lost() && s->side == TP_KEYS_SIDE_RIGHT;
#else
    ARG_UNUSED(s);
    return false;
#endif
}

/* 区画のモードを終える（働かせていなければ何もしない。区画そのものは覚えたまま） */
static void zone_end(struct slot *s) {
    if (!s->zone_on) {
        return;
    }
    s->zone_on = false;
    const struct tp_mode *mode = s->zone != NULL ? s->zone->mode : NULL;
    if (s->zone_seq != 0) {
        for (size_t i = held_len; i > 0; i--) {
            if (held[i - 1].seq == s->zone_seq) {
                remove_held(i - 1);
                break;
            }
        }
        s->zone_seq = 0;
    }
    if (mode != NULL && mode->scroll_snap) {
        scroll_snap_gate_hold_dev(s->dev, false);
    }
    if (mode != NULL && mode->cursor_slow) {
        cursor_slow_hold_dev(s->dev, false);
    }
}

/* 触れ始めの位置（千分率）が届いた: 区画を決めて、区画のモードを働かせる */
static void zone_begin(struct slot *s, uint16_t x, uint16_t y) {
    // 前の触れ方の「離れた」が届かなかったときのために、先に終える
    zone_end(s);
    s->zone_fresh = true;
    // 右との接続が切れている間に処理される右の位置（切れる前に届いていたもの）では、始めない
    s->zone = split_slot_lost(s) ? NULL : tp_zone_find(s->side, x, y);
    const struct tp_mode *mode = s->zone != NULL ? s->zone->mode : NULL;
    if (mode == NULL) {
        return;
    }
    s->zone_on = true;
    // 低速・スナップも、このトラックパッドだけ（モードのキーは、どのトラックパッドでも）
    if (mode->cursor_slow) {
        cursor_slow_hold_dev(s->dev, true);
    }
    if (mode->scroll_snap) {
        scroll_snap_gate_hold_dev(s->dev, true);
    }
    if (mode->keys == NULL) {
        return;
    }
    if (held_len >= MAX_HELD_MODES) {
        dropped++;
        return;
    }
    struct held_mode *hm = &held[held_len++];
    *hm = (struct held_mode){
        .mode = mode->keys,
        .only_dev = s->dev,
        // Default のレイヤーで押したものとして渡す（解除されないので、レイヤーの解除では終わらない）
        .layer = zmk_keymap_layer_default(),
        .position = ZONE_POSITION(s->side),
        .seq = ++press_seq,
        .layer_state = zmk_keymap_layer_state(),
    };
    prepare_held(hm);
    s->zone_seq = hm->seq;
    gen++;
    // このトラックパッドを前のモード（押したままのモードのキー）で動かした分で、まだ送っていないものは捨てる
    // （区画のモードが働いている間に、前のモードの矢印などが送られ続けないように。モードのキーを押したときと同じ。
    // 前のモードは押されたままなので、送る側の「押している間だけ送る」では止まらない）。
    // もう一方のトラックパッドは前のモードのままなので、その分は残す
    drop_queued_motion(s->dev);
    // このトラックパッドで描きかけの一筆書きは捨てる（区画のモードが働くので）
    if (s->stroke.mode != NULL) {
        reset_stroke(s);
    }
}

/* 打鍵中の誤タッチとして捨てる触れ方か */
static bool touch_rejected(const struct slot *s) {
    if (!TYPING_ENABLED) {
        return false;
    }
    // 触れ方が分からないトラックパッドでは、入力ごとに決める
    return s->touch_known ? s->rejected : typing_recent(s);
}

/* 動きを、打鍵中の誤タッチとして捨てるか。捨てている触れ方の後、離れている間の動きが途切れたら、「触れた」が届かなかった
 * 新しい触れ方とみなす（handle_rel と同じ見分け方。その触れ方を捨て続けないように） */
static bool reject_rel(struct slot *s) {
    if (!TYPING_ENABLED) {
        return false;
    }
    if (s->rejected && s->touch_known && !s->touching) {
        const uint32_t now = k_uptime_get_32();
        if (now - s->last_coast_ms > COAST_GAP_MS || now - s->released_ms > COAST_MAX_MS) {
            s->touch_known = false;
            s->rejected = false;
            s->converted_cursor = false;
            s->converted_scroll = false;
        } else {
            s->last_coast_ms = now;
        }
    }
    return touch_rejected(s);
}

static bool handle_key(struct slot *s, const struct input_event *event, bool *queued) {
    if (event->code == INPUT_BTN_TOUCH) {
        if (event->value != 0 && split_slot_lost(s)) {
            // 切れる前に届いていて、後から処理される右の「触れた」: 離れたとみなしたままにする（後に続く動きを、
            // 指の動きとしてキーに変えないように）
            return true;
        }
        if (event->value != 0) {
            // 位置が届かなかった触れ方（または、区画を使わないビルド）: 区画なし
            if (!s->zone_fresh) {
                zone_end(s);
                s->zone = NULL;
            }
            s->zone_fresh = false;
            // Y が届かなかった X を、次の触れ方に持ち越さない
            s->pos_x_valid = false;
            // 打鍵中の誤タッチ: 触れ方の始まりで決める（位置が先に届いていれば、そこで決めてある）
            if (!s->reject_fresh) {
                s->rejected = typing_recent(s);
            }
            s->reject_fresh = false;
        }
        s->touch_known = true;
        s->touching = event->value != 0;
        // 動きの組の途中で続きが届かなかったときに、前の組の扱いを持ち越さないように
        s->in_frame = false;
        s->frame_dropped = false;
        // 触れ始め・離れたときに、たまった量と縦横の決定を捨てる。離れたら一筆書きを決める
        reset_motion(s);
        if (s->touching) {
            s->converted_cursor = false;
            s->converted_scroll = false;
        } else {
            s->last_coast_ms = k_uptime_get_32();
            s->released_ms = s->last_coast_ms;
            // 区画のモードは、指を離したら終わる（モードのキーを離したのと同じ。区画そのものは、後から届く
            // タップ・ジェスチャーのために覚えておく）。描いていた一筆書きは、すぐ下で決める
            zone_end(s);
            *queued |= finish_stroke(s);
        }
        // リスナーは INPUT_BTN_TOUCH を使わない（同期つきなので、通すと空のマウスのレポートを毎回送る）。
        // オートマウスレイヤーは、触れているかを入力デバイスから直接受け取る
        return true;
    }
    if (event->code < INPUT_BTN_0 || event->code >= INPUT_BTN_0 + NUM_BUTTONS) {
        return false;
    }
    const uint8_t bit = BIT(event->code - INPUT_BTN_0);
    if (event->value) {
        // 押すたびに決め直す（前に捨てた押下の「離した」が届かなかったときに、後の「離した」を捨てないように）
        // 決める順番: 打鍵中の誤タッチ（捨てる）→ 区画のタップ・ジェスチャー（代わりのキー）→ キーを送るモード（捨てる）。
        // 区画のキーは、モードより先に見る（区画に mode と bindings の両方を書いたとき、区画のモードが働いている間や、
        // モードのキーを押している間でも、その区画のタップ・ジェスチャーのキーを出す）
        bool drop_button = touch_rejected(s);
        if (!drop_button && s->zone != NULL && s->zone->gestures != NULL &&
            !is_trans(&s->zone->gestures[event->code - INPUT_BTN_0])) {
            // 代わりのキーを押してすぐ離す（ボタンは捨てる）
            if (queue_len < QUEUE_LEN) {
                queue[queue_len++] = (struct action){
                    .binding = &s->zone->gestures[event->code - INPUT_BTN_0],
                    .layer = zmk_keymap_layer_default(),
                    .position = ZONE_POSITION(s->side),
                    .tap_ms = ZONE_TAP_MS,
                    .pointer = true,
                };
                *queued = true;
            } else {
                dropped++;
            }
            drop_button = true;
        }
        if (!drop_button) {
            drop_button = active_mode(s->dev) != NULL;
        }
        WRITE_BIT(s->buttons_dropped, event->code - INPUT_BTN_0, drop_button);
        return (s->buttons_dropped & bit) != 0;
    }
    if (s->buttons_dropped & bit) {
        s->buttons_dropped &= ~bit;
        return true;
    }
    return false;
}

static int tp_keys_handle_event(const struct device *dev, struct input_event *event,
                                uint32_t param1, uint32_t param2,
                                struct zmk_input_processor_state *state) {
    // 触れ始めの位置（X、続けて Y）。ほかの INPUT_EV_ABS は、このトラックパッドからは届かない
    const bool is_position = event->type == INPUT_EV_ABS &&
                             (event->code == INPUT_ABS_X || event->code == INPUT_ABS_Y);
    if (event->type != INPUT_EV_KEY && event->type != INPUT_EV_REL && !is_position) {
        return ZMK_INPUT_PROC_CONTINUE;
    }

    bool drop = false;
    bool queued = false;
    k_spinlock_key_t key = k_spin_lock(&lock);
    struct slot *s = find_slot(event->dev);
    if (is_position) {
        // 見たあと常に止める。X は覚えておき、Y が届いたら位置が決まる（X のない Y は、位置なしとして捨てる）
        if (s != NULL && event->code == INPUT_ABS_X) {
            s->pos_x = (uint16_t)CLAMP(event->value, 0, 1000);
            s->pos_x_valid = true;
        } else if (s != NULL && s->pos_x_valid) {
            s->pos_x_valid = false;
            s->rejected = typing_recent(s);
            s->reject_fresh = true;
            if (s->rejected) {
                // 打鍵中の誤タッチ: 区画も始めない
                zone_end(s);
                s->zone = NULL;
            } else {
                zone_begin(s, s->pos_x, (uint16_t)CLAMP(event->value, 0, 1000));
            }
        }
        drop = true;
    } else if (s != NULL && event->type == INPUT_EV_KEY) {
        drop = handle_key(s, event, &queued);
    } else if (s != NULL && tp_angle_is_leftover(event->dev)) {
        // 基準の角度が、前に通した動きの残りを流している: 組・触れ方に数えずに、そのまま通す
        drop = false;
    } else if (s != NULL) {
        // 組の続き（X の後の Y、横ホイールの後の縦ホイール）でなければ、前の組の続きが届かなかった。新しい組として扱う
        if (s->in_frame &&
            !((s->frame_code == INPUT_REL_X && event->code == INPUT_REL_Y) ||
              (s->frame_code == INPUT_REL_HWHEEL && event->code == INPUT_REL_WHEEL))) {
            s->in_frame = false;
        }
        if (!s->in_frame) {
            s->frame_code = event->code;
        }
        // 組の途中なら、組の最初の扱いに合わせる（通した組は続きも通し、捨てた組は続きも捨てる）
        if (s->in_frame && !s->frame_dropped) {
            drop = false;
        } else {
            drop = reject_rel(s) || handle_rel(s, event, &queued) || s->in_frame;
        }
        s->frame_dropped = drop;
        s->in_frame = !event->sync;
    }
    k_spin_unlock(&lock, key);

    if (queued) {
        k_work_submit(&kick_work);
    }
    if (!drop) {
        return ZMK_INPUT_PROC_CONTINUE;
    }
    // リスナーが何もしない入力（INPUT_EV_MSC）にして止める（レイヤーごとの上書きの中では STOP してもリスナー本体に
    // 進むため。動きは値を 0 にしてもスクロールの端数が足されることがあり、ボタンは値を 0 にすると「離した」になる）。
    // INPUT_BTN_TOUCH は書き換えずに止めるだけにする（レイヤーごとの上書きの中では空のレポートが 1 回出るが、害はない。
    // オートマウスレイヤーが入力デバイスから直接受け取る「触れている」を、呼ばれる順番に頼らずに守るため）
    if (event->type == INPUT_EV_REL) {
        // 基準の角度が、この動きの残りを後から流さないように
        tp_angle_discard(event->dev);
    }
    if (event->type == INPUT_EV_REL || event->code != INPUT_BTN_TOUCH) {
        event->type = INPUT_EV_MSC;
        event->value = 0;
        event->sync = false;
    }
    return ZMK_INPUT_PROC_STOP;
}

#if WATCH_SPLIT_LINK
/* 右（子機）との接続が切れた。ZMK が右のキーを離す処理（システムワークキューのワーク）より先に、その場で行う
 * （Zephyr 3.5 では、このコールバックもシステムワークキューで呼ばれる）:
 * - 印を付ける（右のモードのキーが離されたときに、描きかけの一筆書きを送らない。tp_keys_mode_released）
 * - 右のトラックパッドの分は「離れた」が届かないまま止まるので、離れたとみなし、描きかけの一筆書きと動きの端数を
 *   捨てる。切れる前に届いていて、まだ処理されていない動きは、離した直後の慣性として扱う（モードのキーを
 *   押していればキーにせず、ふつうの慣性と同じく、キーに変えた触れ方の後ならカーソルも動かさない）。
 *   その間に届いた「触れた」は無視する（handle_key） */
static void tp_keys_split_disconnected(struct bt_conn *conn, uint8_t reason) {
    ARG_UNUSED(reason);
    if (!is_split_link(conn)) {
        return;
    }
    split_link_mark_lost();
    const uint32_t now = k_uptime_get_32();
    k_spinlock_key_t key = k_spin_lock(&lock);
    for (size_t i = 0; i < MAX_SLOTS; i++) {
        struct slot *s = &slots[i];
        if (s->dev == NULL || s->side != TP_KEYS_SIDE_RIGHT) {
            continue;
        }
        reset_stroke(s);
        reset_motion(s);
        zone_end(s);
        s->zone = NULL;
        s->zone_fresh = false;
        s->pos_x_valid = false;
        s->rejected = false;
        s->reject_fresh = false;
        s->touch_known = true;
        s->touching = false;
        s->last_coast_ms = now;
        s->released_ms = now;
        s->in_frame = false;
        s->frame_dropped = false;
    }
    k_spin_unlock(&lock, key);
}

BT_CONN_CB_DEFINE(tp_keys_split_callbacks) = {
    .disconnected = tp_keys_split_disconnected,
};
#endif // WATCH_SPLIT_LINK

static struct zmk_input_processor_driver_api tp_keys_driver_api = {
    .handle_event = tp_keys_handle_event,
};

#define TP_KEYS_IP_INST(n)                                                                         \
    DEVICE_DT_INST_DEFINE(n, NULL, NULL, NULL, NULL, POST_KERNEL,                                  \
                          CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, &tp_keys_driver_api);

DT_INST_FOREACH_STATUS_OKAY(TP_KEYS_IP_INST)
