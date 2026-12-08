/*
 * 打鍵の列を送る behavior（zmk,behavior-kana-seq）の引数に、打鍵を詰める。
 *
 * 引数 1 つに 3 つまで詰める: SQ(a, b, c)。使わないところは 0 を書く（&seq_ime SQ(COMMA, 0, 0) 0）。
 * 詰められるのは、キーボードのキー（dt-bindings/zmk/keys.h の A、COMMA、LEFT、LANG2 など）と、
 * その左 Shift つき（EXCL = LS(N1)、LPAR、DQT など）。ほかの修飾キーつき・キーボード以外のキーは詰められない。
 * 1 つの打鍵は 10 ビット（下 8 ビットがキーの番号、その上の 1 ビットが左 Shift）。
 */

#pragma once

#define SQ_KEY_BITS 10
#define SQ_KEY_MASK 0x3FF
#define SQ_KEY_SHIFT 0x100
#define SQ_KEYS_PER_PARAM 3

/* キー 1 つを 10 ビットに（keys.h の値は、修飾キーが上位 8 ビット（左 Shift は 0x02）、下 8 ビットがキーの番号） */
#define SQ_KEY(k) ((((k) >> 17) & SQ_KEY_SHIFT) | ((k) & 0xFF))
#define SQ(a, b, c) (SQ_KEY(a) | (SQ_KEY(b) << SQ_KEY_BITS) | (SQ_KEY(c) << (2 * SQ_KEY_BITS)))
