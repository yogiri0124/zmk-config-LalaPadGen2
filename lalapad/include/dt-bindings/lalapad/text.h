/*
 * 文の表（zmk,texts）の steps に書くもの。
 *
 *   A、RET、LS(UP)、LC(S) など   キー 1 つ（押してすぐ離す。修飾キーつきも書ける。dt-bindings/zmk/keys.h）
 *   TX_ALT(0x9085)               Alt コードで 1 文字（Windows。文字コードは &alt と同じ）
 *   TX_KANA(KN_KA)               かな 1 文字（かな配列モード中だけ。番号は dt-bindings/kana/kana.h）
 *   TX_KANJI(KJ_…)               漢字 1 文字（かな配列モード中だけ。番号は dt-bindings/kana/kanji.h）
 *   TX_REP(7)                    次の 1 つを、その回数くり返す（1〜255）
 *   TX_WAIT(100)                 そこまでを送り終えてから、その時間（ミリ秒。1〜60000）待つ
 */
#pragma once

#include <dt-bindings/lalapad/ctx.h>

#define TX_PAGE_ALT 0xF4
#define TX_PAGE_REP 0xF5
#define TX_PAGE_WAIT 0xF6

#define TX_ALT(code) ((TX_PAGE_ALT << 16) | ((code) & 0xFFFF))
#define TX_KANA(id) CX_KANA(id)
#define TX_KANJI(id) CX_KANJI(id)
#define TX_REP(n) ((TX_PAGE_REP << 16) | ((n) & 0xFF))
#define TX_WAIT(ms) ((TX_PAGE_WAIT << 16) | ((ms) & 0xFFFF))
