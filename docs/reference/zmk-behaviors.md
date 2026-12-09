# ZMK Behavior 一覧（ZMK v0.3.0）

キーマップの `bindings` に書く `&xxx` の早見表。**このリポジトリが固定している ZMK v0.3.0** の公式ドキュメント
（[Behaviors Overview](https://github.com/zmkfirmware/zmk/blob/v0.3.0/docs/docs/keymaps/behaviors/index.mdx)、
[Behavior 設定](https://github.com/zmkfirmware/zmk/blob/v0.3.0/docs/docs/config/behaviors.md)、
[Combo 設定](https://github.com/zmkfirmware/zmk/blob/v0.3.0/docs/docs/config/combos.md)）を確認して日本語でまとめたもの（2026-09-26）。
最新版の説明は [zmk.dev/docs/keymaps/behaviors](https://zmk.dev/docs/keymaps/behaviors)。最新版にあって v0.3.0 にない機能は使えない。

キーコード名は [zmk-keycodes.md](zmk-keycodes.md)、トラックパッド設定は [lalapadgen2-config.md](lalapadgen2-config.md) を参照。

## 基本ルール

- 1つのキー位置 = `&behavior` 1個 + その引数。引数の数（binding-cells）は behavior ごとに決まっている。
- 下の表の「引数」は**キーマップに書く値の数**。`BT_NXT` や `BL_ON` などの定数は中身が「コマンド 0」の2値に展開されるマクロなので、1つ書くだけで2セル分になる（`&bt` と `&bl` は2セル）。
- レイヤー番号は `keymap` ノード内の**定義順**で 0 から数える。このリポジトリでは `DEFAULT_LAYER`=0、`CONTROL_LAYER`=1、`SECONDARY_LAYER`=2、`TERTIARY_LAYER`=3、`SYSTEM_LAYER`=4、`MOUSE_LAYER`=5、`KANA_LAYER`=6、`KANA_L_LAYER`=7、`KANA_R_LAYER`=8、`KANA_SYM_LAYER`=9、`LEFT_HAND_LAYER`=10、`LEFT_HAND2_LAYER`=11、`LEFT_HAND3_LAYER`=12、`LEFT_HAND4_LAYER`=13 を `#define` している（エディタが数字で書いた `&mo 11` なども同じレイヤーを指す）。
- 引数に使う定数は include が必要：`bt.h`（`BT_*`）、`outputs.h`（`OUT_*`）、`pointing.h`（`LCLK`・`MOVE_*`・`SCRL_*`）、`keys.h`（キーコード）。このリポジトリの keymap は全部 include 済み。

## 組み込み behavior

### キー入力

| 書き方 | 引数 | 動作 |
| --- | --- | --- |
| `&kp キー` | 1 | キーを押す。`&kp LC(C)` のように修飾キー関数も使える |
| `&mt 修飾 キー` | 2 | 押し続けで修飾キー、タップでキー。既定は `hold-preferred`、200ms |
| `&kt キー` | 1 | キーの押下状態をトグルする |
| `&sk キー` | 1 | 次のキーと組み合わせて1回だけ効く（ワンショット）。既定 1000ms で解除 |
| `&gresc` | 0 | Shift か GUI が押されていれば `` ` ``、それ以外は Esc |
| `&caps_word` | 0 | 単語の間だけ Caps。`UNDERSCORE BACKSPACE DELETE` と英数字以外で解除 |
| `&key_repeat` | 0 | 直前に送ったキーをもう一度送る |

### その他

| 書き方 | 引数 | 動作 |
| --- | --- | --- |
| `&trans` | 0 | 透過。下のレイヤー（有効なもの）のキーを使う |
| `&none` | 0 | 何もしない。下のレイヤーにも渡さない |

### レイヤー

| 書き方 | 引数 | 動作 |
| --- | --- | --- |
| `&mo n` | 1 | 押している間だけレイヤー n を有効 |
| `&lt n キー` | 2 | 押し続けでレイヤー n、タップでキー。既定は `tap-preferred`、200ms |
| `&to n` | 1 | レイヤー n だけを有効にする（デフォルトレイヤーは残る） |
| `&tog n` | 1 | レイヤー n の有効/無効を切り替える |
| `&sl n` | 1 | 次のキーを押すまでレイヤー n（ワンショット） |

### マウス操作（`CONFIG_ZMK_POINTING=y` が必要。このリポジトリは有効）

| 書き方 | 引数 | 動作 |
| --- | --- | --- |
| `&mkp ボタン` | 1 | `LCLK`(`MB1`) `RCLK`(`MB2`) `MCLK`(`MB3`) `MB4` `MB5` |
| `&mmv 方向` | 1 | カーソル移動：`MOVE_UP` `MOVE_DOWN` `MOVE_LEFT` `MOVE_RIGHT` |
| `&msc 方向` | 1 | スクロール：`SCRL_UP` `SCRL_DOWN` `SCRL_LEFT` `SCRL_RIGHT` |

### 接続・出力

| 書き方 | 引数 | 動作 |
| --- | --- | --- |
| `&bt BT_SEL n` | 2 | BLE プロファイル n（0 始まり）を選ぶ |
| `&bt BT_NXT` / `&bt BT_PRV` | 1 | 次 / 前のプロファイル |
| `&bt BT_CLR` | 1 | **選択中プロファイルのペアリング情報を消す** |
| `&bt BT_CLR_ALL` | 1 | **全プロファイルのペアリング情報を消す** |
| `&bt BT_DISC n` | 2 | プロファイル n を切断（接続中かつ非選択のとき） |
| `&out OUT_USB` / `OUT_BLE` / `OUT_TOG` | 1 | 出力先を USB / BLE / 切替。選択はフラッシュに保存される |

- このキーボードの `BT_MAX_CONN` は 5（左＝central の `Kconfig.defconfig`）。うち1つは左右の分割接続に使う。`BT_SEL` の番号を追加・変更するときは、使えるプロファイル数を確認事項として報告する。

### リセット・電源・その他

| 書き方 | 引数 | 動作 |
| --- | --- | --- |
| `&sys_reset` | 0 | 再起動 |
| `&bootloader` | 0 | ブートローダーに入る（書き込み待ち） |
| `&soft_off` | 0 | 電源オフ。追加の有効化設定が必要（公式の Soft Off ページ参照） |
| `&ext_power EP_ON` / `EP_OFF` / `EP_TOG` | 1 | 外部電源出力の制御。有効化設定が必要 |
| `&studio_unlock` | 0 | ZMK Studio のロック解除。**このキーボードは未使用**（ZMK Studio を入れていない） |
| `&bl BL_ON` / `BL_OFF` / `BL_TOG` / `BL_INC` / `BL_DEC` / `BL_CYCLE` | 1 | バックライト。**このキーボードは未使用** |
| `&bl BL_SET 値` | 2 | バックライトの明るさを指定（値が必須）。**未使用** |
| `&rgb_ug RGB_TOG` など | 1 | RGB アンダーグロー。**このキーボードは未使用**（LED は rgbled_widget） |

誤操作が困るもの（`BT_CLR`、`BT_CLR_ALL`、`&bootloader`、`&sys_reset`、`&soft_off`）を割り当てる・移動するときは、報告に明記する。

## 自分で定義する behavior（`/ { behaviors { ... }; };` に書く）

### Hold-Tap（`compatible = "zmk,behavior-hold-tap"`、`#binding-cells = <2>`）

| プロパティ | 既定 | 意味 |
| --- | --- | --- |
| `bindings` | 必須 | `<&押し続け用>, <&タップ用>`（引数なしで書く） |
| `flavor` | `"hold-preferred"` | `hold-preferred`：時間切れか他キー押下で hold／`balanced`：時間切れか他キーの押して離すで hold／`tap-preferred`：時間切れだけで hold／`tap-unless-interrupted`：時間内に他キーが押されたときだけ hold |
| `tapping-term-ms` | 既定なし（必ず書く。&mt/&lt は 200） | hold と判定するまでの時間 |
| `quick-tap-ms` | 無効 | この時間内に2回目を押すと、押し続けてもタップ扱い |
| `require-prior-idle-ms` | 無効 | 直前にこの時間内で他キーを押していたら即タップ |
| `retro-tap` | false | 他キーを押さずに離したら、時間切れでもタップを出す |
| `hold-while-undecided` / `-linger` | false | 判定前から hold を出しておく |
| `hold-trigger-key-positions` | なし | ここにない位置のキーが押されたらタップ扱い（ホームロウ mod 向け） |
| `hold-trigger-on-release` | false | 上の判定をキーを離すまで遅らせる |

### Tap Dance（`"zmk,behavior-tap-dance"`、`#binding-cells = <0>`）

- `bindings = <&kp A>, <&kp B>, ...;` 1回目・2回目…のタップで使うものを並べる。`tapping-term-ms` 既定 200。
- 中に hold-tap を入れると、その回数で押し続けたときに hold 側が動く。

### Mod-Morph（`"zmk,behavior-mod-morph"`、`#binding-cells = <0>`）

- `bindings = <&通常時>, <&修飾キー押下時>;`、`mods = <(MOD_LSFT|MOD_RSFT)>;`。
- `keep-mods` を指定すると、その修飾キーを外さずに送る。

### Macro

| compatible | `#binding-cells` | 用途 |
| --- | --- | --- |
| `"zmk,behavior-macro"` | `<0>` | 固定の操作列 |
| `"zmk,behavior-macro-one-param"` | `<1>` | 引数1つを中に渡す |
| `"zmk,behavior-macro-two-param"` | `<2>` | 引数2つを中に渡す |

- 制御：`&macro_tap`（既定）、`&macro_press`、`&macro_release`、`&macro_pause_for_release`、`&macro_wait_time ms`、`&macro_tap_time ms`、`&macro_param_1to1` など。
- `wait-ms` 既定 15、`tap-ms` 既定 30。`&macro_press` で押したものは必ず `&macro_release` で離す。
- 例：`bindings = <&macro_tap &kp Z &kp M &kp K>;`
- エディタ管理の `&mc0`〜 は、頼まれない限り書き換えない（AGENTS.md）。

### Sticky Key / Sticky Layer の調整

`&sk { release-after-ms = <2000>; };` のように既存ノードの値を変えられる。既定値は2つで異なる（v0.3.0 の `app/dts/behaviors/sticky_key.dtsi` で確認）。

| プロパティ | `&sk` の既定 | `&sl` の既定 |
| --- | --- | --- |
| `release-after-ms` | 1000 | 1000 |
| `quick-release` | false（次のキーを**離したとき**に解除） | **true**（次のキーを**押したとき**に解除） |
| `lazy` | false | false |
| `ignore-modifiers` | true（修飾キーを押しても解除されない） | **false**（修飾キーを押すと解除される） |

### Caps Word の調整

- `&caps_word { continue-list = <UNDERSCORE MINUS>; };`、`mods`（既定 `MOD_LSFT`）。

### Key Toggle / Toggle Layer の調整

- `toggle-mode` を `on` / `off` / `flip`（既定）で指定した別インスタンスを作れる（例：オンにしかしない `&tog_on`）。

## Combos（`/ { combos { compatible = "zmk,combos"; ... }; };`）

| プロパティ | 既定 | 意味 |
| --- | --- | --- |
| `bindings` | 必須 | 発動する behavior（例：`<&kp ESCAPE>`） |
| `key-positions` | 必須 | 同時押しするキー位置（0〜67） |
| `timeout-ms` | 50 | この時間内に全キーを押すと発動 |
| `require-prior-idle-ms` | 無効 | 直前に他キーを押していたら対象外 |
| `slow-release` | false | 全キーを離したときに解除（既定はどれか1つ離したら解除） |
| `layers` | 全レイヤー | 有効にするレイヤー番号の一覧 |

- 同時に有効になれるコンボは 4 個まで（`CONFIG_ZMK_COMBO_MAX_PRESSED_COMBOS`）。

## Conditional Layers（`compatible = "zmk,conditional-layers"`）

- `if-layers = <2 3>; then-layer = <4>;` 2 と 3 が両方有効なとき 4 を有効にする（このリポジトリの現状の設定。keymap では名前で書いている）。

## このリポジトリ独自の behavior（消さない・依頼なく変えない）

| 名前 | 中身 | 書き方 |
| --- | --- | --- |
| `&mt2` | hold-tap（`tap-preferred`、200ms、quick-tap 200、require-prior-idle 125、`<&kp>, <&kp>`。元のファームウェアと同じ設定。直前の打鍵から 125ms 以内に押すと、長押ししても Shift などにならず rrrr と連続入力になる） | `&mt2 押し続けキー タップキー` |
| `&zip_dyn_scale` | トラックパッドの倍率を増減・リセット（ドライバ v1.0.0） | `&zip_dyn_scale 対象 操作` |
| `&zip_dyn_scale_set` | トラックパッドの倍率を直接指定 | `&zip_dyn_scale_set 対象 値` |

- `zip_dyn_scale` 系の定数（`zip_dynamic_scale.h`）：対象 `ZDS_XY`（カーソル）`ZDS_SC`（スクロール）`ZDS_ALL`（両方）、操作 `ZDS_INC` `ZDS_DEC` `ZDS_RST`。
  `zip_dyn_scale_set` の値は 10 倍表記（`10`＝1.0 倍、`5`＝0.5 倍、`15`＝1.5 倍）。
- トラックパッドのクリック・ジェスチャーは、ドライバの `trackpad-to-pos` によってキー位置 52〜67 の押下として届く（`lalapad/include/dt-bindings/lalapad/tp_positions.h` の `POS_TP_*`。shield の `lalapadgen2.dtsi`、keymap（オートマウスの `excluded-positions` など）、自作モジュールの C が読む）。だから keymap の 52〜67 番目に書いたものが、それぞれのジェスチャーの動作になる。
- 出典：[zmk-driver-iqs9151 v1.0.0 behavior_input_processor_reference.md](https://github.com/ShiniNet/zmk-driver-iqs9151/blob/v1.0.0/documents/behavior_input_processor_reference.md)

### 自作モジュール `lalapad/` の behavior・入力処理

ソースは `lalapad/src/`、プロパティの定義は `lalapad/dts/bindings/`。behavior のインスタンスは keymap の `behaviors` で定義している（Keymap Editor が keymap 内の定義しか認識しないため）。

| compatible | keymap での名前 | 引数 | 主なプロパティ | 働き |
| --- | --- | --- | --- | --- |
| `zmk,behavior-kana` | `kana_key` | 1（`KN_…` `KE_…`。`dt-bindings/kana/kana.h`） | なし（時間は `kana_output`） | かな1文字のローマ字、Space・Enter・Backspace・Esc・Tab を送信キューで順に送る |
| `zmk,behavior-kanji` | `kanji_key` | 1（`KJ_…`。`dt-bindings/kana/kanji.h`。1〜675） | なし（時間は `kana_output`） | 漢字の番号の符号（`;`＋英字 2 文字）を、かなと同じ送信キューで送る（PC 側のローマ字テーブルが漢字に変える。かなモードの間だけ働く。表は `docs/google-ime/kanji.tsv`、`docs/tools/gen_kanji.py` で作る。表の「同時押し」の列に書いたかなのキーを同時に押しても、その漢字を送る（lalapad/src/kanji_chord.c。レイヤーを使わない）） |
| `zmk,behavior-kana-mode` | `kana_sw` | 1（`KANA_SW_ON` `KANA_SW_OFF`） | `layer`（必須。かな単打面の番号）、`sub-layers`（抜けるときにいっしょに解除するレイヤー）。時間は `kana_output` | かなモードのオン・オフ（IME とかなレイヤーの切り替え） |
| `zmk,behavior-kana-seq` | `seq` | 2（打鍵を 3 つずつ詰めた値。`SQ(a, b, c)`。1 つ目の引数は `SQ_IME(a, b, c)` でも書ける。`dt-bindings/lalapad/seq.h`。使わないところは 0） | なし（時間は `kana_output`） | 送る打鍵は引数で選ぶ（`&seq SQ_IME(Z, DOT, Z) SQ(DOT, 0, 0)`、`&seq SQ(LPAR, RPAR, LEFT) 0`。詰められるのはキーボードのキーと、その左 Shift つき）。決まった打鍵の列を、かなと同じ送信キューで送る。`SQ_IME` で書くと、かなモードでないとき、打つ前に毎回 IME オンを送る |
| `zmk,behavior-alt-code` | `alt` | 2（1 文字目と 2 文字目の文字コード。日本語 Windows では Shift_JIS。2 文字目が 0 なら 1 文字だけ。1 つ目を `ALT_PAIR(…)`・`ALT_BACK(回数, …)` で包むと、送り終えた後に ← を送る。`dt-bindings/lalapad/alt.h`） | `commit-ime`、`tap-ms` `wait-ms`、`multi-tap-ms` `multi-wait-ms`（2 文字送るときの時間。既定 10）、`ime-wait-ms` | 送る文字は引数で選ぶ（`&alt 0x8E9E 0`、`&alt ALT_PAIR(0x8167) 0x8168`）。Windows の Alt コードで文字を送る（先に並んでいるかななどの送信を待ってから送る。送信中のほかのキー入力は預かり、送り終えてから届いた順に通す。押すと Num Word を終える） |
| `zmk,behavior-latch` | `hold` `lock` `on` `off` `once` `word` | 2（対象の番号 `LT_…`、対象に渡す引数。引数を使わない対象には 0。`LATCH(対象, 引数)` で 1 つ目にまとめて書ける（2 つ目は 0）。引数を 1 つしか渡せない hold-tap の中のキーなどに入れるときに使う。引数が 24 ビットに収まらないと、ビルドが止まる） | `mode`（必須。`LATCH_HOLD` `LATCH_TOGGLE` `LATCH_ON` `LATCH_OFF` `LATCH_ONESHOT` `LATCH_WORD`。`dt-bindings/lalapad/latch.h`）、`lock-on-repeat`（`LATCH_ONESHOT` だけ。待っている間にもう一度押すと固定）、`tap-ms`（`LATCH_WORD` だけ。既定 200。押してから離すまでがこの時間以内で、ほかのキーを押していなければタップ） | キーの固定。形ごとに 1 つずつ定義し、何に効かせるかは引数で選ぶ（`&lock LT_KP LSHFT`、`&once LT_MKP LCLK`、`&lock LT_LAYER MOUSE_LAYER`、`&on LT_TP TP_DIAL`、`&lock LT_KANA 0`）。押している間だけ効くキーは、指で押し続けているのと同じ状態にする（固定で「押した」、やめるときに「離した」を送る）。状態（オフ・次のキーまで・続けて打つ間だけ・固定）は対象と引数の組ごとに 1 つで、どの形のキーからも同じ状態を見る。次のキーまでは、修飾キー以外のキーコードの次のキーを離したとき、その前に別のキーを押したとき、クリックを離したときにやめる（時間では切れない。オンとオフの組の対象は、次に押したキー位置を離したとき。離す前に押した別のキーにもかかる）。続けて打つ間だけ（`&word`）は、押した瞬間にオンにし、タップなら続けるキーを打っている間は続け（条件は `zmk,word-rules`）、長押しなら離したときにやめる。続いている間に押し続けると引き継ぐ。Alt コードのキーを押すと終わる。接続先の切り替えと `lock_clear` ですべてやめる。同時にオンにしておけるのは `CONFIG_ZMK_BEHAVIOR_LATCH_MAX_ACTIVE`（既定 16）個まで |
| `zmk,latch-targets`（behavior ではない） | `latch_targets`（keymap のルート） | — | 子ノード 1 つが対象 1 つ（番号は書いた順に 0 から。keymap の `#define LT_…`）。子ノードのプロパティ: `bindings`（押している間だけ効くキー 1 つ、または、オンのキーとオフのキーの 2 つ）、`param-bindings`（押している間だけ効く、引数 1 つの behavior の名前だけ。`<&kp>`）、`release-with-layer`（固定のキーを押したレイヤーの解除でやめる）、`state-layer`（組だけ。このレイヤーが有効かどうかをオンの印に使う）、`param-is-state-layer`（`param-bindings` だけ。割り当ての引数のレイヤーをオンの印に使う。レイヤーの固定用） | `zmk,behavior-latch` で選べる対象の一覧。中のキーが `&mkp` の対象は、同じボタンのクリックでもやめる。`release-with-layer` がなければ、中のキーには Default のレイヤーで押したものとして渡す |
| `zmk,behavior-lock-clear` | `lock_clear` | 0 | — | 固定をすべてやめる（`zmk,behavior-latch` でオンにしたもの全部と次のキーまでの待ち、固定のキーを通さない `zmk,behavior-layer-lock` の固定） |
| `zmk,word-rules`（behavior ではない） | `word_rules`（keymap のルート） | — | 子ノード 1 つが、対象と引数の組 1 つの条件: `target = <対象 引数>`（必須）、`continue-positions`（続けるキーの位置の番号。位置だけを書いた行は、並べていない位置のキーの「押す」をキーマップが処理し終えたところで終える。そのキーにはまだ効いていて、次のキーからは効かない。数えるのはキーマップに届いた順で、コンボ・hold-tap が預かったキーは届いたときに数え、成立したコンボのキーは数えない。キーコードの条件も書いた行は、並べた位置のキーは続け、ほかのキーは出たキーコードで決める。キーコードがどの位置のキーのものかは、押した時刻で突き合わせる。マクロなど、後から送るキーコードは、位置のないものとしてキーコードで決める）、`continue-list`、`ignore-numbers`、`ignore-alphas`、`ignore-modifiers`、`exit-layers` | `&word`（`zmk,behavior-latch` の `LATCH_WORD`）の、続ける条件の表。行がない組・条件を書かない行は、次のキーで終える。キーコードで終えるとき、レイヤーならそのキーはそのレイヤーのキーとして出る。修飾キーならそのキーには付かない。オンとオフの組の対象には、キーコードの条件は書けない（ビルドが止まる）。`exit-layers` のレイヤーが有効になったら終える（このリポジトリでは記号レイヤー。数字＋記号でシステムレイヤーにならないように）。有効な間は始めない。始めたキーの位置は数えない。Alt コードのキーが自分で送るキーでは終わらない。このリポジトリでは Num Word（`target = <LT_MO SECONDARY_LAYER>`。33 の `&word LT_MO SECONDARY_LAYER`） |
| `zmk,behavior-layer-lock` | `lyr_hold` | 1（レイヤー番号） | — | 押している間、引数のレイヤーを固定する（Layer Lock。固定している間は、そのレイヤーが解除されてもすぐ有効にし直す。離すと固定をやめて、そのレイヤーを解除する。オートマウスレイヤーなら解除せず時間を数え直す。Default と conditional_layers の then-layer は固定しない。かなのレイヤー（kana_sw の layer・sub-layers）の固定は、かなモードを抜けるとやめる（layer_lock_forget））。keymap では、`zmk,latch-targets` の対象 `LT_LAYER` として使う（`&lock LT_LAYER MOUSE_LAYER`） |
| `zmk,behavior-carry` | `carry` | 2（押したままにする修飾キー、送るキー） | `timeout-ms`（既定 0＝時間では離さない。keymap で 10000。送るキーを離してからこの時間たったら、修飾キーを離す） | 修飾キーを押したまま、キーを続けて送る（`&carry LALT TAB` でウィンドウの切り替え、`&carry LALT LS(TAB)` で逆向き、`&carry LCTRL TAB`）。最初に押したときに修飾キーを押したままにして送るキーを送り、押すたびに送るキーを送る。押し始めたレイヤーの解除、ほかのキー（キーコードを送るもの。Alt コードの送信が自分で送るキーを除く）の押下、接続先の切り替え、別の修飾キーの `&carry` の押下で修飾キーを離す（同じ修飾キーのキーどうしは修飾キーを共有）。Default に置いたときと、コンボ・hold-tap（`&mt` など）の中から押したときは、レイヤーの解除では離さない |
| `zmk,behavior-burst` | `burst` | 2（送るキー、1 度に送る回数 1〜100） | `delay-ms`（既定 400）、`interval-ms`（既定 80）、`tap-ms`・`gap-ms`（既定 5） | キーを回数ぶん続けて送り、押している間くり返す |
| `zmk,behavior-text` | `text` | 1（文の番号。`texts` に書いた順に 0 から） | — | 文の表 `zmk,texts`（keymap のルートの `texts`。1 つだけ。behavior ではない）の文を送る。子ノード 1 つが文 1 つ: `steps`（1〜200 個。`dt-bindings/lalapad/text.h`: キー、`TX_ALT(文字コード)`、`TX_KANA(番号)`、`TX_KANJI(番号)`、`TX_REP(回数)`、`TX_WAIT(ms)`）、`ime`（かな配列モードでないとき、IME オンを先に送る）。ルートに `alt-code = <&alt>`（`TX_ALT` に使う Alt コードのキーの定義） |
| `zmk,behavior-leader` | `leader` | 1（リーダーの番号。ふつうは 0） | — | リーダーキー。押すと始まり、その後に押したキーの位置の並びが `zmk,leader-sequences` の並び（同じ番号・`layers` が合うもの）と同じになったら、その `bindings` のキーを押してすぐ離す。始まっている間のキーは、キーマップ（combos・hold-tap を含む）にもほかのモジュールにも渡らない。同じ並びでもっと長い候補があるときは、次のキーか時間切れを待つ（続かなければ短いほうを出し、そのキーはふつうに渡す）。どの並びにも続かないキーは、何も出さずに終わる（そのキーは捨てる）。始めたリーダーキーをもう一度押すと、やめる |
| `zmk,leader-sequences`（behavior ではない） | `leader_sequences`（keymap のルート。1 つだけ） | — | `timeout-ms`（既定 1000。1〜60000）。子ノード 1 つが並び 1 つ: `key-positions`（必須。順に押すキーの位置。1〜8 個）、`bindings`（必須。出すキー 1 つ）、`layers`（このレイヤーのどれかが有効なときだけ使う）、`leader`（既定 0。`&leader` の引数） | `&leader` の並びの表。同じ並びがいくつも当てはまるときは、`layers` に書いた有効なレイヤーがいちばん上のものを使う（`layers` のない並びは、いちばん下。同じなら先に書いたもの）。子ノードがなくてもよい |
| `zmk,behavior-morph` | `morph` | 2（ふつうのときのキー、修飾キーを押しているときのキー。どちらもキーコード。0 なら何も出さない） | `mods`（既定 `(MOD_LSFT\|MOD_RSFT)`。きっかけにする修飾キー） | 修飾キーを押しているかどうかで、出すキーが変わる（`&morph COMMA SEMI`、`&morph N1 LS(N2)`）。押したときに `mods` のどれかを押していれば（`&sk`・固定を含む）2 つ目のキーを押し、その間は `mods` を PC へ送るレポートから隠す（2 つ目のキーに付けた修飾キーは隠れない。その間に押したほかのキーにも `mods` がかからない）。離すときは、押したほうを離す。隠す設定は、かな・Alt コードと分け合う（ZMK の mod-morph とは併用しない） |
| `zmk,behavior-context` | `ctx` | 1（このキーの名前。`CX(番号)`、ふつうのキー、`CX_KANA(KN_…)`、`CX_KANJI(KJ_…)`。`dt-bindings/lalapad/ctx.h`） | — | 直前の文字で出すものが変わるキー（位置のないコンボ・hold-tap のタップ側や、専用のキーに置く。レイヤーに置いてあるキーの出す文字を変えるだけなら、このキーは置かずに、`zmk,context-rules` に位置の規則 `key-positions` を書く）。押したとき、`zmk,context-rules` の同じ `key` の規則のうち、当てはまるもの（選び方は `zmk,context-rules` の行）の `bindings` のキーを押す（離したら離す）。当てはまる規則がなければ、引数の文字を出す（`CX(番号)` は何も出さない）。引数が 1 つなので hold-tap のタップ側に置ける。履歴: ふつうのキーはキーコードの「押す」から（英字は Shift を区別しない。数字・記号は Shift つきを別の文字に）、かな・漢字は 1 文字として。Space・Enter・Tab で語の頭（`CX_START`）、Backspace で 1 つ戻す、文字でないキー・Ctrl／Alt／Win といっしょのキー・クリック・接続先の切り替え・かなモードのオン／オフ・Alt コードで空にする。8 文字まで |
| `zmk,context-rules`（behavior ではない） | `context_rules`（keymap のルート。1 つだけ） | — | 子ノード 1 つが規則 1 つ: どのキーの規則かを `key-positions`（キーの位置。いくつでも。その位置に置いてあるキーの出す文字を差し替える。当てはまらなければ、置いてあるキーがそのまま働く）か `key`（`&ctx` の引数と同じ値）のどちらかで書く。`layers`（このレイヤーのどれかが有効なときだけ使う。なければ、いつでも）、`after`（直前に出した文字の並び。古い順、1〜8 個。なければ、いつでも当てはまる）、`bindings`（出すキー 1 つ）または `repeat`（直前の文字をもう一度出す）、`within-ms`（既定 0 = 見ない。直前の文字からこの時間以内だけ当てはまる。0〜60000）、`idle-ms`（既定 0 = 見ない。最後のキー入力からこの時間以上あいたときだけ当てはまる。0〜60000） | 直前の文字で出すものが変わるキーの規則の表。同じキーの規則がいくつも当てはまるときは、`layers` に書いた有効なレイヤーがいちばん上のもの（`layers` のない規則は、いちばん下）、同じなら `after` がいちばん長いもの、それも同じなら先に書いたものを使う。`repeat` の規則は、履歴が空なら当てはまらない。位置の規則は、キーが文字を出すところで差し替える（キーコードを出すキーは、キーコードの出来事を止めて規則のキーを押す。かなのキー `&kana_key` は、かなを送る前に差し替える。その位置の長押し・コンボはそのまま働く）。修飾キーそのもの・ショートカット（Ctrl／Alt／Win といっしょ）・成立したコンボの出すキー・キーコードを出さないキーや後から送るキー（マクロ・`&seq`・`&alt`・レイヤーのキー・クリックなど）・同時押しで漢字になったかな・同じ時刻（ミリ秒）に押した 2 つのキーには、かからない。`layers` は文字を出すところで見る。`after` に書けるもの: ふつうのキー（`A`、`COMMA`、`EXCL` など）、`CX_KANA(KN_…)`、`CX_KANJI(KJ_…)`、`CX_START`。子ノードがなくてもよい |
| `zmk,behavior-tp` | `tp` | 1（モードの番号 `TP_…`） | — | トラックパッドのモードのキー。押している間だけ、トラックパッドの働きを、引数で選んだモード（`zmk,tp-modes` の子ノード）に変える（`&tp TP_SLOW`、`&tp TP_ARROW`）。固定するときは `zmk,latch-targets` の対象 `LT_TP`（`&lock LT_TP TP_DIAL`） |
| `zmk,tp-modes`（behavior ではない） | `tp_modes`（keymap のルート） | — | 子ノード 1 つがモード 1 つ（番号は書いた順に 0 から。keymap の `#define TP_…`）。子ノードのプロパティ（組み合わせて書ける）: `cursor-slow`（カーソルを遅くする）、`scroll-snap`（スクロールを縦か横にそろえる）、`bindings`（どのレイヤーでも使う既定。左右共通）か `left-bindings`・`right-bindings`（左右別）。`strokes` がなければ 8 つ（4 方向: 1 本指を上・下・左・右、2 本指を上・下・左・右へ動かしたとき）か 16（8 方向: 1 本指を上・下・左・右・右上・右下・左上・左下、続けて 2 本指の同じ 8 つ。モードの中の表はどれも同じ数で書く。斜めの向きが `&trans` なら、近いほうの縦・横のキーを送る）。`cursor-step` `scroll-step`（既定 150。トラックパッドの生の値）。`strokes`（一筆書きにする。`TP_STROKE1`〜`4` と `TP_UP`・`TP_DOWN`・`TP_LEFT`・`TP_RIGHT`、斜めの `TP_UP_RIGHT`・`TP_DOWN_RIGHT`・`TP_UP_LEFT`・`TP_DOWN_LEFT`。`dt-bindings/lalapad/tp_keys.h`。斜めは、そのモードの strokes に書いた向きだけ見分け、書いていない斜めは近いほうの縦・横として数える。全レイヤー共通。`bindings` は strokes と同じ数）、`stroke-step`（既定 300）、`tap-ms`（既定 10）。モードの子ノード（レイヤーごとの表）: `layers`（必須。使うレイヤー）と、モードの直下と同じ `bindings`・`left-bindings`・`right-bindings` | `zmk,behavior-tp` で選べるモードの一覧。`bindings` のモードは、押している間だけ、トラックパッドを動かした量ごとに、その向きの binding を送る（全部 `&trans` の側はカーソル・スクロールのまま）。`strokes` のモードは、1 本指で描いた向きの並びを、指（またはキー）を離したときに binding に変える。どちらも、押している間のタップ・ジェスチャーは捨てる。使う表は、キーを押したときに有効なレイヤーを上から見て、表のあるレイヤーの表（表のないレイヤーは素通り。表の `&trans` は下のレイヤーの表、最後に既定）。キーを送るモードは、モードの直下に `bindings`（または左右別の 2 つ）か `strokes` を必ず書く |
| `zmk,tp-zones`（behavior ではない） | `tp_zones`（keymap のルート。1 つだけ） | — | 子ノード 1 つが区画 1 つ: `x`・`y`（範囲。百分率で `<小さいほう 大きいほう>`。既定 `<0 100>`）、`pad`（`"both"`（既定）・`"left"`・`"right"`）、`layers`（このレイヤーのどれかが有効なときだけ使う）、`mode`（`zmk,tp-modes` の番号 `TP_…`）、`bindings`（8 つ: タップ、2 本指タップ、3 本指タップ、3 本指を右へ・左へ・上へ・下へ、ピンチ）。`mode` か `bindings` のどちらかは必ず書く | トラックパッドの区画。指が触れ始めた位置が区画の中なら、指を離すまで、そのトラックパッドだけ `mode` のモードにする（`&tp` を押しているのと同じ。キーで押したモードより優先）。その触れ方のタップ・ジェスチャー（次に触れるまでに届くもの）は、`bindings` のキーを押してすぐ離す（`&trans` はそのまま）。当てはまる区画がいくつもあるときは、先に書いたもの。位置はドライバが触れ始めに 1 回送る（`CONFIG_INPUT_IQS9151_REPORT_TOUCH_POSITION`）。届かなかった触れ方は区画なし。子ノードがなくてもよい |
| `zmk,tp-angles`（behavior ではない） | `tp_angles`（keymap のルート。1 つだけ） | — | 子ノード 1 つが 1 件: `pad`（`"left"`・`"right"`。なければ両方）、`layers`（そのレイヤーのどれかが有効なときだけ。なければいつでも）、`angle`（必須。度。-360〜360。負の数は `<(-15)>`） | トラックパッドの基準の角度の表。指を動かした向きを、時計回りに `angle` だけ回す（カーソル・スクロール・キーに変えるモード・一筆書きの全部）。当てはまるものが複数あれば先に書いたもの。なければ回さない。角度は触れ始めに決め、指を離して次に触れるまで変えない。区画の位置は回さない。実際の処理は、リスナーの入力処理の先頭の `&zip_tp_angle`（`zmk,input-processor-tp-angle`。`behaviors/tp_angle.dtsi`。引数 0） |
| `zmk,triggers`（behavior ではない） | `triggers`（keymap のルート。1 つだけ） | — | 子ノード 1 つが 1 件。`on`（状態 1〜8 個。`dt-bindings/lalapad/trigger.h` の `TG_BOOT`・`TG_LAYER(n)`・`TG_USB_POWER`・`TG_OUT_USB`・`TG_OUT_BLE`・`TG_PROFILE(n)`・`TG_IDLE`・`TG_LED(TG_LED_*)`・`TG_BATTERY_BELOW(p)`・`TG_NOT(状態)`）、`bindings`（成り立ったときのキー、成り立たなくなったときのキー。2 つ目は省ける）、`all`（全部成り立つとき）。ルートに `tap-ms`・`wait-ms`（既定 10） | 状態の表。状態が成り立ったとき・成り立たなくなったときに、キーを 1 回出す（押して `tap-ms` 後に離す）。キーは、キーを押したときと同じ呼び方で直接呼ぶ（件は 1 つずつ、表に書いた順） |
| `zmk,input-processor-tp-keys` の `ignore-after-typing-ms`（behavior ではない） | `&zip_tp_keys`（keymap で上書きする） | — | `ignore-after-typing-ms`（打鍵中の誤タッチを無視する時間。ミリ秒。既定 0＝使わない） | 修飾キーを除くキーボードのキーコードの「押す」から、この時間のうちに始まった触れ方を、次に触れるまで捨てる。トラックパッド由来のキー（位置 52〜67、モード・区画から送るキー）と、Alt コードの送信が自分で送るキーは打鍵に数えない。Alt コードを送っている間に押したキーも、押した時点で数える |
| `zmk,kana-output`（behavior ではない） | `kana_output`（keymap のルート。1 つだけ） | — | `tap-ms` `wait-ms`（既定 5）、`ime-resync-ms`（既定 1000。0 で送り直さない）、`chord-ms`（既定 40。かなキーの同時押しとみなす時間。0 で同時押しを使わない） | かな入力の時間の設定。`kana_key`・`kanji_key`・`seq`・`kana_sw` で共通（キーの定義ごとには持たない） |
| `zmk,input-processor-auto-mouse-layer` | `zip_auto_mouse_layer`（dtsi） | 0 | `layer`（必須。有効にするレイヤー）・`timeout-ms`（解除までの ms。0 なら時間では解除しない）・`excluded-layers`・`excluded-positions`・`passive-positions`（keymap で指定）、`require-prior-idle-ms`、`touch-devices`（親機の overlay で指定）、`touch-stale-ms` | カーソル移動・スクロールでマウスレイヤーを一時的に有効にする（タップ・ジェスチャーや触れただけでは有効にしない）。マウスレイヤーで `&trans` の位置、またはマウスレイヤーより上の有効なレイヤー（かな・左手用など）に割り当てのある位置を押すと解除。`excluded-positions` の位置は解除せず、押している間は時間切れにしない（離してから数え直す）。`passive-positions` の位置は、割り当てが働いても解除も延長もしない。`&none` の位置は、押しても何も入力せず、解除もしない（押している間は時間切れにしない。`passive-positions` の位置は除く）。`excluded-layers` が有効な間は有効にしない。`require-prior-idle-ms` の「直前のキー入力」は、キーコードの押下と、トラックパッド由来でない位置の押下。Alt コードを送っている間も有効にしない |
| `zmk,input-processor-cursor-slow` | `zip_cursor_slow`（`behaviors/cursor_slow.dtsi`） | 2（倍率の分子、分母） | — | `cursor-slow` を書いたモード（`&tp TP_SLOW`）を押している間、カーソル移動を遅くする |
| `zmk,input-processor-scroll-snap-gate` | `zip_scroll_snap_gate_R` `_L`（dtsi） | 0 | `processor`（必須） | `scroll-snap` を書いたモード（`&tp TP_SNAP`）を押している間だけ、スクロールスナップにイベントを渡す |
| `zmk,input-processor-tp-keys` | `zip_tp_keys`（`behaviors/tp_keys.dtsi`） | 0 | — | キーを送るモード（`&tp TP_ARROW` など）を押している間、トラックパッドの動きをキーに変える。リスナーの入力処理の並びの先頭に入れる |

- `kana_sync`（`behaviors/kana.dtsi`）は送信キューの処理完了の合図に使う内部用で、keymap には書かない。
