/*
 * キーコードの出どころのキー位置（key_origin.c）。
 */

#pragma once

#include <stddef.h>
#include <stdint.h>

/* 同じ時刻に押されたキー位置として返す数の上限 */
#define KEY_ORIGIN_MAX 4

/* 時刻 timestamp（キーコードの出来事の timestamp）に押されたキー位置を positions に入れて、その数を返す
 * （0 = 出どころのキー位置がわからない。2 以上 = 同じ時刻に押されたキーがあり、どれのものかは決められない）。
 * システムワークキューから呼ぶ */
size_t key_origin_positions(int64_t timestamp, uint32_t positions[KEY_ORIGIN_MAX]);
