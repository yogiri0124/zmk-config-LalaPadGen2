/*
 * Alt コードで文字を送る behavior（zmk,behavior-alt-code）の引数。
 *
 * 引数は 2 つとも文字コード（日本語 Windows では Shift_JIS。下 16 ビット）: &alt 0x8E9E 0、&alt 0x815C 0x815C。
 * 1 つ目の引数を次のマクロで包むと、送り終えた後に ← を送る（開きと閉じを送って、カーソルを中に置く）:
 *   &alt ALT_PAIR(0x8167) 0x8168      “” と打って、← を 1 回
 *   &alt ALT_BACK(2, 0x8167) 0x8168   ← を 2 回（0〜3 回）
 */

#pragma once

#define ALT_CODE_MASK 0xFFFF
#define ALT_BACK_SHIFT 16
#define ALT_BACK_MASK 0x3

/* 送り終えた後に ← を n 回（0〜3）送る */
#define ALT_BACK(n, code) ((((n) & ALT_BACK_MASK) << ALT_BACK_SHIFT) | ((code) & ALT_CODE_MASK))
/* 送り終えた後に ← を 1 回送る（2 文字の間にカーソルを置く） */
#define ALT_PAIR(code) ALT_BACK(1, code)
