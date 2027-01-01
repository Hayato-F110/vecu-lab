# 車速が途切れたら、期限で気づき、疑う相手を分けて故障を知らせる：設計とテストの一覧

Jira の課題：DTE-85（DTE-92 の完了条件も、ここで受け持つ）。設計案は、オーナーが承認済み（2027-01-02）

## 1. 直すもの

車速の入力が `ecu_a` に届かなくなっても、`ecu_a` は最後の値を新しいフレームに入れて送り続ける。「停車中」で止まると、走行中に解錠しうる（SG-004）。また、車速が届かないことは、どちらの ECU も故障として知らせない。

```mermaid
flowchart LR
    sensor["車速センサー<br/>50 ms ごと"]:::base -->|"200 ms 届かない"| a["ecu_a"]:::main
    a -->|"CAN、200 ms ごと<br/>500 ms 届かない"| b["ecu_b"]:::main
    a --> fa["speed_input_fault<br/>疑う：センサーと配線"]:::warn
    b --> fb["speed_lost_fault<br/>疑う：ecu_a か CAN の線"]:::warn
    a -->|"「分からない」を送り続ける"| ok["ecu_b は解錠を断る<br/>「届かない」とは<br/>知らせない"]:::ok
    classDef base fill:#efefed,stroke:#1a1a1a,color:#1a1a1a
    classDef main fill:#d9e8f7,stroke:#1a1a1a,color:#1a1a1a
    classDef warn fill:#fde8d7,stroke:#1a1a1a,color:#1a1a1a
    classDef ok fill:#dcefe0,stroke:#1a1a1a,color:#1a1a1a
```

診断で言うと、`ecu_a` の故障は「センサーの信号が途絶えた」、`ecu_b` の故障は「相手の ECU との通信が途絶えた」に当たる。

## 2. 設計

| 番号 | 決めること | 案 | 採らないと起きること |
| --- | --- | --- | --- |
| D1 | `ecu_a` の入力の期限 | `SpeedInput` に `max_age_ms: 200`。センサーは 50 ms ごとに送るものとする（ドアと同じ。2回続けて抜けても使う） | 古い「停車中」を送り続ける |
| D2 | 期限の長さの根拠 | 止まってから `ecu_b` の車速が替わるまで、ふつうは約 0.4 秒（期限 200 ms ＋ 次の送信まで最大 200 ms ＋ 往復）。攻撃で遅らされた最悪でも、今の約 1.1 秒に 200 ms を足した約 1.3 秒で、SG-004 の許される時間 1.5 秒に収まる | — |
| D3 | 生成器の決まり | 「期限は、その SWC の全部の周期より長く」を、「**いちばん短い周期**より長く、その倍数」に変える。`SpeedSender` には 10 ms と 200 ms の周期があり、今の決まりでは 200 ms の期限が断られるため | 通る最小の 400 ms にすると、最悪が約 1.5 秒になり、余裕がなくなる |
| D4 | 「届いた」と「値の古さ」 | **別の変数に分ける**。BSW は、フレームが認証に通り、再送でないと分かった時に `Rte_OnMessageArrived`（新しい関数）で「届いた」だけを知らせる。値の古さは、今までどおり、値を渡せた時だけ新しくする | 1つの変数で「届いた」ことにすると、保存の失敗が続く間、前の「停車中」の期限が延び続け、走行中に解錠する（SG-004） |
| D4b | `ecu_b` 自身の故障 | `ecu_a` の開始の合図（200 ms ごと）が認証に通ったのに、`ecu_b` が自分の都合（番号の保存・乱数・送信の失敗）で問いを返せなかったときも、`Rte_OnMessageArrived` で「届いた」と知らせる。**問いを返せたのに車速が来ないときは、知らせない** | `ecu_b` の保存が壊れただけで、`ecu_a` か CAN の線を疑わせる（完了条件4に反する）。開始の合図だけで「届いた」とすると、車速だけを止める攻撃に気づけない |
| D5 | 「届かない」の知り方 | 設定で `report_lost: true` を付けた口だけ、読む関数が「期限切れ」「一度も届いていない」を、別の戻り値で返す。値は今までどおり `UNKNOWN`。付けるのは車速の2つの口だけで、ドアの口は変えない。名前と番号は AUTOSAR の RTE（R23-11）に合わせる：期限切れは `RTE_E_MAX_AGE_EXCEEDED`（64）、一度も届いていないは `RTE_E_NEVER_RECEIVED`（133） | 値だけでは、センサーの故障と通信の故障を見分けられない |
| D6 | 入力の行（`io`）の「届いた」 | 決まりにない値は、届いたとしない。壊れたセンサーがでたらめを出し続けるときも、故障にするため。CAN の側は D4（認証に通ったので、送り手は動いている） | でたらめを出すセンサーの故障が、一度も出ない |
| D7 | 時計が一周したとき | 届かない印を、次に届くまで持つ | 約 497 日後に、届いていないのに、故障が消える |
| D8 | 知らせ方 | `DoorFault` と同じ形（`FaultState`。変わったときだけ1回出す）。`ecu_a` は `speed_input_fault`（`SpeedSender_ReportMotion`）、`ecu_b` は `speed_lost_fault`（`SmartUnlock`）。1つの信号を2つの SWC で受ける形は、生成器が断るため、新しい SWC にはしない | — |
| D9 | `ecu_b` が故障とする時間 | 期限と同じ 500 ms。1回の抜けなら間は約 400 ms なので、出ない | 別の時間を足すと、解錠を断っているのに故障が出ない間が増える |
| D10 | `ecu_b` の起動の直後 | 一度も届いていない間だけ、起動から 1000 ms まで故障にしない（解錠は断る）。1回でも届いたら、500 ms に戻る。**1000 ms は仮の値**：`ecu_a` の初めの車速は起動から約 200 ms で出るので、起動の差を約 0.8 秒まで許す | 2つの ECU の起動の差で、毎回、故障が出る |
| D11 | `ecu_a` の起動の直後 | 期限と同じ 200 ms。センサーは、`ecu_a` の起動を待たずに送っているとみなす | — |
| D12 | 出力の口の書き方 | 出力の口ごとに同じ20行を作っていたのを、共通の関数1つ（`WriteIo`）にまとめる | 生成した `ecu_b` の `Rte.c` が、1ファイル500行の上限を超える |

### 2つの課題の分け方

1つの PR で両方を満たし、DTE-92 は同じ証拠で閉じる（オーナーの決定、2027-01-02）。2つの故障を二重に知らせないことは、両方がそろって初めて確かめられるため。

### 直す要求と文書

| 場所 | 直すこと |
| --- | --- |
| 要求 | SWR-036・SWR-040・SWR-042、新しい要求2つ（2つの ECU の知らせ）、部品の表 |
| 設定と生成器 | `report_lost`、D3 の決まり、`04-config-and-generator.md` |
| `06-safety-and-security.md` | 約 1.1 秒の5か所（入力が止まる場合は約 1.3 秒）、AP-016、残るリスク、**わざと故障を出させて `ecu_a` や配線を疑わせる攻撃**（脅威の分析） |
| 安全分析・図 | SA-005〜007・DF-002・DF-004・DF-013、`fta-sg002`・`fta-sg004`・`safety-common-causes`・`vehicle-speed` |

## 3. 完了条件とテストの対応

| 完了条件 | テスト |
| --- | --- |
| 85-1. 期限を過ぎたら「分からない」を送る | 結合 `test_stopped_speed_input_denies_unlock`（停車中のまま入力を止め、断る。直す前は解錠して落ちる）、生成した RTE の単体 `SWR040_old_input_is_unknown`（190 ms は使い、200 ms は使わない。届き直しも。`test_rte_a.c`） |
| 85-2. `ecu_a` が、センサーの故障として知らせ、戻りも知らせる | 結合 `test_speed_input_fault_is_reported_and_cleared`（それぞれ1回だけ）、`test_speed_input_fault_after_start`（入力なしで、190 ms は出ず、200 ms で出る）、`test_broken_speed_input_is_a_fault`（でたらめな値が続く） |
| 85-3・92-1. `ecu_b` が、届かない故障を知らせ、戻りも知らせる | 結合 `test_lost_speed_is_reported_and_cleared`（490 ms は出ず、500 ms で出る。断ることは変わらない） |
| 85-3・92-2. 起動の直後と、1回の抜けでは出ない | 結合 `test_no_fault_just_after_start`（990 ms は出ず、1000 ms で出る）、`test_lost_after_first_speed`（100 ms に1回届いて止まると、600 ms で出る）、`test_one_missing_speed_is_not_a_fault` |
| 85-4. 二重に記録しない | 結合 `test_sensor_fault_is_not_reported_as_lost`（2つの ECU。`ecu_b` は出さない）、`test_lost_line_is_not_a_sensor_fault`（CAN だけを止める。`ecu_a` は出さない）、`test_save_failure_is_not_lost_but_denies`（停車中を受けたあと、保存を失敗させ続ける。**500 ms で解錠を断り**、「届かない」は出さない）、`test_slow_save_is_not_lost_but_denies`（保存を遅らせ続ける。同じことを、本当の時計で見る。手で進める時計では、ECU が保存の終わりを待つため）、`test_own_failure_is_not_reported_as_lost`（結合では送信の失敗。保存の失敗・遅れと、問いを作れない失敗は、単体の `SWR051_own_*` の3つ。乱数の失敗は、動いている ECU では起こせないため） |
| 85-5・92-3. 断り、戻ると解錠できる | 上の結合テストの最後で、正規の操作で解錠する |
| 85-6. 文書 | `tests/docs` の突き合わせ、図を描いて目で確かめる |

ほかに確かめること：

| 確かめること | テスト |
| --- | --- |
| 認証の失敗・再送・問いなしの3つの断り方のどれでも、故障が消えない。最後に正規の車速で消える | 攻撃 `test_rejected_frames_do_not_clear_lost_fault` |
| 車速のフレームだけを止め、開始の合図は通す攻撃でも、500 ms で故障が出る | 攻撃 `test_lost_speed_with_start_is_reported` |
| `ecu_b` が番号を保存できない間に、録った開始の合図を流し続けても、500 ms で故障が出る | 攻撃 `test_replayed_start_does_not_hide_lost_speed`、単体 `SWR051_replayed_start_is_not_arrival`・`SWR051_replayed_plain_is_not_arrival` |
| 番号の保存が期限の間際（170〜190 ms）に終わり、問いが間に合わないときは、「届かない」を出さない | 単体 `SWR051_answer_just_before_limit`（境目の 160 ms と 170 ms も見る）。結合では見ない（手で進める時計は保存の終わりを待ち、本当の時計では 10 ms の差を決めて作れないため） |
| 番号は保存できたが、乱数・送信の失敗で問いを出せない間に、録った開始の合図を再送しても、「届いた」としない。新しい合図なら「届いた」とする | 単体 `SWR051_replayed_start_without_answer` |
| 「間に合わない」の境目は、時間（170 ms）から周期の数を作る。周期が 66 ms でも、すぐ保存できた合図は「間に合う」 | 生成器 `test_answer_limit_is_170_ms`・`test_longest_tick_is_accepted` |
| 攻撃で車速を止めても、1回の遮断につき、出る・消えるが1行ずつ | 同上 |
| `ecu_a` の入力が止まると、`ecu_a` の鍵の更新を断り、戻すと通る | 結合 `test_update_is_denied_after_speed_input_stops` |
| 時計が一周しても、故障が消えない | 単体 `SWR042_lost_stays_after_clock_wraps`（戻り値を見る） |
| 本当の時計で、センサーが 50 ms ごとに送る間は、故障が出ない | 結合（本当の時計）`test_no_speed_fault_while_inputs_arrive` |
| 生成器の新しい決まり（いちばん短い周期・`report_lost` を付けられる口） | `tests/gen` の通る設定・断る設定の表 |
| ドアの期限・戻り値・故障の動きが変わらない | 今ある `SWR006_*`・`SWR007_*` |

### 直す今のテスト

| テスト | 理由 |
| --- | --- |
| `conftest.py`・`measure.py`・`test_smart_unlock_e2e.py`・`test_slow_save.py`・`test_save_process.py` | 車速を1回だけ送っている。模擬のセンサーが、車速も 50 ms ごとに送り直すようにする |
| `tests/unit/test_rte_a.c` | `SpeedInput` を「期限のない口」の例にしている。例を生成器のテストへ移す |
| `test_output.py`・`test_os_version.py` | 出力の行を決め打ちしている所に、新しい故障の行が混ざる |
| `unlock_rte.c`・`tests/model/smart_unlock_csv.c` | 新しい出力の代役が要る。故障の知らせは、モデルとの比較の範囲の外と書く |

### 守りを外す確かめに足すもの

| 外し方 | 落ちるはずのテスト |
| --- | --- |
| `ecu_a` の期限をなくす | `test_stopped_speed_input_denies_unlock` |
| 「届いた」で、値の古さも新しくする | `test_save_failure_is_not_lost_but_denies` |
| 保存の失敗では「届いた」を知らせない | 同上 |
| 自分の都合で問いを返せなくても、「届いた」を知らせない | `SWR051_own_*` の3つ |
| 問いを返せたときも、開始の合図で「届いた」を知らせる | `test_lost_speed_with_start_is_reported` |
| 同じ番号の再送でも「届いた」を知らせる、見た番号を覚えない | `SWR051_replayed_*` の2つ |
| 期限の間際に返した問いの遅れを、相手のせいにする。間に合う問いでも、この ECU の都合とする | `SWR051_answer_just_before_limit` |
| 認証の前に「届いた」を知らせる | `test_rejected_frames_do_not_clear_lost_fault` |
| 期限切れでも、ふつうの戻り値を返す | `test_lost_speed_is_reported_and_cleared` |
| 起動の待ちをなくす／届いたあとにも当てる | `test_no_fault_just_after_start`／`test_lost_after_first_speed` |
| 届かない印を持たない | `SWR042_lost_stays_after_clock_wraps` |
| でたらめな入力を「届いた」とする | `test_broken_speed_input_is_a_fault` |
| 故障を毎周期出す／戻りを出さない（ECU ごと） | `*_is_reported_and_cleared` |

今ある外し方は、型の名前（`VehicleSpeed`）で口を選んでいるので、`ecu_a` の口もまとめて壊れる。信号の名前で選ぶように直す。

## 4. 変わること・残ること

- `ecu_b` 自身の故障が続く間に `ecu_a` も止まると、開始の合図も来なくなるので、500 ms で「届かない」と知らせる。2つの故障なので、二重ではない
- 攻撃者が「止める・通す」をくり返すと、故障の行が、そのつど出る。1回に 500 ms 以上かかるので、あふれるほどではない。残るリスクに書く
- 値がもっともらしく誤る（センサーの固着など）ことは、期限では見つけられない。残るリスクのまま
- `ecu_b` の1つの記録では、`ecu_a` の故障か、線の切断かを決めない
