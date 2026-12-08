/*
 * 直前の文字で出すものが変わるキー（zmk,behavior-context、&ctx）と、その規則の表（zmk,context-rules）で使う
 * 「文字」の書き方。
 *
 * 履歴（直前に出した文字の並び）と、規則の after に書くものは、どちらも次のどれか:
 *   A、N1、COMMA、EXCL など   ふつうのキー（dt-bindings/zmk/keys.h）。英字は Shift のあり・なしを区別しない
 *                             （A と LS(A) は同じ）。数字・記号は Shift つきを別の文字として扱う（N1 と EXCL）
 *   CX_KANA(KN_KA)            かな 1 文字（dt-bindings/kana/kana.h の KN_…）
 *   CX_KANJI(KJ_…)            漢字 1 文字（dt-bindings/kana/kanji.h の KJ_…）
 *   CX_START                  語の頭（Space・Enter・Tab の直後）
 *
 * &ctx の引数（と、規則の key）には、上のどれか、または CX(n) を書く:
 *   &ctx F                    当てはまる規則がなければ F を出す（文字のキーを置き換える使い方）
 *   &ctx CX_KANA(KN_KA)       当てはまる規則がなければ「か」を出す
 *   &ctx CX(0)                専用のキー（番号 n は 0〜65535 で自由に付ける）。当てはまる規則がなければ何も出さない
 *
 * 値は ZMK のキーコードと同じ並び（上位 8 ビットが修飾キー、次の 8 ビットがページ、下 16 ビットが番号）で、
 * ページに、キーコードでは使わない 0xF0〜0xF3 を使う。
 */

#pragma once

#define CX_PAGE_ID 0xF0
#define CX_PAGE_KANA 0xF1
#define CX_PAGE_KANJI 0xF2
#define CX_PAGE_START 0xF3

#define CX(n) ((CX_PAGE_ID << 16) | ((n) & 0xFFFF))
#define CX_KANA(id) ((CX_PAGE_KANA << 16) | ((id) & 0xFFFF))
#define CX_KANJI(id) ((CX_PAGE_KANJI << 16) | ((id) & 0xFFFF))
#define CX_START (CX_PAGE_START << 16)
