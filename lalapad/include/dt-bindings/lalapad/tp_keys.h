/*
 * トラックパッドのモード（zmk,tp-modes）の strokes プロパティの値（一筆書きのモード）。
 *
 * 一筆書きの向きの並び（最大 4 つ）を 1 つの数にまとめる。1 つ目の向きを下の桁に置く（4 ビットずつ）。
 * 例: TP_STROKE2(TP_DOWN, TP_RIGHT) は「下へ動かしてから右へ」。
 * 向きは 8 つ（上・下・左・右と、斜めの 4 つ）。斜めは、そのモードの strokes のどれかに書いた向きだけ見分ける
 * （書いていない斜めへ動かしたときは、近いほうの縦・横として数える）。
 */

#pragma once

#define TP_UP 1
#define TP_DOWN 2
#define TP_LEFT 3
#define TP_RIGHT 4
#define TP_UP_RIGHT 5
#define TP_DOWN_RIGHT 6
#define TP_UP_LEFT 7
#define TP_DOWN_LEFT 8

#define TP_STROKE1(a) (a)
#define TP_STROKE2(a, b) ((a) | ((b) << 4))
#define TP_STROKE3(a, b, c) ((a) | ((b) << 4) | ((c) << 8))
#define TP_STROKE4(a, b, c, d) ((a) | ((b) << 4) | ((c) << 8) | ((d) << 12))
