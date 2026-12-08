/*
 * 打鍵の記録（トラックパッドの「打鍵中の誤タッチ」＝tp_keys.c の ignore-after-typing-ms が使う）。
 *
 * 打鍵: キーボードのキーコード（修飾キーは除く）の「押す」。次のものは数えない:
 * - トラックパッド由来のキー: タップ・ジェスチャーのキー位置（POS_TP_FIRST〜POS_TP_LAST）を押して出たキーコードと、
 *   トラックパッドの操作から behavior を呼んでいる間（typing_activity_exclude）に出たキーコード。
 * - Alt コードの送信が自分で送るキー（IME オフ／オン・テンキーの数字など）。
 *
 * キーコードを預かる listener（Alt コード・固定のキー）より前に置く（CMakeLists.txt）: Alt コードは、送っている間の
 * キー入力を預かり、送り終えてから自分の listener の次から通し直す。後ろにあると、送っている間の打鍵が、通し直す
 * まで届かず（その間に始まった誤タッチを通す）、届いたときの時刻で記録される（送り終えた後に、遅れて効く）。
 * 前にあれば、どのキーコードも、出た時点で 1 回だけ届く（通し直しは、預かった listener の次からなので届かない）。
 *
 * 記録するのはシステムワークキュー（listener）。読むのは入力スレッドからもあるので、時刻は atomic に持つ。
 */

#include <zephyr/kernel.h>
#include <zephyr/sys/atomic.h>

#include <zmk/event_manager.h>
#include <zmk/events/keycode_state_changed.h>
#include <zmk/events/position_state_changed.h>
#include <zmk/keys.h>

#include <dt-bindings/zmk/hid_usage_pages.h>

#include "alt_code.h"
#include "tp_positions.h"
#include "typing_activity.h"

/* 最後に打鍵した時刻（k_uptime_get_32）と、打鍵したことがあるか */
static atomic_t last_ms;
static atomic_t seen;
/* 数えない間か、最後に押されたキー位置がトラックパッド由来か（どちらもシステムワークキュー） */
static bool excluded;
static bool last_press_from_tp;

bool typing_activity_within(uint32_t ms) {
    if (!atomic_get(&seen)) {
        return false;
    }
    return k_uptime_get_32() - (uint32_t)atomic_get(&last_ms) < ms;
}

void typing_activity_exclude(bool on) { excluded = on; }

static int typing_activity_listener(const zmk_event_t *eh) {
    const struct zmk_position_state_changed *pos = as_zmk_position_state_changed(eh);
    if (pos != NULL) {
        if (pos->state) {
            last_press_from_tp = pos->position >= POS_TP_FIRST && pos->position <= POS_TP_LAST;
        }
        return ZMK_EV_EVENT_BUBBLE;
    }
    const struct zmk_keycode_state_changed *kc = as_zmk_keycode_state_changed(eh);
    if (kc != NULL && kc->state && kc->usage_page == HID_USAGE_KEY &&
        !is_mod(kc->usage_page, kc->keycode) && !excluded && !last_press_from_tp &&
        !alt_code_is_own_event(kc)) {
        atomic_set(&last_ms, (atomic_val_t)k_uptime_get_32());
        atomic_set(&seen, 1);
    }
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(typing_activity, typing_activity_listener);
ZMK_SUBSCRIPTION(typing_activity, zmk_position_state_changed);
ZMK_SUBSCRIPTION(typing_activity, zmk_keycode_state_changed);
