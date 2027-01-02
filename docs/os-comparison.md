# 自作の OS の層と FreeRTOS の違い

ECU の処理を動かす部分（OS の層）を、自作の版と FreeRTOS の Linux 版（V11.3.3）で差し替えて比べた記録（2026-12-23）。今のイメージの版は V11.3.4。使う部分の V11.3.3 との違いは、版の番号・説明の文・空行だけなので、測り直していない。

**分かったこと**

1. SWC・暗号・CAN のコードを1行も変えずに、OS だけを差し替えられた。同じ結合・攻撃のテストが、両方の版で合格する
2. 自作の版では、1つの処理が長引くと、ほかの処理が待たされる。FreeRTOS は、動いている処理を途中で止めて、急ぐ処理に切り替えられる
3. 途中で切り替わるようになると、同じ値を2つの処理が触る所に、排他（同時に触らせない仕組み）が要る。なければ、更新が消える
4. FreeRTOS の **Linux 版**の時計は、遅れがたまる。時間を守る仕組みを、これに任せてはいけない

## 使い方

| したいこと | コマンド |
| --- | --- |
| FreeRTOS の版をビルドする（開発用のコンテナの中で） | `cmake -S . -B build/cmake-freertos -G Ninja -DVECU_OS=freertos` のあと `cmake --build build/cmake-freertos` |
| 両方の版の検査をする | `docker compose run --rm dev sh tools/check.sh` |
| 違いを測る | `docker compose run --rm dev sh tools/os_compare.sh 10000` |

`VECU_OS` を書かなければ、自作の版（`own`）になる。知らない値なら、ビルドの準備で止まる。

## 作りの違い

| 見る点 | 自作の版（`bsw/os/OsOwn.c`） | FreeRTOS の版（`bsw/os_freertos/OsFreeRtos.c`） |
| --- | --- | --- |
| 処理の動かし方 | ふつうの関数として、順に呼ぶ | 処理ごとにタスク（OS が切り替える単位）を1つ作り、合図で起こす |
| 動く順番 | 設定の表の順 | 同じ。1つずつ、終わるまで待つ |
| 時計 | `EcuM` が進める | 同じ。FreeRTOS の時計は使わない |
| メモリー | 追加なし | タスクごとのスタックを、始めから取っておく（動かしている間に確保しない） |

ECU の中では1つずつ待つので、下の優先度と排他の違いは出ない。違いは、測るためのプログラム（共通の [compare.c](../tests/os_compare/compare.c) と、版ごとの [compare_own.c](../tests/os_compare/compare_own.c)・[compare_freertos.c](../tests/os_compare/compare_freertos.c)）で見る。

## 測った結果

条件：開発用の PC の Docker（Linux）、CPU 6個、メモリーの検査（ASan）なし、10 ms の処理を1万回。「負荷あり」は、CPU の数だけ、計算を続けるものを同時に動かした。

**周期**：10 ms ごとの処理だけを動かしたとき（単位は ms）

| 版 | 負荷 | 間隔の中央の値 | 間隔の99%がこれ以下 | 間隔の最大 | 最後の回の、予定からの遅れ |
| --- | --- | --- | --- | --- | --- |
| 自作 | なし | 10.0 | 10.4 | 11.4 | 0.2 |
| FreeRTOS | なし | 10.9 | 17.6 | 36.0 | **11,551**（約12秒） |
| 自作 | あり | 10.0 | 12.3 | 22.7 | 0.1 |
| FreeRTOS | あり | 10.7 | 23.2 | 59.9 | **26,246**（約26秒） |

**優先度**：長い処理も一緒に動かしたときの、10 ms の処理の間隔（単位は ms）

| 版 | 負荷 | 間隔の中央の値 | 間隔の99%がこれ以下 | 間隔の最大 |
| --- | --- | --- | --- | --- |
| 自作 | なし | 10.0 | **50.0** | 53.4 |
| FreeRTOS | なし | 10.9 | **11.2** | 21.0 |
| 自作 | あり | 10.0 | 50.0 | 58.7 |
| FreeRTOS | あり | 10.7 | 24.7 | 59.5 |

自作の版は、長い処理が終わるまで待つので、間隔が 50 ms まで延びる。FreeRTOS は途中で切り替えられるので、負荷がなければほぼ延びない。負荷があると、Linux 自身がプログラムを待たせるので、どちらも延びる。

**排他**：2つの処理が、同じ値を合わせて200回増やしたときの結果

| 版 | 排他 | 負荷なし | 負荷あり |
| --- | --- | --- | --- |
| 自作 | なし | 200 | 200 |
| FreeRTOS | なし | **134** | **140** |
| FreeRTOS | あり | 200 | 200 |

それぞれ1回だけ測った。負荷なしの測定の間に、同じ PC で軽い作業（文書の編集など）が少し重なったので、最大の値は目安とする。

### 予想と違ったこと

| 予想 | 結果 | 理由 |
| --- | --- | --- |
| 周期の遅れは、どちらの版でもたまらない | FreeRTOS の Linux 版では、たまった | この版の時計は「合図を出す → 1 ms 眠る」のくり返し（`port.c` の `prvTimerTickHandler`）。合図を出す時間と、眠りが長引いた分を、あとで取り戻さない。自作の版は「前の締め切り＋周期」で起きる時刻を決めるので、取り戻す |

実物のマイコンでは、FreeRTOS の時計は CPU のタイマーの割り込みで進むので、この遅れ方はしない。**Linux 版だけの性質**で、FreeRTOS 全体の弱点ではない。

自作の版で間隔の最小が 0 に近いのは、遅れたあとに続けて動いて追いつくため。

## 差し替えて見つかった問題

FreeRTOS の Linux 版は、1 ms ごとの合図（シグナル）で時計を進める。この合図は、待たされている書き出しも中断する。

- **起きたこと**：読み手が遅く、書き出しが待たされる場面で、6000件の出来事のうち約3370件しか残らなかった
- **対策**：合図の設定に「中断した読み書きを続ける」（`SA_RESTART`）を足した。6000件がそろう
- **見落としかけたこと**：はじめの試験（30秒で3000件）は、対策を外しても合格した。読み手が速く、書き出しが待たされなかったため。読み手を3秒止める試験（`test_tick_signal_does_not_lose_output`）に直して、対策を外すと落ちることを確かめた
- **今の動き**：パイプへの出力は、読まれなくても待たない。書けない記録の行は捨て、出力の値は、最後の値を覚えて出し直す。錠への指示は捨てて、SWC が決め直す（SWR-044・SWR-053。待つと施錠が止まるため）。この対策が効くのは、端末など、パイプのほかに書くとき。上の試験は、出力をソケットに替えて残した

## RTOS の選定理由

どんな状況でどれを選ぶかは [os-selection.md](os-selection.md)。

**FreeRTOS の版を作ったあとに整理した理由**で、作る前に比べた記録ではない。公式の資料は 2026-12-24 に読んだ。「不明」は、読んだ資料に書かれていなかった所（できない、という意味ではない）。

| 候補 | Linux の上で動くか | ライセンス | OS の層だけの差し替え | 優先度・排他 | AUTOSAR OS との近さ |
| --- | --- | --- | --- | --- | --- |
| [FreeRTOS](https://github.com/FreeRTOS/FreeRTOS-Kernel) | 動く（[Posix 版](https://raw.githubusercontent.com/FreeRTOS/FreeRTOS-Kernel/V11.3.3/portable/ThirdParty/GCC/Posix/port.c)）。このリポジトリの Docker でも動いた | MIT | できた（CMake で取り込める） | 学べた（上の「測った結果」） | 作りが違う |
| [Zephyr](https://docs.zephyrproject.org/latest/boards/native/native_sim/doc/index.html) | 動く（`native_sim`。ふつうの Linux の実行ファイルになる） | [Apache 2.0](https://docs.zephyrproject.org/latest/LICENSING.html) | 不明（ビルドの例は専用の道具 `west`） | 不明 | 不明 |
| [Eclipse ThreadX](https://github.com/eclipse-threadx/threadx) | Linux 向けの移植がある | MIT | CMake で取り込める | 優先度の細かい制御がある。排他は不明 | OSEK などの API に合わせる層がある |
| [ERIKA Enterprise](https://www.erika-enterprise.com/) | 不明 | GPL2（リンクの例外つき）と商用 | 不明（設定からカーネルを作る形） | 固定の優先度と、優先度の上限を使う排他がある | OSEK/VDX の認証がある |
| [Trampoline](https://github.com/TrampolineRTOS/trampoline) | 動く（`posix` の版） | GPL-2.0 | 不明（設定から専用の道具で作る形） | 不明 | API を OSEK/VDX と AUTOSAR OS 4.2 に合わせている |

OSEK/VDX は、AUTOSAR OS の元になった車載の OS の規格。Docker で実際に動かしたのは FreeRTOS だけ。

### 5種類の QCD の比較

「実測」は 2026-12-24 に開発用の PC の Docker で測った値、ほかは公式の資料の値。「―」は、公式の値を見つけられなかった所で、0 という意味ではない。

| 観点 | 見るもの | OSなし（直に呼ぶ） | 自作の OS | 無償の RTOS（FreeRTOS） | 有償の RTOS（embOS・SAFERTOS） | Automotive Linux（AGL・Red Hat） |
| --- | --- | --- | --- | --- | --- | --- |
| Q | 長い処理があるときの、10 ms の処理の間隔（99%がこれ以下） | 50 ms（自作と同じ作りなので同じとみなした。測っていない） | 50.0 ms（実測） | 11.2 ms（実測） | ― | ―（[リアルタイム版の Linux](https://ubuntu.com/real-time/docs/latest/how-to/measure-maximum-latency) の起きる遅れは最大 39 µs、ふつうの版は 129 µs。Ubuntu の例） |
| Q | 処理を1つ動かす手間 | 0.001 µs（実測） | 0.004 µs（実測） | 70 µs（実測。**Linux 版だけの値**で、マイコンの値ではない） | [192 サイクル](https://www.segger.com/products/rtos/embos/technology/performance/)（400 MHz で 0.48 µs） | ― |
| Q | 機能安全（ISO 26262）の認証 | なし | なし | なし | ASIL D（[SAFERTOS](https://www.highintegritysystems.com/safertos/) は認証ずみの版がある） | ASIL B（[Red Hat](https://www.redhat.com/en/resources/in-vehicle-operating-system-datasheet)。決まった機器の上で）。AGL は ― |
| C | はじめの費用 | 0円 | 0円 | 0円（MIT） | [5,980 ユーロから](https://www.segger.com/purchase/pricing/embos/)（embOS。税抜き、1製品） | AGL は公開のソフト。Red Hat は、価格を公開していない（問い合わせ）。[Red Hat の製品は年ごとの契約で、動かす数だけ要る](https://www.redhat.com/en/about/subscription-model-faq)。もとになる [AutoSD](https://sig.centos.org/automotive/latest/) は無償だが、認証はなく、評価と開発用。[終了した CentOS Linux](https://www.centos.org/cl-vs-cs/) とは別で、続いている CentOS Stream をもとにしている |
| C | OS のプログラムの大きさ | 周期を数える分だけ（測っていない） | 289 バイト（実測、x86-64） | 約 22 KB（実測、x86-64）。[一般の RTOS は 4〜9 KB](https://docs.aws.amazon.com/freertos/latest/userguide/dev-guide-freertos-kernel.html) | [6〜15 KB](https://www.highintegritysystems.com/safertos/rtos-features/)（SAFERTOS） | ―（ビルドに[空き 100 GB 以上](https://docs.automotivelinux.org/en/master/01_Getting_Started/02_Building_AGL_Image/02_Preparing_Your_Build_Host/)） |
| D | 使い始めるまでに自分で書く行数 | 周期を数えるコードが要る（`ecu_a` は 10 ms と 200 ms）。行数は測っていない | 35（実測。比べた日の版 f3c8042） | 98（実測。同じ版。つなぐ層 74 ＋ 設定 24） | ―（つなぐ層のほかに、契約が要る） | ―（OS のイメージ作りから） |

**点数**（5がいちばん良い。Q・C は2つの項目の平均）。線引きは、点を付ける前に決めた。「*」は公式の値がなく、仕組みから推定した点。有償の RTOS は、認証も価格も、公開されている製品の値を合わせて付けた（認証つきの版の価格は、どちらも問い合わせ）。

| 項目 | 線引き | OSなし | 自作 | 無償 RTOS | 有償 RTOS | AGL | Red Hat |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Q：急ぐ処理が待たされないか | 途中で切り替えられる 5／待たされる 1 | 1 | 1 | 5 | 5* | 5* | 5* |
| Q：機能安全の認証 | ASIL D 5／ASIL B 3／なし 1 | 1 | 1 | 1 | 5 | 1* | 3 |
| C：はじめの費用 | 0円 5／有償 1 | 5 | 5 | 5 | 1 | 5 | 1 |
| C：OS の大きさ | 1 KB まで 5／100 KB まで 4／それより上 1 | 5* | 5 | 4 | 4 | 1* | 1* |
| D：使い始めるまで | 0行 5／50行まで 4／200行まで 3／契約も要る 2／OS のイメージ作りも要る 1 | 4* | 4 | 3 | 2* | 1* | 1* |
| **合計（Q・C・D を同じ重さ、15点満点）** | | 10 | 10 | **10.5** | 9.5 | 7 | 6 |
| **合計（Q を2倍、20点満点）** | | 11 | 11 | 13.5 | **14.5** | 10 | 10 |

**OSなしと自作の OS の違い**：どちらも処理を1つずつ、終わるまで動かすので、OS が途中で別の処理に切り替えることはない（CPU の割り込みの処理は、どちらでも使える）。違いは、周期の決め方をどこに書くか。OSなしは、呼ぶ側の C に処理ごとに書く。自作の OS は、生成した表（`Os_Tasks`）を共通のコードが見て動かし、時計（`Os_GetTick`）も1つにまとめる。

分かること：

- **QCD を同じ重さで見ると、OSなし・自作・FreeRTOS はほぼ横並び**（差は 0.5 点）。点数だけでは決まらない
- 品質を重く見る量産では、認証のある有償の RTOS が上になる
- 重さや線引きを変えると、順位が入れ替わる。順位そのものより、何を重く見たかを説明できることが大事
- **FreeRTOS にしたのは、QCD の合計が高いからではない**。優先度と排他を学ぶという目的があり、費用0円の決まりで有償を外したため

FreeRTOS にした理由：

- 優先度と排他を学ぶ目的に合う。OSなし・自作の版では、途中での切り替えも、そのための排他も起きない
- 費用0円の決まりに合う
- 今の CMake のビルドにそのまま取り込め、OS の層だけを差し替えられる
- ライセンスが MIT で、利用の条件が軽い

弱点：

- AUTOSAR OS とは作りが違う。車載の OS の設定のしかたを学ぶなら、Trampoline のほうが近い
- Linux 版は時計の遅れがたまる（上の「測った結果」）。時間の正しさの証拠には使えない
- ThreadX も MIT で CMake に取り込めるので、読んだ資料の範囲では、FreeRTOS だけが条件を満たすとは言えない

## 言えないこと

- Linux の上で測ったので、実物の ECU の時間の値としては使えない
- FreeRTOS の版は、ファジングとカバレッジの対象にしていない（自作の版だけ）
- 順番の守りは「優先度」と「終わりを待つこと」の2つ。片方だけを外しても結果は変わらず、両方を外すとテストが落ちる
