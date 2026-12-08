/*
 * 打鍵の記録（typing_activity.c）。トラックパッドの「打鍵中の誤タッチ」（tp_keys.c）が使う。
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>

/* 最後の打鍵から ms ミリ秒たっていないか（まだ打鍵していなければ false）。どのスレッドから呼んでもよい */
bool typing_activity_within(uint32_t ms);
/* on にしてから off にするまでに出たキーコードは、打鍵に数えない（トラックパッドの操作から behavior を呼ぶ間に使う。
 * システムワークキューから呼ぶ） */
void typing_activity_exclude(bool on);
