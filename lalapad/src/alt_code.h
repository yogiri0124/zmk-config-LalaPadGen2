/*
 * Windows の Alt コードで文字を送る behavior（behavior_alt_code.c）を、ほかのモジュールから見る。
 */

#pragma once

#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <zephyr/device.h>
#include <zephyr/sys/util_macro.h>
#include <zmk/behavior.h>
#include <zmk/events/keycode_state_changed.h>
#include <zmk/hid.h>

/* alt_code_send に 1 回で渡せる文字の数 */
#define ALT_CODE_SEND_MAX 4

#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_ALT_CODE)
/* Alt コードのキー（dev。zmk,behavior-alt-code の定義。時間・commit-ime の設定を使う）を押したときと同じ送り方で、
 * 文字コードの並び codes（1〜ALT_CODE_SEND_MAX 個。0 は書けない）を送り、その後に ← を cursor_left 回送る。
 * 戻り値: 0 = 受け付けた（送るのは、先に並んでいる送信が終わってから）/ 負の値 = 受け付けていない（何も送らない）。
 * システムワークキューから呼ぶ */
int alt_code_send(const struct device *dev, const struct zmk_behavior_binding_event *event,
                  const uint32_t *codes, size_t codes_len, uint8_t cursor_left);
/* 送っている分も、送るのを待っている分もないか（システムワークキューから呼ぶ） */
bool alt_code_is_idle(void);
/* Alt コードの送信が自分で送っているキー入力（IME オフ／オン・Alt・テンキーの数字など）の出来事か
 * （その出来事の listener の中で呼ぶ。ふつうは自分のキー入力を ZMK 本体の hold-tap・sticky key より後から流すので、
 * 自作モジュールの listener には届かない。どちらもないビルドで届いたときに見分けるためのもの） */
bool alt_code_is_own_event(const struct zmk_keycode_state_changed *ev);
/* Alt コードを送っている最中か（システムワークキューから呼ぶ） */
bool alt_code_is_sending(void);
/* on の間に届いたキーの「離す」は、預かっている入力があれば、その後ろに並べる（PC 側で押されているキーの「離す」を
 * そのまま通す例外を使わない）。先に預けられたキーにかけてある修飾キーを、そのキーを追い越して離さないためのもの
 * （固定の behavior の「次のキーまで」が使う。「離す」を送る前後で on・off にする。システムワークキューから呼ぶ） */
void alt_code_keep_release_order(bool on);
/* 押している修飾キー（MOD_LSFT などの組み合わせ。キーにつけた修飾キーは入らない）。ZMK の
 * zmk_hid_get_explicit_mods との違い: Alt コードが自分で送っている Alt は入らず、預かっていてまだ通していない
 * 修飾キーの「押す」「離す」は入る（預かった入力を通し終えたときの、使う人が押している状態）。
 * 押したときの修飾キーで動きを決めるもの（&morph・履歴）は、これを見る（送っている間に押した Shift も、押したものと
 * して扱い、送っている Alt は、押していないものとして扱う）。どのスレッドから呼んでもよい */
uint8_t alt_code_explicit_mods(void);
#else
static inline uint8_t alt_code_explicit_mods(void) { return zmk_hid_get_explicit_mods(); }
static inline bool alt_code_is_own_event(const struct zmk_keycode_state_changed *ev) {
    return false;
}
static inline bool alt_code_is_sending(void) { return false; }
static inline int alt_code_send(const struct device *dev,
                                const struct zmk_behavior_binding_event *event,
                                const uint32_t *codes, size_t codes_len, uint8_t cursor_left) {
    return -ENOTSUP;
}
static inline bool alt_code_is_idle(void) { return true; }
static inline void alt_code_keep_release_order(bool on) {}
#endif
