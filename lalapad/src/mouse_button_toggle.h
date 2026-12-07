/*
 * マウスボタンの押しっぱなし（behavior_mouse_button_toggle.c）を、ほかのモジュールからやめる。
 */

#pragma once

#include <zephyr/sys/util_macro.h>

#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_MOUSE_BUTTON_TOGGLE)
/* 押しっぱなしにしているボタンをすべて離す（どのスレッドから呼んでもよい。入力スレッドで、操作した順に行われる） */
void mouse_button_toggle_unlock_all(void);
#else
static inline void mouse_button_toggle_unlock_all(void) {}
#endif
