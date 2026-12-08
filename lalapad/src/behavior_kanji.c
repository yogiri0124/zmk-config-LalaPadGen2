/*
 * 漢字入力 behavior (&kanji_key)。部分漢直（よく使う漢字だけを直接打つ）用。
 *
 * `&kanji_key KJ_…` のように漢字の番号（1〜KJ_MAX_ID）を受け取り、その番号の「符号」をローマ字と同じく
 * キーの打鍵として送る。符号を漢字に変えるのは PC 側の IME のローマ字テーブル（Mozkey）で、
 * キーボードは漢字を送らない（どの番号がどの漢字かは docs/google-ime/kanji.tsv に書き、
 * docs/tools/gen_kanji.py でローマ字テーブルと dt-bindings/kana/kanji.h を作る。kanji.h の漢字は、
 * キーマップのエディタ Noxrix が名前として出すためだけに使う。ファームウェアには入らない）。
 * そのため、番号に対応する漢字を変えただけなら、ファームウェアの書き換えは要らない（ローマ字テーブルを PC に
 * 読み込み直すだけ）。名前（KJ_…）の番号を変えたときは、ビルドしたときの番号の符号を送るので、書き換えが要る。
 *
 * 符号: 「;」＋英字 2 文字（番号 n なら 2 文字目は 'a' + n / 26、3 文字目は 'a' + n % 26）。
 * 「;」は英語配列でも日本語配列でも同じキーコード（SEMICOLON）で同じ文字になるので、どちらの PC でも同じ符号になる。
 *
 * &kana_key と同じ送り方をする（同じ送信キューに並ぶので、直前のかなを追い越さない。かなと漢字が一続きの
 * 確定前の文字になる。送る間は Shift・Ctrl を隠す。しばらく打っていなかったら IME オンを先に送る）。
 * かな配列モードでないときと、解除処理中は送らずに捨てる（IME オフのときに「;ab」が入らないように）。
 *
 * かなキーの同時押しで漢字を出す仕組み（kanji_chord.c）も、ここの送り方（kanji_output_send）を使う。
 */

#define DT_DRV_COMPAT zmk_behavior_kanji

#include <zephyr/device.h>
#include <zephyr/logging/log.h>
#include <drivers/behavior.h>

#include <zmk/behavior.h>

#include <dt-bindings/kana/kanji.h>
#include <dt-bindings/lalapad/ctx.h>
#include <dt-bindings/zmk/keys.h>

#include "context.h"
#include "kana_output.h"
#include "kanji_chord.h"
#include "kanji_output.h"

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

/* 符号の 2・3 文字目に使う英字（26 文字なので、番号は 26 × 26 - 1 まで） */
static const uint32_t kanji_letters[] = {A, B, C, D, E, F, G, H, I, J, K, L, M,
                                         N, O, P, Q, R, S, T, U, V, W, X, Y, Z};

BUILD_ASSERT(ARRAY_SIZE(kanji_letters) == 26, "kanji code letters must be a-z");
BUILD_ASSERT(KJ_MAX_ID == 26 * 26 - 1, "KJ_MAX_ID must match the 2-letter code space");

// behavior のノードがないとき（入力処理など、同じモジュールのほかの部分だけを使うとき）に未使用の警告を出さない
#if DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT)

/* 漢字の番号 id の符号を送る（&kanji_key と、かなキーの同時押し（kanji_chord.c）から使う） */
int kanji_output_send(const struct zmk_behavior_binding_event *event, uint32_t id) {
    if (id == 0 || id > KJ_MAX_ID) {
        LOG_WRN("Unknown kanji id %u", id);
        return -EINVAL;
    }

    if (!kana_input_enabled()) {
        // かな配列モードでない、または解除処理中（IME オフのときに符号がそのまま入らないよう捨てる）
        LOG_DBG("Kana input disabled, dropped kanji id %u", id);
        return -EPERM;
    }

    const uint32_t keys[] = {SEMICOLON, kanji_letters[id / 26], kanji_letters[id % 26]};

    // 同時押しの判定で預かっているかなを、先に決めて送る（送るのも、履歴に入るのも、この漢字より前にする。
    // 同時押しで決まった漢字を送るときは、預かっている分はもうない）
    kanji_chord_flush();
    // 直前の文字の履歴（&ctx）には、符号の打鍵ではなく、漢字 1 文字として入れる
    context_record(CX_KANJI(id));

    // かなと同じく、しばらく打っていなかったら IME オンを先に送る（kana_output の ime-resync-ms が 0 なら送らない）。
    // 登録できなかったときは、順番を守るため残りを送らない
    const int ret = kana_output_send_keys(event, keys, ARRAY_SIZE(keys), KANA_IME_RESYNC);
    if (ret < 0) {
        // -EBUSY / -ENOSPC: その打鍵から先は登録していない。-EAGAIN: 「離す」は自動で再試行される
        LOG_WRN("Behavior queue busy/full (err %d), dropped (rest of) kanji id %u", ret, id);
    }
    return ret;
}

static int on_kanji_binding_pressed(struct zmk_behavior_binding *binding,
                                    struct zmk_behavior_binding_event event) {
    kanji_output_send(&event, binding->param1);
    return ZMK_BEHAVIOR_OPAQUE;
}

static int on_kanji_binding_released(struct zmk_behavior_binding *binding,
                                     struct zmk_behavior_binding_event event) {
    return ZMK_BEHAVIOR_OPAQUE;
}

static const struct behavior_driver_api behavior_kanji_driver_api = {
    .binding_pressed = on_kanji_binding_pressed,
    .binding_released = on_kanji_binding_released,
};

#define KANJI_INST(n)                                                                              \
    BEHAVIOR_DT_INST_DEFINE(n, NULL, NULL, NULL, NULL, POST_KERNEL,                                \
                            CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, &behavior_kanji_driver_api);

DT_INST_FOREACH_STATUS_OKAY(KANJI_INST)

#endif // DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT)
