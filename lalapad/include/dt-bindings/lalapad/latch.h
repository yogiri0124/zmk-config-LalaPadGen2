/*
 * 固定の behavior（zmk,behavior-latch）の mode プロパティの値。
 */

#pragma once

#define LATCH_TOGGLE 1  /* 押すたびに固定する／やめる */
#define LATCH_ON 2      /* 固定するだけ（固定していれば何もしない） */
#define LATCH_OFF 3     /* やめるだけ（固定も、次のキーまでの待ちもやめる） */
#define LATCH_ONESHOT 4 /* 次のキーまで */
#define LATCH_HOLD 5    /* 押している間だけオンにする（離したらオフに） */
