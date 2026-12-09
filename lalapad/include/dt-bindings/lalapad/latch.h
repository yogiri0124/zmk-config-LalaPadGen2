/*
 * 固定の behavior（zmk,behavior-latch）の mode プロパティの値と、対象と引数を 1 つの値にまとめる書き方。
 */

#pragma once

#define LATCH_TOGGLE 1  /* 押すたびに固定する／やめる */
#define LATCH_ON 2      /* 固定するだけ（固定していれば何もしない） */
#define LATCH_OFF 3     /* やめるだけ（固定も、次のキーまでの待ちもやめる） */
#define LATCH_ONESHOT 4 /* 次のキーまで */
#define LATCH_HOLD 5    /* 押している間だけオンにする（離したらオフに） */
#define LATCH_WORD 6    /* 続けて打つ間だけ（タップ）／押している間だけ（長押し） */

/*
 * 対象の番号と引数を、1 つの値にまとめる（固定のキーの 1 つ目の引数に書く。2 つ目は 0）:
 *   &lock LATCH(LT_KP, LSHFT) 0   は   &lock LT_KP LSHFT   と同じ
 * 引数を 1 つしか渡せないところ（hold-tap の中のキーなど）に、固定のキーを入れるのに使う:
 *   bindings = <&kp>, <&word>;  →  &そのキー LSHFT LATCH(LT_MO, 2)
 * 上の 8 ビットに「対象の番号 + 1」、下の 24 ビットに引数を入れる。引数が 24 ビットに収まらないもの（修飾キーを
 * 付けたキーコード LS(A) など）と、番号が 254 を超える対象は、0 で割る式になってビルドが止まる。そのときは、対象の
 * 一覧（zmk,latch-targets）に引数込みの対象（bindings = <&kp LS(A)>;）を足して、LATCH(その対象, 0) と書く。
 */
#define LATCH(target, arg)                                                                         \
    ((((target) + 1) << 24) | ((arg) / ((((arg) >> 24) == 0) && ((target) < 255))))
