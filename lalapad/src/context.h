/*
 * 直前に出した文字の履歴（behavior_context.c）。直前の文字で出すものが変わるキー（&ctx）が使う。
 * かな入力のモジュールは、送る文字をここに知らせる（かなのローマ字の打鍵は、キーコードの出来事からは数えない）。
 * &ctx を使わないビルドでは、どれも何もしない。
 */

#pragma once

#include <stdint.h>
#include <zephyr/kernel.h>

#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_CONTEXT)

/* 文字 1 つ（dt-bindings/lalapad/ctx.h の CX_KANA(…)・CX_KANJI(…) など）を履歴に足す */
void context_record(uint32_t token);

/* キー 1 つ（修飾キーつきのキーコード。keys.h の値）を、キーコードの出来事と同じ決まりで履歴に反映する
 * （文字なら足す、Space・Enter・Tab なら語の頭、Backspace なら 1 つ戻す、矢印などなら空にする） */
void context_record_key(uint32_t keycode);

/* 履歴を空にする（何が直前にあるかわからなくなったとき） */
void context_reset(void);

#else

static inline void context_record(uint32_t token) {}
static inline void context_record_key(uint32_t keycode) {}
static inline void context_reset(void) {}

#endif
