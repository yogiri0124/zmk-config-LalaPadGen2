/*
 * 固定の behavior（behavior_latch.c）の「続けて打つ間だけ」（mode = <LATCH_WORD>。&word）の、続ける条件の表
 * （latch_word.c。zmk,word-rules）。behavior_latch.c だけが使う。
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>

#include <zmk/behavior.h>
#include <zmk/events/keycode_state_changed.h>
#include <zmk/keymap.h>

struct latch_word_rule;

/* 中のキー inner（対象と引数から決めたもの）の条件（表になければ NULL: 次のキーで終える） */
const struct latch_word_rule *latch_word_find_rule(const struct zmk_behavior_binding *inner);
/* 終えるレイヤー（exit-layers）のどれかが有効か */
bool latch_word_exit_layer_active(const struct latch_word_rule *rule);
/* layer は、終えるレイヤー（exit-layers）か */
bool latch_word_exits_on_layer(const struct latch_word_rule *rule, zmk_keymap_layer_id_t layer);
/* キーマップのキー（位置 position）の「押す」を、キーマップが処理し終えた: ここで終えるか */
bool latch_word_ends_on_position(const struct latch_word_rule *rule, uint32_t position);
/* キーコードの「押す」が届いた: ここで終えるか（start_position: 始めたキーの位置。そこから出たキーコードでは終えない） */
bool latch_word_ends_on_keycode(const struct latch_word_rule *rule,
                                const struct zmk_keycode_state_changed *kc,
                                uint32_t start_position);

/* 対象の番号 target と引数 arg から、中のキーを決める（behavior_latch.c。対象が一覧になければ false） */
bool latch_resolve(uint32_t target, uint32_t arg, struct zmk_behavior_binding *inner);
