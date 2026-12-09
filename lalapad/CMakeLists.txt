# このリポジトリの自作モジュール（かな入力・記号キー・漢字入力、直前の文字で出すものが変わるキー、修飾キーで出すキーが変わるキー、リーダーキー、キーの固定（修飾キー・クリックなど）・固定の解除、
# オートマウスレイヤー、レイヤーの固定、Alt コード入力、修飾キーを押したままキーを続けて送るキー、
# トラックパッドのモード（カーソル低速・スクロールスナップ・キー操作に変える）、キー位置の送信、
# トラックパッドのキー位置の出来事の中継）。
# behavior と入力処理は keymap を処理する側（central）でだけビルドする（Kconfig の LALAPAD_CENTRAL で、
# 右＝子機では各シンボルが n になる）。
target_include_directories(app PRIVATE include)

# 右（子機）とのつながりの状態（オートマウス・tp_keys・キー位置の中継が使う）
target_sources_ifdef(CONFIG_LALAPAD_CENTRAL app PRIVATE src/split_link.c)
# 押している修飾キーを PC へ送るレポートから隠す仕組み（かな・Alt コード・&morph が分け合う）
target_sources_ifdef(CONFIG_LALAPAD_CENTRAL app PRIVATE src/mod_mask.c)

# 最初に足す: 入力スレッドから出たキー位置の出来事を預かり、ほかのモジュール（と ZMK 本体）の処理を
# システムワークキューで行わせるため（listener はリンクの順に呼ばれる）
target_sources_ifdef(CONFIG_ZMK_POSITION_RELAY app PRIVATE src/position_relay.c)
# リーダーキー（&leader）は、中継のすぐ後に足す: 始まっている間のキー位置の出来事を、ほかのモジュール（と ZMK 本体）に
# 渡さずに受け取るため
target_sources_ifdef(CONFIG_ZMK_BEHAVIOR_LEADER app PRIVATE src/behavior_leader.c)
# キーコードの出どころのキー位置（キーの固定の &word・打鍵の記録が使う）は、キー位置の出来事を止める listener（中継・
# リーダーキー）の後ろで、コンボ・hold-tap（ZMK 本体）より前に足す: 押した順に、時刻と位置を覚える
target_sources_ifdef(CONFIG_LALAPAD_CENTRAL app PRIVATE src/key_origin.c)
# 打鍵の記録（tp_keys の「打鍵中の誤タッチ」が使う）は、キーコードを預かる listener（Alt コード・キーの固定）より前に
# 足す: 預けられて後から通し直される入力も、押した時点で 1 回だけ数えるため
target_sources_ifdef(CONFIG_ZMK_TP_KEYS app PRIVATE src/typing_activity.c)
if(CONFIG_ZMK_BEHAVIOR_KANA)
  target_sources(app PRIVATE
    src/kana_output.c
    src/behavior_kana.c
    src/behavior_kana_seq.c
    src/behavior_kana_mode.c
    src/behavior_kana_sync.c
    src/behavior_kanji.c
    src/kanji_chord.c
  )
endif()
# 修飾キーを押したまま送るキー（&carry）・キーの固定は、Alt コードより前に足す: Alt コードは送っている間のキー入力を預かり、送り終えて
# から自分の listener の次から通し直すので、後ろにあると、預けられた入力を（自分が送ったものも含めて）後から見て、
# 届いた時点と違う状態で判定してしまう。前にあれば、どの入力も届いた時点で見る（Alt コードが自分で送るキーは、
# ZMK 本体の hold-tap・sticky key より後から流すので、自作モジュールの listener には届かない。どちらもないビルドでは
# alt_code_is_own_event で見分ける）
target_sources_ifdef(CONFIG_ZMK_BEHAVIOR_CARRY app PRIVATE
  src/behavior_carry.c
)
# 直前の文字で出すものが変わるキー（&ctx と、位置の規則）も、同じ理由で Alt コードより前に足す（履歴は、入力が届いた順に取る）。
# 位置の規則で差し替えるキーコードは、ここで止める（後ろの listener（キーの固定など）と PC には、規則のキーの分だけが届く）
target_sources_ifdef(CONFIG_ZMK_BEHAVIOR_CONTEXT app PRIVATE
  src/behavior_context.c
)
# 修飾キーで出すキーが変わるキー（&morph）
target_sources_ifdef(CONFIG_ZMK_BEHAVIOR_MORPH app PRIVATE
  src/behavior_morph.c
)
# 文の表（&text。キー・Alt コードの文字・かなの並びを送る。かなの送信の列と、Alt コードの送り方を使う）
target_sources_ifdef(CONFIG_ZMK_BEHAVIOR_TEXT app PRIVATE
  src/behavior_text.c
)
# キーをまとめて送り、押している間くり返すキー（&burst）
target_sources_ifdef(CONFIG_ZMK_BEHAVIOR_BURST app PRIVATE
  src/behavior_burst.c
)
target_sources_ifdef(CONFIG_ZMK_BEHAVIOR_LATCH app PRIVATE
  src/behavior_latch.c
  src/latch_word.c
)
target_sources_ifdef(CONFIG_ZMK_BEHAVIOR_LOCK_CLEAR app PRIVATE
  src/behavior_lock_clear.c
)
target_sources_ifdef(CONFIG_ZMK_BEHAVIOR_ALT_CODE app PRIVATE
  src/behavior_alt_code.c
)
target_sources_ifdef(CONFIG_ZMK_AUTO_MOUSE_LAYER app PRIVATE
  src/input_processor_auto_mouse_layer.c
)
target_sources_ifdef(CONFIG_ZMK_BEHAVIOR_LAYER_LOCK app PRIVATE
  src/behavior_layer_lock.c
)
# トラックパッドのモード: 入力処理（働きを変えるところ）と、モードのキー（&tp。押している間、入力処理をオンにする）
target_sources_ifdef(CONFIG_ZMK_SCROLL_SNAP_GATE app PRIVATE
  src/input_processor_scroll_snap_gate.c
)
target_sources_ifdef(CONFIG_ZMK_CURSOR_SLOW app PRIVATE
  src/input_processor_cursor_slow.c
)
target_sources_ifdef(CONFIG_ZMK_TP_KEYS app PRIVATE
  src/tp_keys.c
)
target_sources_ifdef(CONFIG_ZMK_BEHAVIOR_TP app PRIVATE
  src/behavior_tp.c
)
# トラックパッドの区画の一覧（触れ始めた位置で、モードとタップ・ジェスチャーのキーを選ぶ。働きを変えるのは tp_keys.c）
target_sources_ifdef(CONFIG_ZMK_TP_ZONES app PRIVATE src/tp_zones.c)
# トラックパッドの基準の角度（動きを、keymap の表で決めた角度だけ回す入力処理）
target_sources_ifdef(CONFIG_ZMK_TP_ANGLE app PRIVATE src/input_processor_tp_angle.c)
# 状態の表（レイヤー・出力先・PC の Lock のランプなどが変わったときに、キーを出す）
target_sources_ifdef(CONFIG_ZMK_TRIGGERS app PRIVATE src/triggers.c)
# レイヤーの見分けの番号
target_sources_ifdef(CONFIG_ZMK_LAYER_IDS app PRIVATE src/layer_ids.c)
target_sources_ifdef(CONFIG_ZMK_KEY_STREAM app PRIVATE src/key_stream.c)
target_sources_ifdef(CONFIG_ZMK_KEY_STREAM_USB app PRIVATE src/key_stream_usb.c)
target_sources_ifdef(CONFIG_ZMK_KEY_STREAM_BLE app PRIVATE src/key_stream_ble.c)

# キーマップの後ろの listener（キーの固定の「続けて打つ間だけ」（&word）と、直前の文字で出すものが変わるキーの位置の規則が使う）: キーマップが割り当てを選び終えたキーを、選ばれた順に受け取る。
# listener はリンクの順に呼ばれ、app に足したファイルは ZMK 本体（コンボ・hold-tap・キーマップ）より前に並ぶので、
# これだけは別のライブラリにして、app より後ろにリンクする。キーマップの listener より後ろに並んだことは、
# リンクのときに確かめる（src/keymap_tail.ld。並びが違えばビルドが失敗する）
if(CONFIG_ZMK_BEHAVIOR_LATCH OR CONFIG_ZMK_BEHAVIOR_CONTEXT)
  zephyr_library_named(lalapad_keymap_tail)
  zephyr_library_sources(src/keymap_tail.c)
  zephyr_library_include_directories(${APPLICATION_SOURCE_DIR}/include)
  zephyr_linker_sources(SECTIONS src/keymap_tail.ld)
endif()
