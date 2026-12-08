/*
 * かな入力モジュールの共通部分（送信キューと、かな配列モードの状態）。
 * behavior_kana.c（かな）・behavior_kana_seq.c（記号などの打鍵の列）・behavior_kana_mode.c（オン／オフ）・
 * behavior_kana_sync.c（キューの合図）から使う。
 * behavior_alt_code.c も、送信キューの目印（kana_output_set_marker_handler・kana_output_add_marker）、
 * 解除処理中かどうか（kana_mode_exiting）を使う
 * （かな入力のモジュールがあるビルドのとき）。
 * KANA_CHECK_MS と KANA_MASKED_MODS は、かな入力のモジュールがないビルドでも behavior_alt_code.c から使う
 * （宣言とマクロだけのため）。
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <zephyr/devicetree.h>
#include <zmk/behavior.h>
#include <zmk/keymap.h>
#include <dt-bindings/zmk/modifiers.h>

/* かな入力の時間の設定（keymap のルートの zmk,kana-output のノード。1 つだけ）。かな・漢字・打鍵の列・かなモードの
 * オン／オフは、どれも同じ送信キューに並ぶので、時間の設定も 1 か所で持つ（キーの定義ごとには持たない）。
 * ノードがなければ 0（かな入力のモジュールがあるビルドでは、kana_output.c がビルドを止める） */
#define KANA_OUTPUT_NODE DT_COMPAT_GET_ANY_STATUS_OKAY(zmk_kana_output)
#define KANA_OUTPUT_PROP(prop) DT_PROP_OR(KANA_OUTPUT_NODE, prop, 0)

/* 時間の設定（DT のプロパティ prop）が 0〜max ms かをビルド時に確かめる（各 behavior の DT_DRV_COMPAT で使う）。
 * 負の値は送るときに大きな待ち時間になってしまうため */
#define KANA_CHECK_MS(n, prop, max)                                                                \
    BUILD_ASSERT(DT_INST_PROP(n, prop) >= 0 && DT_INST_PROP(n, prop) <= (max),                     \
                 #prop " is out of range (0-" #max " ms)");

/* かな・記号の打鍵の列や Alt コードを送る間に隠す修飾キー（左右の Shift と Ctrl）。
 * Alt・Win は隠さない: 押したままの Alt・Win を隠すと、PC には Alt・Win だけを押して離したように見え、
 * メニューバーやスタートメニューが開いて、続く打鍵がそちらに入ってしまうため */
#define KANA_MASKED_MODS (MOD_LSFT | MOD_RSFT | MOD_LCTL | MOD_RCTL)

/* キーマップのキー位置のほかに（combos の位置など）、編集用のキーを同時に押しっぱなしにできる数 */
#define KANA_HOLD_EXTRA_MAX 4

/* keycode を1回タップする操作（押す→離す）を behavior queue に並べる。
 * 戻り値: 0 = 登録できた
 *         -EBUSY  = 前のキーの「離す」か、修飾キーを戻す合図を再試行中なので何も登録していない
 *         -ENOSPC = キューが満杯で何も登録していない
 *         -EAGAIN = 「押す」だけ登録できた。「離す」は登録できるまで自動で再試行する
 *                   （呼び出し側は、同じ文字の残りのキーを送らずに打ち切ること） */
int kana_output_tap(const struct zmk_behavior_binding_event *event, uint32_t keycode);

/* keycode の「押す」だけをキューに並べる（押しっぱなしにするキー用）。
 * 戻り値: 0 = 登録できた / -EBUSY = 「離す」か修飾キーを戻す合図を再試行中なので登録していない /
 *         -ENOSPC = キューが満杯 */
int kana_output_press(const struct zmk_behavior_binding_event *event, uint32_t keycode);

/* keycode の「離す」をキューに並べる。満杯なら登録できるまで順番どおりに自動で再試行する（必ず離される） */
void kana_output_release(const struct zmk_behavior_binding_event *event, uint32_t keycode);

/* 打鍵の列の前に IME オン (LANGUAGE_1) を送るかどうか */
enum kana_ime {
    /* 送らない */
    KANA_IME_NONE,
    /* しばらく打っていなかったときだけ送る（続けて打っている間は送らない。ime-resync-ms が 0 なら送らない）:
     * - 最後に IME オンつきの列を送ってから（またはかな配列モードに入って IME オンを並べてから）
     *   ime-resync-ms 以上たっているとき
     * - まだ一度も送っていないとき（起動後）と、接続先が切り替わった後・トラックパッドの
     *   クリック・ジェスチャー（キー位置 52〜67）を押した後の最初の 1 回 */
    KANA_IME_RESYNC,
    /* 毎回送る */
    KANA_IME_ALWAYS,
};

/* かな・記号の打鍵の列 keys を送る: 修飾キーを隠す → （ime に従って）IME オン →
 * keys を順にタップ → 修飾キーを戻す、をキューに並べる。
 * IME オンを登録できなかったときは、keys を送らずに打ち切る（次に呼んだときに改めて送る）。
 * 押している Shift・Ctrl や、&sk の Shift などが、ローマ字や ← にかからないようにする
 * （隠すのは KANA_MASKED_MODS（Shift・Ctrl）だけ。Alt・Win はそのままかかる。
 * Caps Lock は PC 側の状態なので隠せない）。修飾キーを戻す合図は、満杯でも再試行して必ず並べる。
 * 制約: 隠すのは PC へ送るレポート全体なので、隠している間（列を送り終えるまでの数〜数十 ms）に
 * ほかのキー（&kp など、キューを通らないもの）を Shift・Ctrl といっしょに押すと、そのキーにも
 * Shift・Ctrl がかからない。
 * 戻り値: 0 = すべて登録できた / 負の値 = 途中で打ち切った（kana_output_tap と同じ意味。残りは送っていない） */
int kana_output_send_keys(const struct zmk_behavior_binding_event *event, const uint32_t *keys,
                          size_t keys_len, enum kana_ime ime);

/* 打鍵の列 keys を送り（kana_output_send_keys）、直前の文字の履歴（&ctx。context.h）を、送ったものに合わせる。
 * 文字を送る behavior（かな・漢字・打鍵の列・文）は、どれもここから送る（履歴の扱いを 1 か所にまとめる）。
 * - すべて並べられたとき: token が 0 でなければ、その 1 文字（CX_KANA(…)・CX_KANJI(…)）として履歴に足す。
 *   0 なら、keys を 1 つずつ、ふつうのキーと同じ決まりで履歴に反映する。
 * - 並べられなかった・途中で打ち切ったとき: 履歴を空にする（PC に何が届いたかわからないので、出していない文字で
 *   &ctx の規則が合ったり、くり返したりしないように）。
 * - 隠さない修飾キー（Alt・Win）を押しているとき: 履歴を空にする（PC にはショートカットとして届くため）。
 * 同時押しの判定で預かっているかなは、先に決めて送る（送るのも、履歴に入るのも、この列より前になる）。
 * 戻り値は kana_output_send_keys と同じ */
int kana_output_send_recorded(const struct zmk_behavior_binding_event *event, const uint32_t *keys,
                              size_t keys_len, enum kana_ime ime, uint32_t token);

/* かな 1 文字（KN_…）を、&kana_key を押したときと同じ送り方で 1 回送る（behavior_kana.c。直前の文字で出すものが
 * 変わるキー &ctx と、文の表が使う）。
 * 戻り値: 0 = 送った / -EINVAL = かなでない番号（編集用のキーを含む） / -EPERM = かな配列モードでない・解除処理中
 *         （どちらも何も送っていない） / そのほかの負の値 = 並べられなかった・途中で打ち切った
 *         （kana_output_send_keys と同じ意味） */
int kana_output_send_kana(const struct zmk_behavior_binding_event *event, uint32_t id);

/* かな・漢字・打鍵の列・IME オン／オフの打鍵を送っている最中か（送信キューで「修飾キーを隠す」合図が処理されてから、
 * 「戻す」合図が処理されるまで）。この間のキーコードの出来事は、列の打鍵（behavior_context.c が、履歴に数えない） */
bool kana_output_sending(void);

/* トラックパッドのクリック・ジェスチャーを使った（カーソルが別の入力欄に移ったかもしれず、IME の状態がわからない）:
 * 次の IME オンつきの列で、IME オンを必ず送る。キー位置 52〜67 の押下は kana_output.c が自分で見ている。キー位置の
 * 出来事を通らないもの（トラックパッドの区画のタップ・ジェスチャーのキー。tp_keys.c）が呼ぶ。システムワークキューから呼ぶ */
#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_KANA)
void kana_output_pointer_used(void);
#else
static inline void kana_output_pointer_used(void) {}
#endif

/* かな配列モード中で、かつ解除処理中でなければ true（&kana_key の入力を受け付ける） */
bool kana_input_enabled(void);

/* かな配列モードの解除処理中（受付停止からレイヤー解除まで）なら true。この間の入力は捨てる */
bool kana_mode_exiting(void);

/* かな配列モードの解除を始めた回数。時間をかけて送るもの（文の表）が、始めたときの値を覚えておき、変わっていたら
 * 残りを送らない（解除処理が終わった後に続きを送って、IME オフの後に打鍵や IME オンが出ないように） */
uint32_t kana_mode_exit_count(void);

/* かな配列モードをオンにする: IME オン (LANGUAGE_1) をキューに並べ（kana_output_send_keys と同じく
 * Shift・Ctrl を隠して送る）、かなレイヤーを即座に有効化する
 * （IME オンを並べられなかったときは、オンにしない）。
 * layer は keymap の宣言順の番号（&mo などと同じくレイヤー ID として扱う） */
void kana_mode_on(const struct zmk_behavior_binding_event *event, zmk_keymap_layer_id_t layer);

/* かな配列モードをオフにする: 即座に &kana_key の受付を止め、IME オフ (LANGUAGE_2) と完了の合図を
 * キューに並べ、合図が処理された（それより前の送信がすべて実行された）時点でかなレイヤーを解除する
 * （IME オフは kana_output_send_keys と同じく Shift・Ctrl を隠して送る）。
 * sub_layers（親指シフト面など）も同じ時点で解除する（親指を押したまま抜けてもシフト面を残さない）。
 * かな配列モードでないときは、layer と sub_layers の解除だけをすぐに行う（&tog などで
 * かなのレイヤーだけが有効になったときに抜けられるように）。layer は kana_mode_on と同じレイヤー ID */
void kana_mode_off(const struct zmk_behavior_binding_event *event, zmk_keymap_layer_id_t layer,
                   const zmk_keymap_layer_id_t *sub_layers, size_t sub_layers_len);

/* 目印が処理されたときに呼ばれる関数（目印は並べた順に処理される）。behavior queue の処理の中で呼ばれるので、
 * この中で behavior queue に足さないこと（ZMK の behavior queue は、処理の中で足されると、内側で残りを流し、
 * 外側は内側が予約した待ち時間を無視して次へ進む） */
typedef void (*kana_output_marker_cb_t)(void);

/* 目印が処理されたときに呼ぶ関数を登録する（1つだけ。Alt コードが初期化のときに登録する） */
void kana_output_set_marker_handler(kana_output_marker_cb_t cb);

/* 送信キューの末尾に目印を並べる。それより前に並べた送信（かな・記号・マクロなど）がすべて実行されたとき、
 * 登録した関数が呼ばれる。キューの処理が待ち時間で止まっていなければ（それより前の送信がすべて済んで
 * いれば）、この関数の中ですぐに呼ばれる。
 * 戻り値: 0 = 並べた / -EBUSY = 「離す」か修飾キーを戻す合図を再試行中なので並べていない /
 *         -ENOSPC = キューが満杯で並べていない */
int kana_output_add_marker(const struct zmk_behavior_binding_event *event);

/* 文の表（behavior_text.c）用の目印。使い方と決まりは、上の目印（kana_output_set_marker_handler・
 * kana_output_add_marker）と同じ（別々に登録でき、どちらの目印も、並べた順に処理される） */
void kana_output_set_text_marker_handler(kana_output_marker_cb_t cb);
int kana_output_add_text_marker(const struct zmk_behavior_binding_event *event);

/* 完了の合図 (&kana_sync) がキューで処理されたときに behavior_kana_sync.c から呼ばれる。
 * token は kana_output.c が並べた合図の番号（1 から。0 や未知の番号は何もしない） */
void kana_output_on_sync(uint32_t token);
