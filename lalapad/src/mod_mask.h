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
    MOD_MASK_OWNER_COUNT,
};

/* owner が隠したい修飾キー（MOD_LSFT などの組み合わせ。0 = 隠すのをやめる）を設定する。
 * 実際に隠すのは、どれかの使い手が隠したいものすべて（和集合。mod_mask_override の間は、そちらの設定）。
 * PC へ送る修飾キーが変わったらキーボードのレポートをすぐ送る（隠すのをやめたとき、押したままの修飾キーを
 * PC に戻すため） */
void mod_mask_set(enum mod_mask_owner owner, uint8_t mods);

/* いま実際に隠している修飾キー */
uint8_t mod_mask_current(void);

/* owner が、いま隠したい修飾キー。読むだけなので、どのスレッドから呼んでもよい */
uint8_t mod_mask_get(enum mod_mask_owner owner);

/* いま出すキー入力にかかる隠す設定: キー入力を出す側の使い手（かな・記号の打鍵の列、&morph）が隠したい分。
 * Alt コードは、送っている間に届いた入力を預かり、送り終えてから通すので、預かるときにこれを覚えておき、
 * 通すときに当てる（Alt コード自身の分は、預かった入力にはかからないので入れない）。
 * 読むだけなので、どのスレッドから呼んでもよい */
uint8_t mod_mask_input(void);

/* on の間は、使い手の設定の代わりに mods だけを隠す（0 なら何も隠さない）。off で、使い手の設定（和集合）に戻す。
 * Alt コードが預かった入力を通すときに、預かったときの設定（mod_mask_input）をそのまま当てるためのもの
 * （その後に変わった使い手の設定を、前の入力に混ぜない）。変わったら、レポートをすぐ送る */
void mod_mask_override(bool on, uint8_t mods);
