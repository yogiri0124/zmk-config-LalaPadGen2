/*
 * 押している修飾キーを、PC へ送るレポートから隠す仕組み（mod_mask.c。ZMK の masked modifiers）。
 * ZMK の masked modifiers は設定が 1 つだけなので、使い手（かな・記号の打鍵の列、Alt コード、Shift などで
 * 出すキーが変わるキー &morph）がそれぞれ直接設定すると、互いに上書きし合う。ここでまとめて、和集合を設定する。
 * ZMK の mod-morph（zmk,behavior-mod-morph）は自分で直接設定するので、併用しない（このキーマップでは使っていない。
 * 同じ働きは &morph でできる）。
 * システムワークキューから呼ぶ。
 */

#pragma once

#include <stdint.h>

/* 使い手 */
enum mod_mask_owner {
    MOD_MASK_KANA,     /* かな・記号の打鍵の列（kana_output.c） */
    MOD_MASK_ALT_CODE, /* Alt コードの送信（behavior_alt_code.c） */
    MOD_MASK_MORPH,    /* 修飾キーで出すキーが変わるキー（behavior_morph.c） */
    MOD_MASK_REPLAY,   /* Alt コードが預かった入力を通す間、預かったときに隠していた分（behavior_alt_code.c） */
    MOD_MASK_OWNER_COUNT,
};

/* owner が隠したい修飾キー（MOD_LSFT などの組み合わせ。0 = 隠すのをやめる）を設定する。
 * 実際に隠すのは、どれかの使い手が隠したいものすべて（和集合）。PC へ送る修飾キーが変わったら
 * キーボードのレポートをすぐ送る（隠すのをやめたとき、押したままの修飾キーを PC に戻すため） */
void mod_mask_set(enum mod_mask_owner owner, uint8_t mods);

/* いま隠している修飾キー（和集合） */
uint8_t mod_mask_current(void);

/* owner が、いま隠したい修飾キー。読むだけなので、どのスレッドから呼んでもよい */
uint8_t mod_mask_get(enum mod_mask_owner owner);
