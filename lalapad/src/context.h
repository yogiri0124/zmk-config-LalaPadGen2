/*
 * 直前に出した文字の履歴と、直前の文字で出すものが変わるキーの規則（behavior_context.c）。
 * かな入力のモジュールは、送る文字をここに知らせる（かなのローマ字の打鍵は、キーコードの出来事からは数えない）。
 * かなのキーは、かなを送る前に、その位置の規則で差し替えるかを聞く（context_position_pressed）。
 * &ctx を使わないビルドでは、どれも何もしない。
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <zephyr/kernel.h>

#include <zmk/behavior.h>

#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_CONTEXT)

/* 文字 1 つ（dt-bindings/lalapad/ctx.h の CX_KANA(…)・CX_KANJI(…) など）を履歴に足す */
void context_record(uint32_t token);

/* キー 1 つ（修飾キーつきのキーコード。keys.h の値）を、キーコードの出来事と同じ決まりで履歴に反映する
 * （文字なら足す、Space・Enter・Tab なら語の頭、Backspace なら 1 つ戻す、矢印などなら空にする） */
void context_record_key(uint32_t keycode);

/* 履歴を空にする（何が直前にあるかわからなくなったとき） */
void context_reset(void);

/* キーマップのキー（event->position）が、これから文字を出す。その位置の規則（key-positions）が当てはまれば、
 * 代わりに規則のキーを押して true を返す（呼んだ側は、自分の文字を出さない）。システムワークキューから呼ぶ */
bool context_position_pressed(const struct zmk_behavior_binding_event *event);
/* context_position_pressed を呼んだキーを離した（差し替えていれば、規則のキーを離す。いなければ何もしない） */
void context_position_released(const struct zmk_behavior_binding_event *event);
/* キーマップのキー（位置 position、押した時刻 timestamp）の「押す」を、キーマップが処理し終えた
 * （keymap_tail.c の listener から呼ぶ。システムワークキュー） */
void context_position_resolved(uint32_t position, int64_t timestamp);

#else

static inline void context_record(uint32_t token) {}
static inline void context_record_key(uint32_t keycode) {}
static inline void context_reset(void) {}
static inline bool context_position_pressed(const struct zmk_behavior_binding_event *event) {
    return false;
}
static inline void context_position_released(const struct zmk_behavior_binding_event *event) {}

#endif
