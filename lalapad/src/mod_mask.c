/*
 * 押している修飾キーを、PC へ送るレポートから隠す仕組み（説明は mod_mask.h）。
 */

#include <zephyr/kernel.h>
#include <zephyr/sys/util.h>

#include <zmk/endpoints.h>
#include <zmk/hid.h>

#include <dt-bindings/zmk/hid_usage_pages.h>

#include "mod_mask.h"

/* 使い手ごとの隠したい修飾キー（0 = 隠していない） */
static uint8_t owner_mods[MOD_MASK_OWNER_COUNT];

/* 使い手の設定の代わりに使う設定（mod_mask_override） */
static bool override_on;
static uint8_t override_mods;

uint8_t mod_mask_current(void) {
    if (override_on) {
        return override_mods;
    }
    // どれかの使い手が隠したいものはすべて隠す（和集合）
    uint8_t combined = 0;
    for (size_t i = 0; i < ARRAY_SIZE(owner_mods); i++) {
        combined |= owner_mods[i];
    }
    return combined;
}

uint8_t mod_mask_get(enum mod_mask_owner owner) { return owner_mods[owner]; }

uint8_t mod_mask_input(void) { return owner_mods[MOD_MASK_KANA] | owner_mods[MOD_MASK_MORPH]; }

/* いまの設定を ZMK に渡す */
static void apply(void) {
    const uint8_t combined = mod_mask_current();
    const int changed =
        combined != 0 ? zmk_hid_masked_modifiers_set(combined) : zmk_hid_masked_modifiers_clear();
    if (changed > 0) {
        // PC へ送る修飾キーが変わった: 次のキーを待たずに知らせる
        // （隠すのをやめたとき、押したままの Shift などを PC 側でも押したままに戻す）
        zmk_endpoints_send_report(HID_USAGE_KEY);
    }
}

void mod_mask_set(enum mod_mask_owner owner, uint8_t mods) {
    owner_mods[owner] = mods;
    apply();
}

void mod_mask_override(bool on, uint8_t mods) {
    override_on = on;
    override_mods = mods;
    apply();
}
