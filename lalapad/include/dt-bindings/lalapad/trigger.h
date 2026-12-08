/*
 * 状態の表（zmk,triggers）の on に書く状態。
 *
 *   TG_BOOT            起動した（起動のあと 1 回だけ成り立つ）
 *   TG_LAYER(n)        レイヤー n が有効
 *   TG_USB_POWER       USB から給電されている（ケーブルがつながっている）
 *   TG_OUT_USB         いまの出力先が USB
 *   TG_OUT_BLE         いまの出力先が Bluetooth
 *   TG_PROFILE(n)      いまの出力先が Bluetooth のプロファイル n（0 から）
 *   TG_IDLE            しばらく操作していない（ZMK の idle。CONFIG_ZMK_IDLE_TIMEOUT）
 *   TG_LED(TG_LED_*)   PC の Lock のランプが点いている（出力先の PC のもの）
 *   TG_BATTERY_BELOW(p) 左（親機）の電池残量が p ％より少ない
 *   TG_NOT(状態)       その状態が成り立っていない
 */
#pragma once

#define TG_KIND_BOOT 1
#define TG_KIND_LAYER 2
#define TG_KIND_USB_POWER 3
#define TG_KIND_OUT_USB 4
#define TG_KIND_OUT_BLE 5
#define TG_KIND_PROFILE 6
#define TG_KIND_IDLE 7
#define TG_KIND_LED 8
#define TG_KIND_BATTERY_BELOW 9

#define TG_STATE(kind, arg) (((kind) << 16) | ((arg)&0xFFFF))
#define TG_NOT(state) ((state) | 0x80000000)

#define TG_BOOT TG_STATE(TG_KIND_BOOT, 0)
#define TG_LAYER(n) TG_STATE(TG_KIND_LAYER, n)
#define TG_USB_POWER TG_STATE(TG_KIND_USB_POWER, 0)
#define TG_OUT_USB TG_STATE(TG_KIND_OUT_USB, 0)
#define TG_OUT_BLE TG_STATE(TG_KIND_OUT_BLE, 0)
#define TG_PROFILE(n) TG_STATE(TG_KIND_PROFILE, n)
#define TG_IDLE TG_STATE(TG_KIND_IDLE, 0)
#define TG_LED(bit) TG_STATE(TG_KIND_LED, bit)
#define TG_BATTERY_BELOW(percent) TG_STATE(TG_KIND_BATTERY_BELOW, percent)

/* PC の Lock のランプ（キーボードの LED のレポートのビット） */
#define TG_LED_NUM 0
#define TG_LED_CAPS 1
#define TG_LED_SCROLL 2
#define TG_LED_COMPOSE 3
#define TG_LED_KANA 4
