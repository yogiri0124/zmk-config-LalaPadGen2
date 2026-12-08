/*
 * 打鍵の列を送る behavior（zmk,behavior-kana-seq、引数 2 つ: 打鍵を 3 つずつ詰めた値）。
 *
 * 送る打鍵は割り当てのときに引数で選ぶ（記号やカッコごとにキーを定義しない）。引数 1 つに打鍵を 3 つまで、
 * 合わせて 6 つまで詰める（dt-bindings/lalapad/seq.h の SQ(a, b, c)。使わないところは 0）。1 つ目の引数を
 * SQ の代わりに SQ_IME で書くと、打鍵の前に IME オンを送る（IME のローマ字テーブルで変える記号用）:
 *   &seq SQ_IME(COMMA, 0, 0) 0                「、」
 *   &seq SQ_IME(Z, DOT, Z) SQ(DOT, 0, 0)       「……」
 *   &seq SQ_IME(LBKT, RBKT, LEFT) 0            「」と打って、カーソルを中に
 *   &seq SQ(LPAR, RPAR, LEFT) 0                () と打って、カーソルを中に（IME を切り替えない）
 * 詰められるのは、キーボードのキー（HID のキーボードのページ）と、その左 Shift つき（LS(N1) など）。
 *
 * ZMK 標準のマクロ（zmk,behavior-macro）との違いは、&kana_key と同じ送り方をすること:
 * - かな配列モードの解除処理中に押されたら、送らずに捨てる（IME オフの後に打鍵が出ないように）。
 * - 送信キューが満杯のときや「離す」の再試行中は、残りの打鍵を送らずに打ち切る（順番を守る）。
 *   「押す」だけ登録できたキーは、必ず離す（kana_output.c の再試行）。
 * - かなと同じ送信キューに並ぶので、直前に打ったかなを追い越さない。
 * - 送る間は、押している Shift・Ctrl（&sk の Shift も）を隠す（Shift を押したままでも ← で文字を
 *   選択しないように。引数に詰めた LS(N1) などの Shift は隠さない。Alt・Win は隠さない）。
 *
 * かな配列モードでないときも使える（かなのレイヤーと、ほかのレイヤーに、同じキーを置ける）。
 * IME オン（LANGUAGE_1）を打鍵の前に送るのは次のとき:
 * - かな配列モードでないとき: SQ_IME で書いたキーは毎回送る（SQ で書いたキーは送らない）。
 * - かな配列モード中: SQ_IME かどうかに関係なく、かな・記号を ime-resync-ms 以上打っていなかったときだけ送る
 *   （ime-resync-ms が 0 なら送らない。かな配列モードに入るときに IME オンを送っている）。
 */

#define DT_DRV_COMPAT zmk_behavior_kana_seq

#include <zephyr/device.h>
#include <zephyr/logging/log.h>
#include <drivers/behavior.h>

#include <zmk/behavior.h>

#include <dt-bindings/zmk/hid_usage_pages.h>
#include <dt-bindings/zmk/keys.h>
#include <dt-bindings/zmk/modifiers.h>

#include <dt-bindings/lalapad/seq.h>

#include "kana_output.h"

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

/* 1 回に送る打鍵の数の上限（引数 2 つに 3 つずつ） */
#define SEQ_MAX_KEYS (2 * SQ_KEYS_PER_PARAM)

struct behavior_kana_seq_config {
    uint32_t tap_ms;
    uint32_t wait_ms;
    uint32_t ime_resync_ms;
};

// behavior のノードがないとき（かな入力のほかの behavior だけを使うとき）に未使用の警告を出さない
#if DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT)

static int on_kana_seq_binding_pressed(struct zmk_behavior_binding *binding,
                                       struct zmk_behavior_binding_event event) {
    const struct device *dev = zmk_behavior_get_binding(binding->behavior_dev);
    const struct behavior_kana_seq_config *cfg = dev->config;

    if (kana_mode_exiting()) {
        // かな配列モードの解除処理中（IME オフの後に打鍵が出ないよう捨てる）
        LOG_DBG("Kana mode exiting, dropped key sequence");
        return ZMK_BEHAVIOR_OPAQUE;
    }

    bool ime_on = false;
    uint32_t resync_ms = 0;
    if (kana_input_enabled()) {
        // かな配列モード中: かなと同じく、しばらく打っていなかったときだけ IME オンを先に送る
        ime_on = cfg->ime_resync_ms > 0;
        resync_ms = cfg->ime_resync_ms;
    } else if (binding->param1 & SQ_IME_FLAG) {
        // それ以外: IME の状態がわからないので、毎回 IME オンを先に送る
        ime_on = true;
    }

    // 引数に詰めた打鍵を取り出す（0 のところは飛ばす）
    uint32_t keys[SEQ_MAX_KEYS];
    size_t keys_len = 0;
    const uint32_t params[] = {binding->param1, binding->param2};
    for (size_t p = 0; p < ARRAY_SIZE(params); p++) {
        for (int i = 0; i < SQ_KEYS_PER_PARAM; i++) {
            const uint32_t packed = (params[p] >> (i * SQ_KEY_BITS)) & SQ_KEY_MASK;
            if (packed == 0) {
                continue;
            }
            const uint32_t id = packed & 0xFF;
            uint32_t key = ZMK_HID_USAGE(HID_USAGE_KEY, id);
            if (packed & SQ_KEY_SHIFT) {
                key = LS(key);
            }
            keys[keys_len++] = key;
        }
    }
    if (keys_len == 0) {
        LOG_WRN("Key sequence: no keys");
        return ZMK_BEHAVIOR_OPAQUE;
    }

    // IME オンを登録できなかったとき（または「離す」を再試行中）は、順番を守るため打鍵は送らない
    const int ret = kana_output_send_keys(&event, keys, keys_len, cfg->tap_ms, cfg->wait_ms,
                                          ime_on, resync_ms);
    if (ret < 0) {
        // -EBUSY / -ENOSPC: その打鍵から先は登録していない。-EAGAIN: 「離す」は自動で再試行される。
        // いずれも残りは送っていない（順番が崩れないように）
        LOG_WRN("Behavior queue busy/full (err %d), dropped (rest of) key sequence", ret);
    }

    return ZMK_BEHAVIOR_OPAQUE;
}

static int on_kana_seq_binding_released(struct zmk_behavior_binding *binding,
                                        struct zmk_behavior_binding_event event) {
    return ZMK_BEHAVIOR_OPAQUE;
}

static const struct behavior_driver_api behavior_kana_seq_driver_api = {
    .binding_pressed = on_kana_seq_binding_pressed,
    .binding_released = on_kana_seq_binding_released,
};

#define KANA_SEQ_INST(n)                                                                           \
    KANA_CHECK_MS(n, tap_ms, 10000)                                                                \
    KANA_CHECK_MS(n, wait_ms, 10000)                                                               \
    KANA_CHECK_MS(n, ime_resync_ms, 60000)                                                         \
    static const struct behavior_kana_seq_config behavior_kana_seq_config_##n = {                 \
        .tap_ms = DT_INST_PROP(n, tap_ms),                                                         \
        .wait_ms = DT_INST_PROP(n, wait_ms),                                                       \
        .ime_resync_ms = DT_INST_PROP(n, ime_resync_ms),                                           \
    };                                                                                             \
    BEHAVIOR_DT_INST_DEFINE(n, NULL, NULL, NULL, &behavior_kana_seq_config_##n, POST_KERNEL,       \
                            CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, &behavior_kana_seq_driver_api);

DT_INST_FOREACH_STATUS_OKAY(KANA_SEQ_INST)

#endif // DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT)
