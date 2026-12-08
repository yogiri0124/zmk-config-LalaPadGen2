/*
 * 修飾キーを押しているかどうかで、出すキーが変わる behavior（zmk,behavior-morph、引数 2 つ: ふつうのときのキー、
 * 修飾キーを押しているときのキー）。どの組み合わせにするかは、割り当てのときに引数で選ぶ（組み合わせごとにキーを定義しない）:
 *   &morph COMMA SEMI      ふつうは「,」、Shift を押していると「;」
 *   &morph N1 LS(N2)       ふつうは「1」、Shift を押していると Shift+2
 *   &morph BSPC DEL        ふつうは Backspace、Shift を押していると Delete
 * きっかけにする修飾キーは、定義の mods（既定は左右の Shift）。どれか 1 つでも押していれば（&sk や固定のキーで押している
 * ものを含む）、2 つ目のキーを出す。どちらを出すかは、押したときに決める（離すときは、押したほうを離す）。
 *
 * 2 つ目のキーを押している間は、きっかけの修飾キーを PC へ送るレポートから隠す（mod_mask.c。「;」が「:」にならないように）。
 * 2 つ目のキーに付けた修飾キー（LS(N2) の Shift）は、キーといっしょに送るものなので隠れない。
 * 制約: 隠している間（2 つ目のキーを押している間）にほかのキーを押すと、そのキーにも、きっかけの修飾キーがかからない
 * （隠すのは PC へ送るレポート全体のため）。
 * Alt コードを送っている間に押したときは、キー入力が預けられ、送り終えてから通される。そのときも、押したときの
 * 隠す設定で通される（behavior_alt_code.c が、預かるときに mod_mask_input を覚える）。
 *
 * ZMK の mod-morph（zmk,behavior-mod-morph）との違い: 組み合わせごとに定義を作らない（引数で選ぶ）。隠す設定を
 * かな・Alt コードと分け合う（mod-morph は直接設定して上書きする）。出せるのはキーコードだけ。
 *
 * 状態はシステムワークキューで触る（behavior のコールバック）。
 */

#define DT_DRV_COMPAT zmk_behavior_morph

#include <zephyr/device.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <drivers/behavior.h>

#include <zmk/behavior.h>
#include <zmk/events/keycode_state_changed.h>
#include <zmk/hid.h>

#include "alt_code.h"
#include "mod_mask.h"

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

struct behavior_morph_config {
    /* きっかけにする修飾キー */
    uint8_t mods;
};

/* 押している &morph のキー（離すときに、押したほうのキーを離す）。同時に押しておける数 */
#define MORPH_HELD_MAX 8

struct morph_held {
    bool used;
    uint32_t position;
    /* 押しているキーコード（0 = 何も押していない） */
    uint32_t keycode;
    /* 押している間、隠す修飾キー（ふつうのときのキーを押しているなら 0） */
    uint8_t masked;
};

static struct morph_held held[MORPH_HELD_MAX];

static struct morph_held *find_held(uint32_t position) {
    for (size_t i = 0; i < ARRAY_SIZE(held); i++) {
        if (held[i].used && held[i].position == position) {
            return &held[i];
        }
    }
    return NULL;
}

static struct morph_held *alloc_held(void) {
    for (size_t i = 0; i < ARRAY_SIZE(held); i++) {
        if (!held[i].used) {
            return &held[i];
        }
    }
    return NULL;
}

/* 押している &morph のキーが隠したい修飾キーをまとめて、設定する */
static void update_mask(void) {
    uint8_t mods = 0;
    for (size_t i = 0; i < ARRAY_SIZE(held); i++) {
        if (held[i].used) {
            mods |= held[i].masked;
        }
    }
    mod_mask_set(MOD_MASK_MORPH, mods);
}

static int on_morph_binding_pressed(struct zmk_behavior_binding *binding,
                                    struct zmk_behavior_binding_event event) {
    const struct device *dev = zmk_behavior_get_binding(binding->behavior_dev);
    const struct behavior_morph_config *cfg = dev->config;

    if (find_held(event.position) != NULL) {
        // 離す前にもう一度押された（ふつうは起きない）: 押し重ねない
        return ZMK_BEHAVIOR_OPAQUE;
    }

    // Alt コードを送っている間に押した修飾キー（預けられていて、まだ PC に届いていない）も、押したものとして見る
    const bool morphed = (alt_code_explicit_mods() & cfg->mods) != 0;
    const uint32_t keycode = morphed ? binding->param2 : binding->param1;
    const uint8_t masked = morphed ? cfg->mods : 0;

    struct morph_held *slot = alloc_held();
    if (slot == NULL) {
        // 覚える置き場所が足りない（&morph をたくさん同時に押した）: 押してすぐ離す
        if (keycode != 0) {
            mod_mask_set(MOD_MASK_MORPH, mod_mask_get(MOD_MASK_MORPH) | masked);
            raise_zmk_keycode_state_changed_from_encoded(keycode, true, event.timestamp);
            raise_zmk_keycode_state_changed_from_encoded(keycode, false, event.timestamp);
            update_mask();
        }
        return ZMK_BEHAVIOR_OPAQUE;
    }
    *slot = (struct morph_held){
        .used = true, .position = event.position, .keycode = keycode, .masked = masked};
    // 先に隠してから押す（PC には、修飾キーを離してからキーを押したように届く）
    update_mask();
    if (keycode != 0) {
        raise_zmk_keycode_state_changed_from_encoded(keycode, true, event.timestamp);
    }
    return ZMK_BEHAVIOR_OPAQUE;
}

static int on_morph_binding_released(struct zmk_behavior_binding *binding,
                                     struct zmk_behavior_binding_event event) {
    struct morph_held *slot = find_held(event.position);
    if (slot == NULL) {
        return ZMK_BEHAVIOR_OPAQUE;
    }
    // 先に離してから戻す（PC には、キーを離してから修飾キーを押し直したように届く）
    if (slot->keycode != 0) {
        raise_zmk_keycode_state_changed_from_encoded(slot->keycode, false, event.timestamp);
    }
    slot->used = false;
    update_mask();
    return ZMK_BEHAVIOR_OPAQUE;
}

static const struct behavior_driver_api behavior_morph_driver_api = {
    .binding_pressed = on_morph_binding_pressed,
    .binding_released = on_morph_binding_released,
};

#define MORPH_INST(n)                                                                              \
    BUILD_ASSERT(DT_INST_PROP(n, mods) > 0 && DT_INST_PROP(n, mods) <= 0xFF,                       \
                 "morph: mods must be a combination of MOD_LSFT etc.");                            \
    static const struct behavior_morph_config behavior_morph_config_##n = {                        \
        .mods = DT_INST_PROP(n, mods),                                                             \
    };                                                                                             \
    BEHAVIOR_DT_INST_DEFINE(n, NULL, NULL, NULL, &behavior_morph_config_##n, POST_KERNEL,          \
                            CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, &behavior_morph_driver_api);

DT_INST_FOREACH_STATUS_OKAY(MORPH_INST)
