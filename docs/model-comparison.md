# 状態遷移：Simulink のモデルと C の比較

スマートアンロックの状態遷移（施錠・待ち・解錠のまま）を、Simulink と Stateflow（状態遷移の図を描いて動かす道具）でも作り、手書きの C と比べた記録（2026-12-24、自動生成した C は 2026-12-26）。後半は、SWC を手書きで作るか、モデルから作るかを選ぶための表。

## 結論

- **このプロジェクトでは、ECU に載せるのは、今は手書きの C**。理由は、有料の道具を使わない決まり、量産向けの自動生成の道具（Embedded Coder）を使う権利がないこと、C とテストが先にできていたこと
- **「SWC は手書きのほうがよい」という意味ではない。** 手書きのほうが効率がよいとは確かめていない。SWC ごとの選び方は[下の表](#手書きかモデルかの選び方)で決める

**確かめたこと**

1. 同じ入力なら、モデルと C の動きは同じ。41個の入力、のべ133,585周期（約22分ぶん）で、違いは0件。入力ごとの結果は[比較結果](#比較結果)
2. C をわざと17通りに壊すと、16通りで違いが出た。残り1通りは、いまの周期の設定では動きが変わらない壊し方。すべての誤りを見つける保証ではない

3. モデルから自動生成した C も、同じ41個の入力で違いは0件。結果は[自動生成した C との比較](#モデルから自動生成した-c-との比較)

**確かめていないこと：モデルを使う開発の効率**。要求から結合までの手間と、人が直すのにかかる時間は、比べていない。今回は C が先にあり、モデルをあとから足したので、手間は減らずに増えている。

## モデルを使う開発の目的

モデルを使う開発（MBD）は、図を描くことが目的ではない。**1つのモデルを、要件定義からテストまで使い回し、誤りを早く見つけ、手作業を減らす**ためのもの。

| 工程 | モデルで変わること | 増える手間 | 今回 |
| --- | --- | --- | --- |
| 要件定義 | 文章の要求を動く形にして、抜けと矛盾を早く見つける | 要求とモデルの対応を付ける | していない（要求の表が先にあった） |
| 設計 | 制御する相手も含めて、パソコンで動かす（MIL：モデルのままの試験） | モデルの書き方の決まり、相手のモデル作り | **した**。相手のモデルはない |
| 実装 | C を自動で生成し、手で書かない | 生成の設定、RTE とのつなぎ、道具の版の固定、道具を信頼してよいかの確かめ | 生成して比べた。ECU には載せていない |
| 単体テスト | モデルの試験を、生成した C（SIL：パソコン、PIL：マイコン）に使い回す | 比べる環境、許す誤差の決定 | 手書きの C に使い回した |
| 結合 | 相手のモデルを、実物の ECU をつなぐ試験（HIL）に使い回す | 試験の設備、実時間で動くモデル | していない |
| 変更 | モデルを直して生成し直し、同じ試験を流す | 図の差分の管理、道具の版上げ | 要求1つで試した |

この表は一般的な知識による整理で、今回測ったものではない。

### 効率の数字

モデルを使わない開発と、モデルを使う開発を、同じ製品で比べた公開の報告が1つある（[IPA の報告書](https://www.ipa.go.jp/files/000026867.pdf)、2013年2月）。

| 使い方 | 工数 | 種類 |
| --- | --- | --- |
| C の自動生成まで行う | **約32%減**（6.41人月 → 4.39人月） | 実測 |
| 自動生成はせず、設計と検証にだけ使う | 4%減 | 上の結果からの推定 |

- **減る分の多くは、自動生成から来る。** 図が動くだけでは、効果の多くは出ない
- 道具の導入の0.63人月は、4.39人月に入っていない。入れると約22%減（この資料の計算）
- 車載ではなく、半導体を作る装置の制御。1つの製品で1回だけの比較なので、自社の値の代わりにはならない

## 手書きかモデルかの選び方

先に、モデルをどこまで使うかを3つに分ける。

- **A：使わない**。C を手で書く
- **B：仕様の確かめにだけ使う**。C は手で書く。モデルと C の両方を保つので、比べる試験を自動にするか、使う期間を決める
- **C：モデルを正本にする**。C は自動で生成し、手で直さない

**表1：SWC の種類で、出発点を決める**

| 種類 | 出発点 | 逆になる条件 |
| --- | --- | --- |
| 連続した量の制御（モーター・温度など） | C | 式が数行で、変わらない → A |
| 状態遷移 | 状態と条件が多い、要求がよく変わる → C。小さい → A | 小さくても、会社にモデルの環境がすでにある → C |
| 信号の変換・故障の判定 | 周りの SWC に合わせる | 表や補間が多い → C。ビットの操作が中心 → A |
| 通信 | 既製の BSW と、設定からの生成。足りない所は A | 通信の手順の確かめだけ → B |
| 暗号・鍵 | 検証ずみのライブラリ・HSM。自作しない | 呼び出しの順番の確かめだけ → B |

**表2：開発の条件で、見直す**

| 条件 | C（モデルから生成）に寄る | A（手書き）に寄る |
| --- | --- | --- |
| 規模 | SWC がいくつもあり、道具と教育の費用を分け合える | 小さな SWC が1つだけ |
| 変更 | 要求が何度も変わり、毎回テストし直す | ほとんど変わらない |
| 派生 | 車種・仕向けごとに、設定値や構成が変わる | 1種類だけ |
| 経験 | 経験者がいて、書き方の決まりがある | 初めてで、期限が近い |
| 道具 | 使う権利があり、製品の期間中、版を保てる | ない、または途中で切れる |
| 今ある資産 | モデルとテストがある | 動いている C とテストがある |

安全の要求（ASIL）だけでは、どちらにも決まらない。どちらで作っても、証拠を作る手順が要る。

**決め方**

1. 取引先・会社の指定があれば従う
2. 道具と経験者がなければ、今は A か B。導入の費用は、1つの SWC でなく製品群の全体で判断する
3. 表1で出発点を決め、表2で逆に寄る条件が多ければ見直す
4. 迷ったら、代表の SWC を1つ選んで生成まで行い、変更1件にかかる時間を両方で測る

**当てはめた例**：`SmartUnlock` は、小さく、派生がなく、量産向けの生成の道具もなく、C が先にできていた。そのため、今は A（B は比べるために行った）。同じ機能でも、モデルの環境がある会社で車種の派生が多ければ、C になる。

表1・表2は設計の考え方による整理で、数字で確かめたものではない。

## 今回のモデル

![状態遷移の図。四角が状態、矢印が移る条件](images/smart-unlock-model.png)

- 四角が状態、矢印の `[ ]` が移る条件、`{ }` が移るときの処理。矢印の根元の番号は、調べる順番
- `after(timeout, tick)` は「この状態に入ってから、決めた周期の数がたった」。10秒を周期の数（1000）に直して、整数で数える
- 車速の判定、断った理由、ドアの故障は、図の外の Simulink のブロックで作った
- 範囲は、SWC の `SmartUnlock` だけ。暗号・CAN・車速の期限切れ（SWR-042）・車速が届かない故障の知らせ（SWR-051）・錠が動いたかの確かめ（SWR-052〜054）は入っていない。C の側には、指示のとおりにすぐ動く錠をつないで比べる。錠が動かないときの動きは、モデルにないので比べていない

## 比べ方

同じ考え違いが両方に入ると、比べても見つからない。そのため、モデルは **C を見ずに、要求の表（[02-requirements.md](standard/02-requirements.md)）だけから**作り、次の順番で確かめた。

| 順 | したこと | 結果 |
| --- | --- | --- |
| 1 | モデルだけを動かし、要求から手で書いた期待と比べる | 21個の入力が、すべて一致 |
| 2 | 通った状態と矢印を測る（Simulink Coverage） | 状態と矢印の分岐は38個中38個。条件は46個中42個 |
| 3 | 同じ入力を C にも入れ、周期ごとに、錠・故障・断った理由・車の状態・中の状態を比べる | 手で書いた21個と、でたらめな20個（各6,000周期）で、違いは0件 |

条件の残り4個は、入力の不足ではなく、**起こりえない組み合わせ**。「要求があり、ドアが開でない」を先に調べるので、次の「要求があり、ドアが開」まで来たときに要求があれば、ドアは必ず開いている。

C を壊した17通りは、測った日（2026-12-24）の[守りを外す確かめの一覧](../tests/mutation/mutants.py)のうち、`SmartUnlock.c` を変えるもの。一覧はそのあとも変わるので、今の数とは合わない。落ちなかった1通りは「周期でなく、OS の刻みで割る」。いまは周期も刻みも 10 ms で、同じ値になる。この誤りは、周期を 20 ms にした単体テストが見つける。

## 比較結果

**41個の入力、のべ133,585周期で、モデルと C の違いは0件**（2026-12-24 に、C を動かして数え直した）。

### どこを見ればよいか

| 見たいもの | 場所 |
| --- | --- |
| モデル（Simulink）の出力 | [tests/model/recorded/](../tests/model/recorded/) の CSV。入力1つに1ファイル |
| C の出力 | ファイルには残していない。検査のたびに、同じ入力で C を動かして作る（[smart_unlock_csv.c](../tests/model/smart_unlock_csv.c)） |
| 2つを比べる所 | [test_model.py](../tests/model/test_model.py) の `test_c_matches_model`。1周期でも違えば、検査が落ち、最初に違った周期と入力が出る |
| 自動の検査の結果 | [CI の実行の一覧](https://github.com/Hayato-F110/vecu-lab/actions/workflows/ci.yml) で実行を選び、`check` のログの `OK model` の行。合格なら、違いは0件 |

### 並べて見る例：10秒の再ロック

[SWR003_relocks_at_10s.csv](../tests/model/recorded/SWR003_relocks_at_10s.csv) の入力。ドアは閉、車速は 0 km/h のまま。

| 周期 | 解錠の要求 | モデルの出力 | C の出力 |
| --- | --- | --- | --- |
| 1 | なし | 施錠 | 施錠 |
| 2 | あり | 解錠 | 解錠 |
| 3〜1001 | なし | 解錠のまま | 解錠のまま |
| 1002〜1003 | なし | 施錠（2周期目から1000周期＝10.00秒） | 施錠（同じ） |

故障・断った理由・車の状態・中の状態も、全部の周期で同じ。

### 要求から手で書いた入力（21個）

名前の始めの番号は、[要求の表](standard/02-requirements.md)の番号。

| 入力（モデルの出力の記録） | 周期の数 | モデルと C で違った周期 |
| --- | --- | --- |
| [SWR002_start_closed_never_locks](../tests/model/recorded/SWR002_start_closed_never_locks.csv) | @@ | 0 |
| [SWR002_start_never_locks_after_closing](../tests/model/recorded/SWR002_start_never_locks_after_closing.csv) | @@ | 0 |
| [SWR002_locked_stays_when_door_changes](../tests/model/recorded/SWR002_locked_stays_when_door_changes.csv) | 7 | 0 |
| [SWR002_request_at_start_closed](../tests/model/recorded/SWR002_request_at_start_closed.csv) | 2 | 0 |
| [SWR002_request_at_start_unknown](../tests/model/recorded/SWR002_request_at_start_unknown.csv) | 1 | 0 |
| [SWR002_request_at_start_open](../tests/model/recorded/SWR002_request_at_start_open.csv) | 1,002 | 0 |
| [SWR002_request_when_locked_open](../tests/model/recorded/SWR002_request_when_locked_open.csv) | 4 | 0 |
| [SWR003_relocks_at_10s](../tests/model/recorded/SWR003_relocks_at_10s.csv) | 1,003 | 0 |
| [SWR003_unknown_in_between_does_not_stop_timer](../tests/model/recorded/SWR003_unknown_in_between_does_not_stop_timer.csv) | 1,002 | 0 |
| [SWR004_open_cancels](../tests/model/recorded/SWR004_open_cancels.csv) | 1,014 | 0 |
| [SWR004_open_at_exactly_10s](../tests/model/recorded/SWR004_open_at_exactly_10s.csv) | 1,004 | 0 |
| [SWR005_request_restarts_10s](../tests/model/recorded/SWR005_request_restarts_10s.csv) | 1,503 | 0 |
| [SWR005_request_at_exactly_10s](../tests/model/recorded/SWR005_request_at_exactly_10s.csv) | 2,002 | 0 |
| [SWR005_request_while_waiting_open](../tests/model/recorded/SWR005_request_while_waiting_open.csv) | 1,004 | 0 |
| [SWR005_request_from_hold](../tests/model/recorded/SWR005_request_from_hold.csv) | 1,005 | 0 |
| [SWR006_unknown_at_10s](../tests/model/recorded/SWR006_unknown_at_10s.csv) | 1,004 | 0 |
| [SWR043_speed_boundary](../tests/model/recorded/SWR043_speed_boundary.csv) | 8 | 0 |
| [SWR043_denied_at_start_moves_nothing](../tests/model/recorded/SWR043_denied_at_start_moves_nothing.csv) | @@ | 0 |
| [SWR043_denied_does_not_restart_10s](../tests/model/recorded/SWR043_denied_does_not_restart_10s.csv) | 1,002 | 0 |
| [SWR043_denied_and_open](../tests/model/recorded/SWR043_denied_and_open.csv) | 4 | 0 |
| [SWR043_moving_does_not_stop_relock](../tests/model/recorded/SWR043_moving_does_not_stop_relock.csv) | 1,002 | 0 |

### でたらめな入力（20個）

| 入力（モデルの出力の記録） | 周期の数 | モデルと C で違った周期 |
| --- | --- | --- |
| [random_00](../tests/model/recorded/random_00.csv) | 6,000 | 0 |
| [random_01](../tests/model/recorded/random_01.csv) | 6,000 | 0 |
| [random_02](../tests/model/recorded/random_02.csv) | 6,000 | 0 |
| [random_03](../tests/model/recorded/random_03.csv) | 6,000 | 0 |
| [random_04](../tests/model/recorded/random_04.csv) | 6,000 | 0 |
| [random_05](../tests/model/recorded/random_05.csv) | 6,000 | 0 |
| [random_06](../tests/model/recorded/random_06.csv) | 6,000 | 0 |
| [random_07](../tests/model/recorded/random_07.csv) | 6,000 | 0 |
| [random_08](../tests/model/recorded/random_08.csv) | 6,000 | 0 |
| [random_09](../tests/model/recorded/random_09.csv) | 6,000 | 0 |
| [random_10](../tests/model/recorded/random_10.csv) | 6,000 | 0 |
| [random_11](../tests/model/recorded/random_11.csv) | 6,000 | 0 |
| [random_12](../tests/model/recorded/random_12.csv) | 6,000 | 0 |
| [random_13](../tests/model/recorded/random_13.csv) | 6,000 | 0 |
| [random_14](../tests/model/recorded/random_14.csv) | 6,000 | 0 |
| [random_15](../tests/model/recorded/random_15.csv) | 6,000 | 0 |
| [random_16](../tests/model/recorded/random_16.csv) | 6,000 | 0 |
| [random_17](../tests/model/recorded/random_17.csv) | 6,000 | 0 |
| [random_18](../tests/model/recorded/random_18.csv) | 6,000 | 0 |
| [random_19](../tests/model/recorded/random_19.csv) | 6,000 | 0 |

### CSV の読み方

1行が「同じ入力と出力が続いた周期の数」のまとまり。1周期は 10 ms。

| 列 | 意味 | 値 |
| --- | --- | --- |
| `cycles` | 続いた周期の数 | |
| `request` | 入力：解錠の要求 | 0 = なし、1 = あり |
| `door` | 入力：ドア | 0 = 分からない、1 = 閉、2 = 開 |
| `speed` | 入力：車速（km/h） | 254 = 分からない |
| `lock` | 出力：錠 | 0 = 動かさない、1 = 施錠、2 = 解錠 |
| `fault` | 出力：ドアの故障 | 0 = なし、1 = あり |
| `deny` | 出力：断った理由 | 0 = 断っていない、1 = 走行中、2 = 車速が分からない |
| `motion` | 出力：車の状態 | 0 = 分からない、1 = 停車中、2 = 走行中 |
| `state` | 中の状態 | 1 = 施錠、2 = 待ち、3 = 解錠のまま（起動の直後も） |

## モデルから自動生成した C との比較

同じモデルから C を自動で生成し、モデル・手書きの C と比べた記録（2026-12-26）。生成した C は [tests/model/generated/](../tests/model/generated/) にある。比べるためだけに使い、**ECU には載せない**。

**使った道具：MATLAB・Simulink・Stateflow・Simulink Coder の R2026b（26.2）。** Simulink Coder は、試作向けの C を作る道具（対象は `grt.tlc`）。量産向けの Embedded Coder は使う権利がないので、**下の数字を「量産向けの自動生成の実力」とは読まない**。

生成には30日の体験版を使った。体験版の使用条件は、買うかを決めるための評価に用途を限っている（生成した C の冒頭にも書かれている）。**生成した C を、ほかの製品や業務に流用しない**。

### 分かったこと

1. **動きは3つとも同じ。** 41個の入力（のべ133,585周期）で、モデルのシミュレーション・生成した C・手書きの C の違いは0件
2. **要求を1つ変えたときも、直した2つの C は同じ動きをした。** 直した所の数は、どちらも3か所
3. **生成した C は、人が読んで直すものではない。** 正本はモデルで、直したら作り直す
4. **同じモデルから2回生成したら、同じ C になった。** 違いは、冒頭の生成日時の1行だけ（[下の記録](#同じモデルなら毎回同じ-c-になるか)）

### 大きさと、静的解析の指摘

| 見る点 | 手書きの C（`SmartUnlock.c`） | 生成した C |
| --- | --- | --- |
| 本体の行数（コメントと空行を除く目安。手書きの C は、比べた日の版 889a5d4） | 187行（144行） | 343行（154行） |
| ほかに要るファイル | `Rte.h` | 設定値の表（103行）、ヘッダー3つ（273行）、MATLAB に付くヘッダー3つ |
| コンパイラーの警告 | 0 | 0 |
| cppcheck（MISRA C の一部を含む）の指摘 | 2 | 18 |

- 警告は、ECU のビルドと同じ指定（`CMakeLists.txt` の `-Wconversion` など）を付けて数えた
- 指摘の数は、**逸脱を認める設定を外して**、同じコマンドで数えた。手書きの2つ（8.7・8.9）は、理由を書いて認めている逸脱
- 生成した C の18件の内訳：15.7（`else` のない `else if`）4、2.3・2.5（使わない型とマクロ）6、8.7（1つのファイルでしか使わないものを外に見せる）3、21.1（決まった名前の定義）2、10.3・10.5・14.4（真偽と数の型の混ざり）3。動きの誤りは見つかっていない
- `SmartUnlock.c` は RTE を通して値を受け渡す。生成した C は、外から見える変数で受け渡す。ECU に載せるには、RTE とつなぐ層が別に要る

### C の書き方の決まりを、生成の設定でどこまで合わせられるか

**決まりの一覧を道具に渡して、そのとおりの C を作らせることはできない。** 用意された設定の中から選ぶ。Simulink Coder だけで変えられる設定は、少ない。下は、[公式の説明](https://www.mathworks.com/help/rtw/ref/code-generation-pane-comments.html)を読み、道具にも変えられるかを聞いて確かめたもの（2026-12-26）。

| 設定 | 値 | 効き目 |
| --- | --- | --- |
| `CommentStyle` | `Multi-line` | コメントは `/* */` だけ |
| `SimulinkBlockComments`・`StateflowObjectComments` | `on` | どのブロック・状態・矢印から作られたかを書く。コメントなしで続くのは、最長16行 |
| `ForceParamTrailComments` | `on` | 設定値の表に、使うブロックを書く |
| `MaxIdLength` | 31 | 名前は31文字まで（C11 が、外から見える名前の区別を保証する長さ）。2重の取り込みを防ぐ名前の1つだけは、効かない |

- この設定で増えたのはコメントだけで、動く部分の C は変わらなかった
- かっこの付け方（`ParenthesesLevel`）と、名前の形（`CustomSymbolStr…`）は、量産向けの Embedded Coder を選ばないと変えられない
- 1関数の行数、`return` の数、引数のヌルの確かめなどを決める設定は、見つけていない

### 同じモデルなら、毎回同じ C になるか

**同じになった。違いは、各ファイルの冒頭にある生成日時の1行だけ。** モデルを変えずに2回生成して比べた（2026-12-26）。

| 見る点 | 1回目 | 2回目 |
| --- | --- | --- |
| 生成した時刻（C の冒頭の表示） | 15:35:19 | 15:36:53 |
| モデルと生成のスクリプト | 同じ（1バイトも違わない） | 同じ |
| 生成されたファイル | 8個 | 8個 |
| 違った行 | — | どのファイルも11行目の `C source code generated on` だけ |

- 比べ方：`generate_smart_unlock_c` を、別々の新しいフォルダに2回流し、出力のフォルダどうしを `diff -r` で比べた。モデルは、毎回スクリプトから作り直される
- **役に立つ所**：生成し直して日時以外の行が変わったら、モデル・生成の設定・道具の版のどれかが変わったと考えられる。差分を見るときは、日時の行を除く
- **言えないこと**：同じ PC・同じ版（R2026b）で、2回比べただけ。別の PC や別の版でも同じになるかは、確かめていない

### 要求を1つ変えたときの手間

変えた要求：「待ちの間の10秒の数え直しは、1回まで」（試すためだけのもので、main には入れていない）。期待する動き4つを先に書き、変える前の2つの C が、4つのうち2つで落ちることを確かめてから直した。

| 見る点 | モデルを直して生成し直す | C を手で直す |
| --- | --- | --- |
| 直した所 | 3か所（データを1つ足す、矢印の条件と処理を2つ直す） | 3か所（変数を1つ足す、処理を1つ足す、条件を1つ直す） |
| 直したあとの機械の作業 | モデルの作り直しと生成に45秒（MATLAB の起動を含む） | なし（どちらも、このあとコンパイルとテスト） |
| 新しい期待4つ | すべて合格 | すべて合格 |
| 前からの期待21個 | すべて合格 | すべて合格 |
| 前の記録41個のうち、動きが変わったもの | 1個（`random_14`） | 同じ1個 |

- 41個の入力で、直したあとの2つの C の違いは0件
- **直すのにかかった時間は、測れなかった。** Claude が2つの直し方をまとめて考えてから書き込んだため。人の手間を示す数字は、ここにはない
- 手で書いた期待21個は、変える前も後も合格した。**期待を足さなければ、要求の変更をテストは見ていない**

<details>
<summary>直した差分</summary>

モデルを作るスクリプト（`build_smart_unlock_model.m`）：

```diff
+data(ch,'extended','Local','boolean','false');
-toWait = sprintf('[unlock && door ~= OPEN]\n{lock = UNLOCK;}');
+toWait = sprintf('[unlock && door ~= OPEN]\n{lock = UNLOCK; extended = false;}');
-tr(ch, sWait, sWait, 1, toWait, …);
+tr(ch, sWait, sWait, 1, sprintf('[unlock && door ~= OPEN && ~extended]\n{lock = UNLOCK; extended = true;}'), …);
```

手書きの C（`SmartUnlock.c`）：

```diff
+static bool Extended = false; /* この待ちで、10秒をすでに1回数え直した */
     ElapsedTicks = 0U;
+    /* 待ちの間の要求は延長。ほかの状態からの解錠は、新しい待ち */
+    Extended = (Current == STATE_WAITING);
-    if (requested)
+    if (requested && ((Current != STATE_WAITING) || (!Extended)))
```

</details>

### 人の手が要る作業

| 作業 | モデルから生成 | 手書き |
| --- | --- | --- |
| 正本を書く | モデル（今回は、モデルを作るスクリプト） | C |
| 生成の設定を決め、版を固定する | 要る。設定は [generate_smart_unlock_c.m](../tests/model/generate_smart_unlock_c.m) | 要らない |
| 生成した C とモデルを比べる | 要る（[test_codegen.py](../tests/model/test_codegen.py) で自動にした） | 要らない |
| RTE・ほかの SWC とつなぐ | 要る（今回はしていない） | RTE の関数を呼ぶだけ |
| 差分を読む | モデルのスクリプトの差分。生成した C の差分は、確かめに使うだけ | C の差分 |

### 確かめ方

- CI でも、生成した C を毎回コンパイルして動かし、モデルの記録と要求の期待に比べる（`tools/check.sh` の `model` の行）
- 生成した C を2通りに壊すと（10秒より1周期早い、開閉が分からないドアで施錠する）、どちらもテストが落ちる
- 生成した C は、MATLAB に付くヘッダー3つを取り込む。MathWorks のファイルなのでリポジトリに入れず、使う型だけを [tests/model/matlab_types/](../tests/model/matlab_types/) に自分で書いた。本物のヘッダーに替えても、133,585周期の結果は同じだった（手元で確かめた）
- モデルか生成のスクリプトを変えたのに、生成し直していなければ、テストが落ちる

## 使ってみて分かった利点と欠点

時間や費用を測ったものではない。

| 見る点 | Simulink・Stateflow | 手書きの C |
| --- | --- | --- |
| 状態遷移の読みやすさ | 図がそのまま動く。大きな図は、分け方の決まりがないと読みにくくなる | 関数と `if` を追う。図は別に描き、ずれないように保つ |
| 時間の数え方 | `after` で書ける。数え直しは、状態に入り直すと自動で行われる。周期を変えたら、数も変える | 変数で数える。数え直しを忘れると誤りになる |
| 通った所の確かめ | 状態と矢印ごとに、図の上で分かる | 行と分岐ごとに分かる |
| 条件の重なり | 矢印の番号で決まる。番号の付き方を間違えやすい（下の「作るときに分かったこと」） | `if` の順番で決まる。上から読めば分かる |
| 変更の差分 | モデルのファイル（`.slx`）は、文字の差分で読めない。Simulink の比較の道具が要る | 1行ずつ読める |
| CI | 今回は動かしていない。公開のリポジトリなら、公式の Actions で自動生成以外を動かせると[説明されている](https://github.com/matlab-actions/setup-matlab#licensing)が、試していない | 毎回動かしている |
| 道具の費用 | 有料。体験版は30日 | コンパイラは0円（gcc）。量産では、静的解析の道具などの費用がかかる |
| ECU に載せるまで | 生成の設定、RTE とのつなぎ、モデルと生成した C の比較が要る。C を手で書く作業と、そこで入る誤りは減る | C を書き、レビュー・静的解析・単体テストをする |

モデルの出力の記録は、C の動きが変わったことを見つける試験に使う。使えるのは、今の要求が続く間だけ。要求を変えたら、記録を作り直すか、その記録を外して、手で書いた期待で確かめる。

## 作るときに分かったこと

- 矢印を調べる順番は、図の描き方で変わる。自分に戻る矢印を、状態の内側を通るように描くと、別の種類の矢印とみなされ、番号の組が分かれた。線を外側に出し、描き終えてから番号を付け、最後に番号を確かめる処理を入れた
- モデルのファイルには、作った人の名前が入る。そのため `.slx` はリポジトリに入れず、**モデルを作るスクリプト**を入れた。文字なので、差分も読める

## 使い方

| したいこと | コマンド | 要るもの |
| --- | --- | --- |
| モデルの記録と C を比べる | `docker compose run --rm dev sh tools/check.sh`（結果の `model` の行） | なし（CI でも流れる） |
| モデルを作り、図を書き出す | MATLAB で `tests/model/` を開き、`build_smart_unlock_model`、`export_smart_unlock_image` | MATLAB・Simulink・Stateflow |
| 要求が変わり、記録を作り直す | 下の3つ | 上に加えて Simulink Coverage |

記録の作り直し。フォルダは毎回新しい名前にする（例は `tmp/model-20270110`。あるフォルダには書かずに止まる）：

1. `uv run python tests/model/records.py inputs tmp/model-20270110`
2. MATLAB で `tests/model/` を開き、`run_all_records('../../tmp/model-20270110')`（モデルも作り直す）
3. `uv run python tests/model/records.py collect tmp/model-20270110`

入力か、モデルを作るスクリプトを変えたのに、記録を作り直していなければ、テストが落ちる。

C の生成のし直し（Simulink Coder が要る）。フォルダは、まだない名前にする：

1. MATLAB で `tests/model/` を開き、`generate_smart_unlock_c('../../tmp/codegen-20270110')`
2. `uv run python tests/model/codegen.py tmp/codegen-20270110`

## この比較で言えないこと

- 要求そのものの誤り。モデルも C も、同じ要求の表から作った
- 量産向けの道具（Embedded Coder）が作る C の品質と、モデルを使う開発の効率。要求1つの変更だけでは、効率の結論は出せない
- 体験版が終わったあとに、手元で記録を作り直せるか。CI で作り直せるかも、試していない
