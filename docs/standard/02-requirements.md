# 要求とテストの対応

ID の付け方は [05-process.md](05-process.md)。テストの列は、`tests/` の下のテストの名前（または、名前の先頭）。安全の目標と ASIL の列は [06 の「危険の分析」](06-safety-and-security.md#危険の分析iso-26262-の考え方) から引き継ぐ。「—」は、安全の目標につながらない要求。割り当てた部品は、下の「部品と要求とテストの対応」。

## 要求のつながり

大きなつながりだけの図。1つずつの対応は、下の表を見る。

```mermaid
flowchart LR
    y1["SYS-001<br/>キーで解錠"]:::warn --> w1["SWR-001・002<br/>SWR-019・023"]:::main
    y2["SYS-002<br/>10秒で施錠"]:::warn --> w2["SWR-003・005<br/>SWR-044・049<br/>SWR-052〜054"]:::main
    y3["SYS-003<br/>開いたら<br/>施錠しない"]:::warn --> w3["SWR-004"]:::main
    y4["SYS-004<br/>不明なら<br/>施錠しない"]:::warn --> w4["SWR-002<br/>SWR-006・007"]:::main
    y5["SYS-005<br/>正規の要求だけ"]:::warn --> w5["SWR-010〜018<br/>SWR-020〜022・024<br/>SWR-045"]:::main
    y6["SYS-006<br/>鍵を替える"]:::warn --> w6["SWR-030〜037<br/>SWR-046〜048"]:::main
    y7["SYS-007<br/>走行中は<br/>解錠しない"]:::warn --> w7["SWR-040〜043<br/>SWR-050・051"]:::main
    w1 & w2 & w3 & w4 --> t1["tests/unit/<br/>test_smart_unlock.c ほか"]:::ok
    w5 --> t2["tests/unit/ と<br/>test_attacks.py<br/>test_challenge.py"]:::ok
    w1 & w2 & w3 & w4 --> t3["tests/integration/"]:::ok
    w6 --> t4["test_keym.c・test_nvm.c<br/>test_keym_init.c<br/>test_key_update.py<br/>test_update_motion.py<br/>test_same_key.py"]:::ok
    w7 --> t5["test_rte.c<br/>test_speed_sender.c<br/>test_vehicle_speed.py<br/>test_speed_faults.py"]:::ok
    classDef main fill:#d9e8f7,stroke:#1a1a1a,color:#1a1a1a
    classDef warn fill:#fde8d7,stroke:#1a1a1a,color:#1a1a1a
    classDef ok fill:#dcefe0,stroke:#1a1a1a,color:#1a1a1a
```

### 部品と要求とテストの対応

構成の部品ごとに、受け持つ要求と、確かめるテストを書く。要求を足したら、この表にも足す（抜けは [test_project_tables.py](../../tests/docs/test_project_tables.py) が見つける）。部品どうしの関わりは [01 の「層」](01-architecture.md#層)、テストの名前は下の要求の表。

| 部品 | ファイル | 受け持つ要求 | 単体テスト | 結合テスト |
| --- | --- | --- | --- | --- |
| KeyReceiver（キー受付） | `ecu_a/swc/KeyReceiver.c` | SWR-001 | `test_key_receiver.c` | `test_smart_unlock_e2e.py` |
| SpeedSender（車速の送信） | `ecu_a/swc/SpeedSender.c` | SWR-036（車の状態の知らせ）・SWR-040・SWR-050 | `test_speed_sender.c` | `test_vehicle_speed.py`・`test_speed_faults.py` |
| SmartUnlock（解錠と再施錠） | `ecu_b/swc/SmartUnlock.c`・`ecu_b/swc/LockCheck.c` | SWR-002〜006・SWR-036（車の状態の知らせ）・SWR-043・SWR-051・SWR-052〜054（錠が動いたかの確かめ） | `test_smart_unlock.c`・`test_smart_unlock_speed.c`・`test_lock_check.c`・`test_lock_change.c` | `test_smart_unlock_e2e.py`・`test_vehicle_speed.py`・`test_speed_faults.py`・`test_lock_retry.py` |
| RTE（生成するつなぎ） | `tools/vecugen/` | SWR-015（値の範囲）・SWR-007・SWR-040・SWR-042・SWR-052（古い値）・SWR-050・SWR-051（届かないことの見分け） | `test_rte.c`・`test_rte_skip.c`・`test_rte_output.c`・`test_rte_a.c` | `test_smart_unlock_e2e.py`・`test_vehicle_speed.py` |
| SecPdu（組み立てと再送の検知） | `bsw/secpdu/` | SWR-010〜015・SWR-021・SWR-024・SWR-033・SWR-036・SWR-041・SWR-051（届いたことの知らせ） | `test_secpdu.c`・`test_parse.c`・`test_held.c`・`test_held_arrived.c`・`test_held_sender.c`・`test_held_tick.c`・`test_held_update.c`・`test_message_limit.c`・`test_constants.c`（長さの関係） | `test_attacks.py`・`test_challenge.py`・`test_slow_save.py` |
| Challenge（問いの管理） | `bsw/challenge/` | SWR-020〜023・SWR-041 | `test_challenge.c`・`test_challenge_sender.c` | `test_challenge.py` |
| KeyM（鍵の更新） | `bsw/keym/` | SWR-030・SWR-031・SWR-033・SWR-034・SWR-036・SWR-037 | `test_keym.c`・`test_keym_init.c` | `test_key_update.py`・`test_update_motion.py`・`test_same_key.py` |
| BswM（車の状態） | `bsw/bswm/` | SWR-036 | `test_bswm.c` | `test_update_motion.py` |
| Csm・Crypto（鍵と暗号の計算） | `bsw/csm/`・`bsw/crypto/` | SWR-010・SWR-011・SWR-020（乱数）・SWR-032・SWR-037（鍵を比べる）・SWR-047 | `test_crypto.c`・`test_csm.c`。ほかは、SecPdu と KeyM のテストで本物を使う | `test_attacks.py`・`test_same_key.py` |
| NvM（保存） | `bsw/platform/NvM` | SWR-013・SWR-014・SWR-024・SWR-031・SWR-032・SWR-046・SWR-047（鍵を渡さない）・SWR-048 | `test_nvm.c`・`test_nvm_key.c`・`test_nvm_reply.c`・`test_nvm_worker.c`・`test_nvm_message.c` | `test_save_process.py`・`test_slow_save.py`・`test_key_update.py`・`test_start_guards.py` |
| CanIf（CAN の口） | `bsw/platform/CanIf.c` | SWR-015（CAN ID と種類）・SWR-016・SWR-019 | なし（本物の口が要る） | `test_attacks.py`・`test_smart_unlock_e2e.py` |
| EcuM・Dem・IoHwAb（起動・記録・入出力） | `bsw/platform/EcuM` | SWR-015（入力の行）・SWR-018・SWR-019・SWR-032・SWR-037（起動しない）・SWR-044・SWR-045・SWR-047・SWR-049 | `test_ecum_output.c`・`test_ecum_standard.c`・`test_ecum_tick.c`・`test_ecum_late.c`（書き出しと、閉じた番号を埋めることと、1周期に呼ぶ順番と、遅れの扱いだけ。ほかはプロセスごと動かす） | `test_start_guards.py`・`test_output.py`・`test_lock_retry.py`・`test_bad_input.py`・`test_same_key.py`・`test_key_update.py`・`test_stopped_ecu.py` |
| Os（周期） | `bsw/os/`・`bsw/os_freertos/` | SWR-003（10秒の数え方）・SWR-049（番号だけを進める） | `test_os.c`・`test_os_limit.c`・`test_os_clock.c`・`test_call_task.c` | `test_os_version.py` |
| ECU の入口 | `ecu_a/main.c`・`ecu_b/main.c` | なし（`EcuM_Run` を呼ぶだけ） | なし | `test_smart_unlock_e2e.py` |
| 更新の道具（ECU の外） | `tests/integration/key_tool.py` | SWR-035 | なし | `test_key_update.py`・`test_unfinished_update.py` |

### 要求の分析

要求のまとまりごとに、優先度・実現できる根拠・まわりへの影響を書く。**優先度は決まった式で付ける**：まとまりの中に、安全の目標（SG）かサイバーセキュリティの目標（CG）につながる要求が1つでもあれば「高」、なければ「中」。同じ「高」の中の順番は、Jira の優先度で決める。要求を足したら、どれか1つのまとまりに入れる（抜け・重なり・優先度の食い違いは [test_verification_plan.py](../../tests/docs/test_verification_plan.py) が見つける）。

| まとまり | 要求 | 優先度 | 実現できる根拠 | まわりへの影響 |
| --- | --- | --- | --- | --- |
| 解錠と再施錠の判断 | SWR-002〜004・SWR-006・SWR-007 | 高 | 2つの ECU をつないだテストで動いた（`test_key_press_unlocks_door_and_relocks_after_10s`） | 錠：指示が届かないと、判断と実際がずれる。ドアのセンサー：50 ms ごとに送り続けることを求める |
| 錠が動いたかの確かめ | SWR-052〜054 | 高 | 出力を詰まらせる結合テストで動いた（`test_lock_retry.py`） | 錠の状態のセンサー：変わらなくても 50 ms ごとに送り続けることを求める。錠：動かないと、同じ向きの指示が3回、そのあとは10秒ごとに2回届く |
| 操作の受け付けと記録 | SWR-001・SWR-005・SWR-018・SWR-047 | 中 | 同じ。記録は標準エラーに出すだけ | キー：押すたびに1回。記録を読む人：鍵の値は出ない |
| 出力・起動・遅れ | SWR-044・SWR-045・SWR-049 | 高 | 本当の時計のテストで動いた（`test_keeps_time_while_output_is_not_read_for_15s`） | 出力を読むプログラム：読まないと、古い記録を失う。OS：100 ms 以上止めると、その分の周期を飛ばす |
| 暗号・認証・再送の検知 | SWR-010〜015 | 高 | 暗号の計算は1回 約 0.006 ms（[測った結果](../timing.md#測った結果)） | CAN：カウンターと認証の印の分だけフレームが長くなり、CAN FD が要る。整備：鍵を両方の ECU にそろえて書く |
| CAN の口と量 | SWR-016・SWR-019 | 高 | 攻撃のテストで動いた（`test_attacks.py`） | CAN：1周期に64個を超えた分は、次の周期に回る。相手の ECU：送りすぎないことを求める（DTE-88 で変える） |
| 問いのやり取りと保存の待ち | SWR-020〜024 | 高 | 保存の返事は、ふつう1周期、最大6周期（[測った結果](../timing.md#測った結果)） | CAN：1回の解錠に3フレーム要る。相手の ECU：200 ms の間に答えることを求める |
| 車速 | SWR-040〜043・SWR-050・SWR-051 | 高 | 2つの ECU をつないだテストで動いた（`test_two_ecus_moving_then_stopped`） | 車速のセンサー：止まっていても送り続けることを求める。乗る人：車速が届かないと、キーで解錠できない |
| 鍵の更新 | SWR-030〜037 | 高 | 鍵の書き込みは中央 約 4 ms、測った中の最大は 1周期を超えた（[測った結果](../timing.md#測った結果)） | 整備の道具：停車中に使い、返事を待つことを求める。乗る人：片方だけ替わった間は、解錠できない |
| ファイルの守り | SWR-046・SWR-048 | 高 | 保存の途中で止めるテストで動いた（`test_save_process.py`） | 保存の場所：ふつうのファイルと、1つの ECU だけが使うフォルダを求める。起動：前の保存が残ると、最長5秒待つ |

## システムの要求（SYS）

| ID | 要求 | テスト |
| --- | --- | --- |
| SYS-001 | キーの操作で、ドアを解錠する（SYS-007 で断るときを除く） | `test_key_press_unlocks_door_and_relocks_after_10s` |
| SYS-002 | 解錠から10秒以内にドアが開かなければ、施錠する。ECU が 100 ms 以上止まったときは、止まった時間だけ遅れる（SWR-049）。施錠の指示が錠に届かなければ、ドアを見直して出し直す（SWR-053）。10秒の間に `ecu_b` が再起動したときは、施錠しない（SWR-002） | 同上、`test_relocks_after_10s_in_real_time`、`test_restart_while_waiting_stays_unlocked` |
| SYS-003 | 10秒以内にドアが開いたら、自動では施錠しない | `test_opening_door_cancels_relock` |
| SYS-004 | ドアの開閉が分からないときは、起動のときも含めて自動では施錠せず、故障を出す | `test_invalid_door_value_becomes_unknown`、`test_start_never_moves_lock`、`test_does_not_lock_after_door_input_stops` |
| SYS-005 | 解錠の要求は、CAN の上で暗号化し、正規のものだけを受け入れる | `test_frame_on_bus_is_readable_only_with_key`、`test_attacks.py`・`test_challenge.py` の全部 |
| SYS-006 | 解錠用の鍵を、正規の道具だけが、停車中にだけ、安全に新しい鍵へ替えられる | `test_unlock_with_new_key_after_update`、`test_key_update.py`・`test_update_motion.py` の全部、`test_same_key.py` |
| SYS-007 | 走行中（車速 5 km/h 以上。1〜4 km/h は停車とみなす）と、車速が分からないときは、解錠しない | `test_two_ecus_moving_then_stopped`、`test_unlock_when_stopped`、`test_unlock_is_denied_when_moving` |

## ソフトウェアの要求：SWC（SWR-001〜）

| ID | 要求 | 上位 | テスト | 安全の目標 | ASIL |
| --- | --- | --- | --- | --- | --- |
| SWR-001 | `KeyReceiver` は、キーの操作1回につき、解錠の手順（SWR-020〜023）を1回始める。同じ周期に「要求なし」が続いても、操作を失わない | SYS-001 | `test_key_press_unlocks_door_and_relocks_after_10s`、`test_key_input_is_not_erased_by_following_none`、`SWR001_*` | — | — |
| SWR-002 | `SmartUnlock` は、起動しただけでは錠を動かさない。ドアが閉・開・分からないのどれでも、あとで閉まっても同じ（中の人を閉じ込めないため。SG-002）。解錠の要求には、SWR-043 で断るときを除き、どの状態でも解錠する。確かめた要求がなければ、解錠しない | SYS-001・SYS-004 | `SWR002_*`、`test_start_never_moves_lock`、`test_restart_after_exit_does_not_lock`、`SWR002_request_is_not_erased_by_following_none` | SG-001・SG-002・SG-003・SG-004 | B |
| SWR-003 | 解錠から 10.00 秒の周期で、ドアが閉まっていれば施錠する。Runnable の周期を変えても、10秒は変わらない。SWR-049 で飛ばした周期は、10秒に数えない。10秒の間に `ecu_b` が再起動したときは、施錠しない（SWR-002） | SYS-002 | `SWR003_*`、`test_restart_while_waiting_stays_unlocked` | SG-001・SG-003 | B |
| SWR-004 | 待っている間にドアが開いたら、タイマーを止め、解錠のままにする。10秒ちょうどに開いたときも同じ。閉めても施錠しない | SYS-003 | `SWR004_*` | SG-001 | B |
| SWR-005 | 解錠中に正当な要求が来たら（SWR-043 で断るときを除く）、10秒を最初から数える | SYS-002 | `SWR005_*` | — | — |
| SWR-006 | ドアの開閉が分からない間は故障を出す。10秒の時点で分からなければ、施錠しない | SYS-004 | `SWR006_*` | SG-001 | B |
| SWR-007 | ドアの開閉の入力は、変わらなくても 50 ms ごとに届くものとする。最後に受け取ってから 200 ms たったら（200 ms ちょうどを含む）、「分からない」とする。範囲外の値と、読めない行も、届いた周期に「分からない」とする。正しい値が届いたら、その値に戻る。200 ms は周期の番号の差で数える。ECU が止まって周期が遅れたときの番号の進め方は SWR-049。ドアが分からないときの動きは SWR-002・SWR-006 | SYS-004 | `SWR007_*`、`test_invalid_door_value_becomes_unknown`、`test_does_not_lock_after_door_input_stops`、`test_locks_when_door_input_is_fresh`、`test_missed_door_inputs`、`test_door_input_recovers`、`test_locked_door_stays_locked_when_input_stops` | SG-001 | B |
| SWR-044 | 標準出力・標準エラーの読み手がいなくなっても、標準出力（パイプ）が読まれずにいっぱいでも、ECU は動き続け、10秒の施錠と、要求の確かめを続ける。書けなかった記録の行は失われてよい。書けなかった出力の値は、最後の値だけを、書けるようになったら、記録の行より先に出し直す。**錠への指示だけは覚えず、書けなければ、その周期に捨てる**（前の番号の値が書けずに、試せなかったときも）。古い指示をあとで出すと、そのあいだに開いたドアを施錠し、走り出した車を解錠するため。出し直すかは SWR-053 で決める。捨てたあとは、次の指示が書けるまで、最長 500 ms、記録の行とほかの値を書かずに場所を空けておく | SYS-002 | `test_output.py` の全部、`SWR044_*` | SG-001・SG-003・SG-004 | B |
| SWR-045 | 標準入力・標準出力・標準エラー（0〜2番）が閉じたまま起動しても、CAN のフレームを入力の行として読まず、出力の行をほかのファイルに混ぜない。閉じている番号を、ほかのファイルを開く前に `/dev/null` で埋める。できなければ起動しない | SYS-005 | `SWR045_*`、`test_can_frame_is_not_read_as_input` | SG-001・SG-003・SG-004 | B |
| SWR-049 | 周期が 100 ms 以上遅れたら（100 ms ちょうどを含む）、遅れた周期を動かさない。周期の番号だけを、止まった分（最大1秒分）進めてから入力を読み、次の周期は今から1周期あとに動かす。止まる前の値は番号の差で期限切れになり、止まっている間に届いた値は新しい値として使う。入力を読んでいる間に止まったときも、遅れた周期を動かさず、番号を進めて読み直す。飛ばしたことを1回記録する。進めた数は RTE にも知らせ、車速が届かない故障までの時間には数えない（SWR-050・SWR-051）。手で時計を進めるとき（`--manual`）は見ない | SYS-002・SYS-004・SYS-007 | `SWR049_*`、`test_stopped_ecu.py` の全部、`test_skip_limit.py` | SG-001・SG-003・SG-004 | B |
| SWR-052 | 錠の状態の入力（`lock_state`。施錠 0・解錠 1・分からない 2）は、変わらなくても 50 ms ごとに届くものとする。最後に受け取ってから 200 ms たったら（200 ms ちょうどを含む）、「分からない」とする。範囲外の値と、読めない行も同じ。錠の故障（`lock_fault`）は、次のどちらかがある間。(1) 錠の状態が分からない。分かる値が届いたら消す。起動から 200 ms までは出さない。(2) 指示しても動かなかった（SWR-053）。次に、指示で錠が動いたのを確かめたときだけ消す（指示の前からそうなっていたときは、消さない）。出るときと消えるときに、1回ずつ知らせる | SYS-002 | `LockCheck_fault_*`、`LockCheck_read_failure_is_unknown`、`test_bad_lock_state_*`、`test_false_lock_state_never_starts_a_command` | SG-001・SG-003・SG-004 | B |
| SWR-053 | 錠への指示を出したら、錠の状態で、動いたかを確かめる。300 ms の間に1回でも指示のとおりになれば、終わる（前の指示の確かめの途中で要求が通ったときと、アンロックの指示の前から、もう「解錠」だったときは、300 ms の終わりの状態で決める。前の指示で錠があとから動くことと、手で動かす前の古い値が届いていることがあるため）。ならなければ、**その周期までのドアと車速で決め直す**。施錠：ずっと「閉」だったときだけ出し直す。1周期でも「閉」でなければ、出し直さずに「解錠のまま」にする。解錠：ずっと停車中だったときだけ出し直し、10秒を数え直す。1周期でも走行中か不明になれば、理由（SWR-043 の 1・2）を出してやめる。1つの判断で出すのは3回まで。3回目から 300 ms たっても動かなければ、故障（SWR-052）を知らせる。施錠は「待ち」に戻し、そのあとは最後に出してから10秒ごとに、300 ms あけて2回だけ出す（1回目が書けずに捨てられても、そのあと空けておく場所に2回目が書けるため）。解錠は、理由 3（錠が動かない）を出してやめ、「待ち」のまま10秒で施錠する。錠の状態が分からないときも3回まで出し、そのあとは動いたとみなす（最後に出してから、指示と違う状態を1回でも見ていれば、動かなかったとする）。解錠の要求が通ったら、前の確かめを捨てて1回目から始める | SYS-002・SYS-003・SYS-007 | `LockCheck_*`、`test_lock_retry.py` の全部、`test_lock_check_fits_deadline_and_kept_space` | SG-001・SG-003・SG-004 | B |
| SWR-054 | 確かめを待っていないときに、錠の状態が、最後に分かった値から別の値に変わったら、手で動かしたとみなす。「施錠」で解錠になれば「解錠のまま」、「待ち」「解錠のまま」で施錠になれば「施錠」にする。**指示は出さない**。起動の直後（「解錠のまま」）でも同じ | SYS-002・SYS-003 | `LockCheck_moved_*`、`test_false_lock_state_never_starts_a_command` | SG-002 | B |

### 状態の図と表（SmartUnlock）

図の「解錠の要求」は、ドアが閉・不明のとき（開のときは「解錠のまま」になる）。待ちの間にもう一度要求が来たら、10秒を0から数え直す。図は大事な矢印だけなので、食い違うときは表を正とする。

```mermaid
stateDiagram-v2
    state "施錠" as Locked
    state "待ち（10秒を数える）" as Wait
    state "解錠のまま" as Hold
    [*] --> Hold
    Locked --> Wait: 解錠の要求
    Wait --> Wait: 解錠の要求（0秒から）
    Wait --> Locked: 10秒、ドアが閉
    Wait --> Hold: ドアが開
    Wait --> Hold: 10秒、ドアが不明
    Locked --> Hold: 手で解錠
    Locked --> Hold: 確かめの間にドアが開・不明
    Locked --> Wait: 出し直しても動かない
    Wait --> Locked: 手で施錠
    Hold --> Locked: 手で施錠
    Hold --> Wait: 解錠の要求
```

| 今の状態 | 起きたこと | 次の状態 | 出力 |
| --- | --- | --- | --- |
| どの状態でも | 解錠の要求（ドアが閉・不明） | 待ち（0秒から） | 解錠 |
| どの状態でも | 解錠の要求（ドアが開） | 解錠のまま | 解錠 |
| 待ち | ドアが開 | 解錠のまま | — |
| 待ち | 10秒、ドアが閉 | 施錠 | 施錠 |
| 待ち | 10秒、ドアが不明 | 解錠のまま | — |
| 施錠 | 確かめの間にドアが開・不明（錠は動いていない） | 解錠のまま | — |
| 施錠 | 出し直しても動かない | 待ち（最後に出した時から数える） | 故障 |
| 施錠 | 手で解錠 | 解錠のまま | — |
| 待ち | 手で施錠 | 施錠 | — |
| 解錠のまま | 手で施錠 | 施錠 | — |

起動の直後は「解錠のまま」から始め、錠を動かさない（SWR-002）。この名前は「自動では施錠しない」の意味で、起動の直後の錠が、実際に開いているとは限らない。錠は、電源が切れても最後の位置に残るものとみなす（確かめていない前提）。

指示を出したあと、300 ms たっても錠が動かないときは、次のように決める（SWR-053）。

| 出した指示 | 待つ間のこと | 出力 | 状態 |
| --- | --- | --- | --- |
| 施錠 | ドアはずっと閉 | 施錠（3回まで） | 変えない |
| 施錠 | ドアが一度でも開・不明 | — | 解錠のまま |
| 施錠 | 3回出しても動かない | 故障 | 待ち |
| 解錠 | ずっと停車中 | 解錠（3回まで） | 変えない。10秒を数え直す |
| 解錠 | 一度でも走行中・不明 | 理由 1・2 | 変えない |
| 解錠 | 3回出しても動かない | 理由 3、故障 | 変えない |

同じ周期に重なったときの優先：解錠の要求 → ドアが開 → 10秒 → 錠の確かめの結果。

図と表の「解錠の要求」は、車速の条件（SWR-043）を通ったもの。断った要求は、要求がないのと同じで、どの状態でも、状態・錠・タイマーを変えない。

## ソフトウェアの要求：通信の守り（SWR-010〜）

受け手は、次の順に確かめる。カウンターを進めるのは、認証と保存のあと。

**届いた時点で決めること**と、**保存できたあとで決めること**を分ける。届いた時点：長さ・新しさ・問い・認証と、`ecu_a` の「問いが 200 ms の間に届いたか」。保存できたあと：値の範囲と、SWC へ渡すこと。鍵の更新の「停車中か」は、両方で見る。

```mermaid
flowchart TB
    f["届いたフレーム"] --> g1["① 長さ：決めた長さか"]:::main -->|合う| g2["② 新しさ：カウンターが<br/>前より大きいか<br/>解錠の要求と車速は、<br/>有効な問いもあるか<br/>（比べるだけ）"]:::main
    g2 -->|新しい| g3["③ 認証：タグが合うか<br/>（解錠の要求と車速は、<br/>問いも含める）"]:::main -->|通る| g4["④ 保存：保存できたか<br/>（別のプロセスで進め、<br/>周期は止めない）"]:::main
    g4 -->|"200 ms 未満でできた<br/>（届いた順に渡す）"| c["カウンターを進める"]:::ok --> g5["⑤ 値の範囲：決めた値か"]:::warn -->|正しい| swc["SWC へ渡す<br/>（開始の合図と問いは<br/>Challenge へ、<br/>鍵の更新は KeyM へ）"]:::ok
    g1 & g2 & g3 -->|断る| n1["何も変えず<br/>理由を記録"]:::ng
    g4 -->|保存に失敗| n3["錠・タイマー・カウンターは<br/>変えず、理由を記録<br/>（問いは使い終わり）"]:::ng
    g4 -->|"200 ms たった<br/>・待つ間に鍵が替わった<br/>（その周期に捨てる）"| n2
    g5 -->|断る| n2["錠とタイマーは変えず<br/>理由を記録<br/>（カウンターは覚え、<br/>問いは使い終わり）"]:::ng
    classDef main fill:#d9e8f7,stroke:#1a1a1a,color:#1a1a1a
    classDef warn fill:#fde8d7,stroke:#1a1a1a,color:#1a1a1a
    classDef ok fill:#dcefe0,stroke:#1a1a1a,color:#1a1a1a
    classDef ng fill:#fbdada,stroke:#c81414,color:#1a1a1a
```

| ID | 要求 | 上位 | テスト | 安全の目標 | ASIL |
| --- | --- | --- | --- | --- | --- |
| SWR-010 | 要求を AES-128-GCM で暗号化し、認証に通ったものだけを RTE へ渡す。`Crypto_Decrypt` が失敗したときは、出力を 0 で消す | SYS-005 | `SWR010_*`、`test_spoofing_without_key`、`test_plaintext_command` | SG-003・SG-004 | B |
| SWR-011 | フレームのどの1ビットが変わっても断る | SYS-005 | `SWR011_*`、`test_tampering` | SG-003・SG-004 | B |
| SWR-012 | 最後に受け入れたカウンター（保存を待っている分を含む）以下のフレームを断る。断ったときは、錠とタイマーを変えない。認証に通る前に断ったときは、カウンターも変えない（認証に通ったあとに値の範囲で断ったときは、カウンターだけ進める） | SYS-005 | `SWR012_*`、`test_replay*` | SG-003・SG-004 | B |
| SWR-013 | 受け入れたカウンターを保存し、再起動のあとも SWR-012 を守る。値は2つの欄に交互に書き、途中で止まっても、前の値か新しい値のどちらかを読む。読むときは、壊れていない欄の大きいほうを使う。鍵の更新のカウンターは、両方の欄に書いてから渡す。保存できない・両方の欄が壊れている・読めない・保存先のフォルダがない・設定（メッセージの数）が上限を超えるときは受け入れない | SYS-005 | `SWR013_*`、`test_replay_after_ecu_restart`、`test_broken_counter_file_stops_start`、`test_missing_nvm_folder_stops_start`、`test_too_long_nvm_path_stops_start`、`test_message_limit.c` | SG-003・SG-004 | B |
| SWR-014 | 送り手は、同じ鍵で同じカウンターを二度と使わない（再起動・書き込みの失敗・使い切り・保存先を別の ECU と分け合う・保存した欄の片方が壊れる場合を含む）。使う範囲は、起動のときと、残りが半分になったときに、先に両方の欄へ保存しておく。保存した範囲を使い切ったら送らない | SYS-005 | `SWR014_*`、`test_sender_restart_does_not_reuse_counter`、`test_ecus_sharing_nvm_folder_keep_separate_counters` | SG-003・SG-004 | B |
| SWR-015 | 長さ・CAN ID・値の範囲が決まりと違うものを断る。開始の合図（UnlockStart・SpeedStart）は、中身が全部 0 でなければ断り、問いを出さない。標準入力の行は、値 0 の文字が混ざったものと、`tick` の回数が 10000 を超えるものを断る。鍵の更新の中身は SWR-030 | SYS-005 | `SWR015_*`、`test_start_undefined_payload`、`SWR020_undefined_start_keeps_challenge`、`test_frame_for_other_message`、`test_other_frame_kinds_are_ignored`、`test_authenticated_but_undefined_value`、`test_unknown_line_is_reported_and_ignored`（模擬の入力）、`test_zero_byte_in_line_is_rejected`、`test_tick_limit` | SG-001・SG-003・SG-004 | B |
| SWR-016 | 1周期に読むフレームを 64 個までにし、大量のフレームで SWC を止めない | SYS-005 | `test_flood_of_garbage` | SG-001・SG-003・SG-004 | B |
| SWR-017 | 廃止。SWR-032 に替えた | — | — | — | — |
| SWR-018 | 断った理由を、出来事として記録する | SYS-005 | `test_attacks.py`・`test_challenge.py`（各テストの `events`） | — | — |
| SWR-019 | CAN の口が止まった・消えたら、続く間に1回だけ記録し、戻ったら受信を再開する。起動のときに口を開けなければ、起動しない。止まっている間に送れなかった要求は、記録して捨てる | SYS-001 | `test_reports_and_recovers_when_can_goes_down`、`test_reopens_when_can_interface_is_recreated`、`test_missing_can_interface_stops_start`、`test_request_is_not_sent_later_when_can_is_down` | — | — |
| SWR-020 | `ecu_b` は、認証に通った開始の合図（UnlockStart・SpeedStart）を受けるたびに、予測できない 8 バイトの値（問い）を新しく作って送る。前の問いは無効にする。乱数を作れない・問いを送れないときは記録し、有効な問いがない状態にする。断った開始の合図では、前の問いを変えない。解錠の問いと車速の問いは別で、互いに影響しない | SYS-005 | `SWR020_*`、`test_challenges_differ`、`test_rejected_start_keeps_challenge`、`test_start_*` | SG-003・SG-004 | B |
| SWR-021 | `ecu_b` は、有効な問いがあり、その問いを認証の計算に含めた要求（解錠の要求と車速）だけを受け入れる。問いは、送ってから 200 ms の間だけ有効で（200 ms ちょうどは無効。時計の値が一周しても、有効に戻らない）、認証に通った要求1回で使い終わる（保存や値の範囲で断ったときも）。認証に通る前に断った要求では、問いを変えない。電源を入れ直すと無効になる | SYS-005 | `SWR021_*`、`test_held_frame_*`、`test_old_response_is_rejected_under_new_challenge`、`test_command_without_challenge`、`test_challenge_window_is_200ms` | SG-003・SG-004 | B |
| SWR-022 | `ecu_a` は、自分のキー操作・車速の送信から 200 ms の間に届いた、認証に通った問いにだけ、1回だけ答える（200 ms ちょうどは答えない）。それ以外の問いには答えず、記録する。断った問いでは、待っている操作を取り消さない | SYS-005 | `SWR022_*`、`test_held_start_does_not_make_ecu_a_answer`、`test_challenge_attacks`、`test_challenge_replay` | SG-003・SG-004 | B |
| SWR-023 | `ecu_a` は、200 ms の間に問いが届かなければ、その操作（車速は、その回の送信）をあきらめて1回だけ記録する。待つ間にもう一度操作されたら、開始の合図を送り直し、200 ms を数え直す | SYS-001 | `SWR023_*`、`test_no_challenge_gives_up_and_recovers` | SG-003・SG-004 | B |
| SWR-024 | カウンターの保存を待つ間も、周期を止めない。保存は、別のプロセス（メモリーを分けた、別のプログラム）に頼み、返事が来たかを毎周期、待たずに見る。返事の長さ・番号・値・書けた数が頼んだものと違えば、保存できなかったとみなし、電源を入れ直すまでそのプロセスを使わない。保存のプロセスを作れなければ起動しない。終わるときは、頼んだ保存の返事と、保存のプロセスの終わりを、合わせて約2秒まで待つ。終わらなければ、その保存を失敗とし、理由と、異常を示す終了コードを出して終わる。認証に通ったフレームは保存できるまで渡さずに持ち、**届いた順に**渡す。持つのはメッセージごとに1つで、待つ間に届いた次のフレームは捨て、1回だけ `NVM_BUSY` を記録する。捨てたフレームのカウンターも覚えて保存し、あとで流されても断る（カウンターを保存する前に電源が切れた場合を除く。`06-safety-and-security.md` の「残るリスク」）。届いてから 200 ms たっても保存が終わらなければ、その周期に捨てて `NVM_LATE` を記録し、カウンターだけを覚えて保存する（あとで保存が終わっても渡さない。時計の値が一周しても、有効に戻らない）。車速を、遅れて捨てたとき・待つ間に次の車速を捨てたときは、新しい値があったと分かっているので、SWC の車速を「分からない」にする | SYS-001・SYS-002・SYS-005 | `SWR024_*`、`SWR013_broken_reply_is_refused`、`test_slow_save.py` の全部、`test_stopped_save_process_refuses_but_relocks`、`test_does_not_start_without_save_process`、`test_quit_finishes_saves`、`test_quit_gives_up_on_stuck_save` | SG-003・SG-004 | B |

### 状態の図と表（Challenge・NvM・BswM）

SmartUnlock のほかに、前の値を覚えて動きを変える BSW の部品3つ。表の「コードの値」は、[test_verification_plan.py](../../tests/docs/test_verification_plan.py) がコードにあることを確かめる。

```mermaid
stateDiagram-v2
    state "Challenge 受け手（ecu_b）" as R {
        state "問いなし" as R0
        state "問いを出した" as R1
        [*] --> R0
        R0 --> R1: 開始の合図
        R1 --> R1: 開始の合図（新しい問い）
        R1 --> R0: 使った・200 ms・鍵の更新
    }
    state "Challenge 送り手（ecu_a）" as S {
        state "待っていない" as S0
        state "問いを待つ" as S1
        state "問いの保存を待つ" as S2
        [*] --> S0
        S0 --> S1: 操作
        S1 --> S2: 問いが届いた
        S1 --> S0: 200 ms
        S2 --> S0: 保存できて答えた
        S2 --> S1: 保存できない
    }
```

```mermaid
stateDiagram-v2
    state "NvM の保存（番号ごと）" as N {
        state "終わった" as N1
        state "保存中" as N2
        state "失敗" as N0
        state "使えない" as N3
        [*] --> N0
        N0 --> N2: 頼む
        N1 --> N2: 頼む
        N2 --> N1: 全部書けた
        N2 --> N0: 書けない
        N2 --> N3: 返事が壊れた・相手が終わった
    }
    state "BswM の車の状態" as B {
        state "分からない" as B0
        state "停車中" as B1
        state "走行中" as B2
        [*] --> B0
        B0 --> B1: 停車中の知らせ
        B1 --> B2: 走行中の知らせ
        B2 --> B1: 停車中の知らせ
        B1 --> B0: 決まりにない値
        B2 --> B0: 決まりにない値
    }
```

図は大事な矢印だけなので、食い違うときは、下の表を正とする。

| 部品 | 今の状態 | コードの値 | 起きたこと | 次の状態 | テスト |
| --- | --- | --- | --- | --- | --- |
| Challenge 受け手 | 問いなし・問いを出した | `valid` | 正しい開始の合図が届き、問いを作って送れた | 問いを出した（新しい問いだけが有効） | `SWR020_new_start_replaces_challenge` |
| Challenge 受け手 | 問いなし・問いを出した | `valid` | 問いを作れない・送れない | 問いなし | `SWR020_random_failure`・`SWR020_transmit_failure` |
| Challenge 受け手 | 問いを出した | `valid` | 中身が決まりと違う開始の合図 | 変わらない | `SWR020_undefined_start_keeps_challenge` |
| Challenge 受け手 | 問いを出した | `valid` | 認証に通った答えが届いた | 問いなし（保存の結果を待たない） | `SWR021_challenge_is_used_when_command_arrives` |
| Challenge 受け手 | 問いを出した | `valid` | 200 ms たった | 問いなし（時計が一周しても戻らない） | `SWR021_expires_exactly_at_timeout`・`SWR021_expired_never_revives` |
| Challenge 送り手 | どの状態でも | `pending`・`arrived` | 操作があり、開始の合図を送れた | 問いを待つ（前の操作は置き換える） | `SWR023_second_press_restarts` |
| Challenge 送り手 | どの状態でも | `pending`・`arrived` | 操作があったが、開始の合図を送れない | 待っていない | `SWR023_failed_start_does_not_wait` |
| Challenge 送り手 | 問いを待つ | `arrived` | 200 ms の間に問いが届いた | 問いの保存を待つ | `SWR022_judges_time_at_arrival` |
| Challenge 送り手 | 問いを待つ | `pending` | 200 ms たった | 待っていない（1回だけ記録） | `SWR023_gives_up_once_at_timeout` |
| Challenge 送り手 | 問いの保存を待つ | `pending`・`arrived` | 保存できた | 待っていない（1回だけ答える） | `SWR022_answers_once` |
| Challenge 送り手 | 問いの保存を待つ | `arrived` | 番号を保存できない・保存が 200 ms を過ぎた | 問いを待つ（もう 200 ms たっていれば、その周期に待つのをやめる） | `SWR023_lost_challenge_times_out`・`SWR023_late_challenge_times_out` |
| Challenge 送り手 | 待っていない | `pending` | 問いが届いた | 変わらない（答えず、記録する） | `SWR022_does_not_answer_without_press` |
| NvM | 終わった・失敗 | `NVM_DONE`・`NVM_FAILED` | 保存を頼んだ | 保存中 | `SWR024_saves_in_background_independently` |
| NvM | 保存中 | `NVM_BUSY` | 返事がまだ来ない | 変わらない（周期を止めない） | `SWR024_waits_for_reply_without_blocking` |
| NvM | 保存中 | `NVM_BUSY` | 頼んだ欄の全部に書けた返事 | 終わった | `SWR024_waits_for_reply_without_blocking` |
| NvM | 保存中 | `NVM_BUSY` | 一部しか書けなかった返事 | 失敗（次は、書けなかった欄から） | `SWR013_partial_save_picks_next_slot` |
| NvM | 保存中 | `isLost` | 返事が壊れていた・相手が終わった | 使えない（電源を入れ直すまで、頼んでも失敗） | `SWR013_broken_reply_is_refused`・`SWR013_stopped_worker_is_refused` |
| BswM | 起動 | `BSWM_MOTION_UNKNOWN` | 初めの知らせが来る前 | 分からない | `SWR036_unknown_until_first_report` |
| BswM | どの状態でも | `BSWM_MOTION_MOVING`・`BSWM_MOTION_STOPPED` | 走行中・停車中の知らせ | 知らせのとおり。次の知らせまで変わらない | `SWR036_keeps_last_report` |
| BswM | どの状態でも | `BSWM_MOTION_UNKNOWN` | 決まりにない値の知らせ | 分からない | `SWR036_undefined_value_is_unknown` |

鍵の更新（SWR-033）は、受け手の「問いを出した」と送り手の待ちを、どちらも取り消す（`SWR033_*`）。

## ソフトウェアの要求：車速（SWR-040〜）

流れの図は [01-architecture.md](01-architecture.md)「車速の流れ」。

| ID | 要求 | 上位 | テスト | 安全の目標 | ASIL |
| --- | --- | --- | --- | --- | --- |
| SWR-040 | `SpeedSender` は、200 ms ごとに、その時点（問いを頼む時点）の車速を送る。読めない・範囲外の入力が来たら、前の値でなく `UNKNOWN` を送る。車速の入力は、変わらなくても 50 ms ごとに届くものとし、最後に受け取ってから 200 ms たったら（200 ms ちょうどを含む）、「分からない」として `UNKNOWN` を送る | SYS-007 | `SWR040_*`、`test_speed_is_sent_every_200ms`、`test_invalid_speed_input_denies_unlock`、`test_stopped_speed_input_denies_unlock` | SG-004 | B |
| SWR-041 | `ecu_b` は、認証に通り、有効な問いへの答えである車速だけを使う（確かめ方は SWR-010〜015・020・021、`ecu_a` の側は SWR-022・023 と同じ）。問いが届かないときの記録は、1回の送信ごとに出す | SYS-005・SYS-007 | `test_speed_*`、`test_held_speed_*`、`test_unlock_frame_is_not_speed`、`test_speed_frame_is_not_unlock`、`test_unlock_key_cannot_make_speed*`、`test_missing_speed_challenge_is_reported_each_time` | SG-004 | B |
| SWR-042 | 車速を一度も受け取っていない・最後に受け取ってから 500 ms たった（500 ms ちょうどを含む）・認証に通った範囲外の値が届いた・`UNKNOWN` が届いたときは、車速を「分からない」とする。500 ms は、SWC に渡したときから数える（保存を待つ時間は、SWR-024 で別に 200 ms 未満に抑える）。認証の前に断ったフレームと、保存に失敗したフレームでは、車速も古さも変えない（保存が遅れたときは SWR-024）。鍵を替えても、受け取り済みの車速は 500 ms まで使う | SYS-007 | `SWR042_*`、`test_unlock_needs_speed`、`test_speed_age_window_is_500ms`、`test_undefined_speed_becomes_unknown`、`test_rejected_speed_does_not_refresh_age`、`test_unsaved_speed_is_not_used`、`test_speed_before_update_is_still_used`、`test_unlock_is_denied_until_new_speed_after_stop` | SG-004 | B |
| SWR-043 | 車速が 5 km/h 以上、または分からないときは、解錠の要求を断る。錠・状態・10秒のタイマーを変えず、理由（1 = 走行中、2 = 車速が分からない）を1回出す。断った要求は捨て、あとで停車しても解錠しない。断った要求は「要求がない」のと同じに扱い、同じ周期の残りの処理（10秒の施錠・ドアが開いた）をする。同じ周期に車速と解錠の要求が届いたら、新しい車速で決める | SYS-007 | `SWR043_*`、`test_denied_request_*`、`test_uses_speed_of_same_tick` | SG-004 | B |
| SWR-050 | `ecu_a` は、車速の入力が最後に届いてから 200 ms たったら（200 ms ちょうどを含む）、入力の故障（`speed_input_fault`）を知らせる。疑うのは、センサーと、`ecu_a` までの配線。起動してから一度も届かないときも、200 ms で知らせる。`ecu_a` が止まって SWR-049 で飛ばした周期は、この時間に数えない。読めない・範囲外の値は、届いたことにしない。センサーが送ってきた `UNKNOWN` は、届いたとする。出るときと消えるときに、1回ずつ知らせる | SYS-007 | `SWR050_*`、`test_speed_input_fault_*`、`test_broken_speed_input_is_a_fault`、`test_unknown_speed_input_is_not_a_fault`、`test_stop_is_not_a_sensor_fault`、`test_lost_line_is_not_a_sensor_fault`、`test_no_speed_fault_while_inputs_arrive` | SG-004 | B |
| SWR-051 | `ecu_b` は、車速のフレームが最後に認証に通ってから 500 ms たったら（500 ms ちょうどを含む）、車速が届かない故障（`speed_lost_fault`）を知らせる。疑うのは、`ecu_a` か CAN の線。起動してから一度も届かないときは、1000 ms で知らせる（2つの ECU の起動の差を許す。解錠は、その間も断る）。**届かないのが `ecu_b` の都合なら、知らせない**：`ecu_b` が止まって SWR-049 で飛ばした周期は、この時間に数えない。止まる前の分は残し、0 からは数え直さない。認証に通った車速を保存できないとき、開始の合図が認証に通ったのに、番号の保存・乱数・送信の失敗で問いを返せないとき、番号の保存が期限（200 ms）まで 30 ms 以内に終わり、返した問いが間に合わないことがあるときは、`ecu_a` は動いているとみなす。ただし、起動してから初めて届いた番号のときだけ（保存できずに断った合図の再送では、みなさない）。問いを返せたのに車速が来なければ、届かないとする。断ったフレーム（偽物・再送・問いなし）では、故障を消さない。この「動いている」は故障の知らせだけに使い、車速の古さ（SWR-042）は変えない。出るときと消えるときに、1回ずつ知らせる | SYS-007 | `SWR051_*`、`test_lost_speed_is_reported_and_cleared`、`test_no_fault_just_after_start`、`test_lost_after_first_speed`、`test_one_missing_speed_is_not_a_fault`、`test_sensor_fault_is_not_reported_as_lost`、`test_save_failure_is_not_lost_but_denies`、`test_slow_save_is_not_lost_but_denies`、`test_own_failure_is_not_reported_as_lost`、`test_rejected_frames_do_not_clear_lost_fault`、`test_lost_speed_with_start_is_reported`、`test_replayed_start_does_not_hide_lost_speed`、`test_stop_is_not_lost_speed`、`test_lost_speed_is_reported_after_stop`、`test_repeated_stops_do_not_hide_lost_speed`、`test_start_held_during_stop_is_not_lost_speed`、`test_real_pair_survives_one_stop` | SG-004 | B |

## ソフトウェアの要求：鍵の更新（SWR-030〜）

更新の道具（工場の設備・診断機に当たる。ここでは試験側の [key_tool.py](../../tests/integration/key_tool.py)）が、ECU ごとに1フレームを送る。確かめる順番は、上の図と同じ。

```mermaid
sequenceDiagram
    participant T as 更新の道具
    participant E as ecu_a（ecu_b も同じ）
    participant F as 鍵のファイル
    Note over T: 両方の ECU を<br/>「終わっていない」と記録する
    Note over T: カウンターを保存してから、<br/>更新専用の鍵で、新しい鍵を守る
    T->>E: KeyUpdate（新しい鍵）
    Note over E: 長さ → 新しさ → 認証 → 保存 → 中身<br/>→ 停車中か（届いた時点と今）
    E->>F: 別名のファイルに書き、名前を置き換える
    alt 保存できた
        Note over E: 使う鍵を替え、<br/>出した問い・待っている操作を取り消す
        E->>T: KeyStatus（新しい鍵で守る）
        Note over T: 新しい鍵で復号でき、<br/>送ったカウンターが入っていれば<br/>「終わった」と記録する
    else 保存できない・止まった
        Note over E: 記録し、返事をしない。<br/>前の鍵か新しい鍵の、正しい1つが残る
        Note over T: 新しいカウンターで、同じ鍵を送り直す。<br/>だめなら「終わっていない」と知らせる
    end
```

| ID | 要求 | 上位 | テスト | 安全の目標 | ASIL |
| --- | --- | --- | --- | --- | --- |
| SWR-030 | ECU は、自分の更新専用の鍵で認証に通り、再送でなく、中身が決まりどおり（替える鍵の番号が正しく、残りが 0 で、新しい鍵が、その ECU が持つ、替える対象以外のどの鍵とも違う値）の KeyUpdate だけで、解錠用の鍵を替える。更新専用の鍵は ECU ごとに別で、ほかの用途に使わない。断ったときは、鍵・問い・待っている操作・錠・タイマーを変えない | SYS-006 | `SWR030_*`、`test_update_attacks`、`test_update_undefined_payload`、`test_update_replay_does_not_roll_back`、`test_rejected_update_changes_nothing`、生成器の `BROKEN_UPDATE` | SG-003・SG-004 | B |
| SWR-031 | 新しい鍵は、保存し終えてから使い始める。保存のどの段階で止まっても、次の起動では、前の鍵か新しい鍵のどちらか一方で動く。保存の失敗が返ったら、前の鍵のまま動き、記録し、KeyStatus を返さない。ただし、名前を置き換えたあとのフォルダの確定だけが失敗したときは、次の起動で新しい鍵になりうる | SYS-006 | `SWR031_*`、`test_new_key_survives_restart`、`test_store_failure_then_retry`、`test_kill_during_update_then_retry` | — | — |
| SWR-032 | 鍵のファイルが、ない・長さが違う・1ビットでも変わっているときは、起動しない | SYS-006 | `SWR032_*`、`test_broken_key_stops_start` | SG-003 | B |
| SWR-033 | 解錠用の鍵を替えたら、すぐに前の鍵のフレームを断る（車速の鍵は替わらないので、車速は届き続ける）。出していた問いと待っている操作は取り消す。保存を待っている、前の鍵で守ったフレームは、鍵が替わった周期に捨てて `KEY_REPLACED` を記録し、カウンターだけを覚えて保存する（もう捨てたフレームは、記録を増やさない）。カウンターは 0 に戻さない。錠と 10 秒のタイマーは変えない | SYS-005・SYS-006 | `SWR033_*`、`test_old_key_frames_are_rejected`、`test_challenge_before_update_is_dead`、`test_update_keeps_counters`、`test_update_does_not_change_lock_or_timer`、`test_speed_flows_between_updates` | SG-003・SG-004 | B |
| SWR-034 | 鍵を替え終えたら、受け入れた KeyUpdate のカウンターを、新しい鍵で守って返す（KeyStatus）。鍵の値は、出来事の記録・標準出力・標準エラー・KeyStatus に出さない | SYS-006 | `SWR034_*`、`test_status_proves_new_key`、`test_keys_never_appear_in_output`、`test_no_key_files_in_repository` | — | — |
| SWR-035 | 更新の道具は、送る前にカウンターを保存し、送り直すときも新しいカウンターで作り直す。保存できない・前の値がない・壊れているときは送らない（最初の1回だけ、明示して 0 にする）。車速の鍵・どちらかの ECU の更新専用の鍵と同じ値は送らない。両方の ECU の更新専用の鍵とカウンターがそろっていないときは、記録も送信もせずに断る。KeyStatus が来るまで、同じ新しい鍵で送り直す。1つ目のフレームを送る前に、両方の ECU を「終わっていない」とファイルに残し、KeyStatus が届いた ECU だけを「終わった」に変える。残っている間は、失敗したときと、道具を始めたときに知らせる。やり直すときは、前に替わった ECU も飛ばさない。記録がない・壊れているときは、両方が終わっていないとみなす。記録できないときは送らない。記録と知らせに、鍵の値も、鍵から計算した値も出さない | SYS-006 | `test_tool_never_reuses_counter`、`test_tool_rejects_false_proof`、`test_tool_refuses_keys_for_other_uses`、`test_resend_after_lost_status`、`test_unfinished_update_is_remembered`、`test_error_while_sending_leaves_unfinished`、`test_unfinished_is_written_before_sending`、`test_no_send_when_record_fails`、`test_update_both_refuses_other_keys`、`test_update_both_needs_both_keys`、`test_broken_counter_changes_no_key`、`test_finished_update_is_quiet`、`test_broken_record_is_unfinished`、`test_initialize_refuses_existing_record`、`test_tool_never_shows_keys`、`test_restart_retries_both`、`test_replaced_keys_clear_only_the_record` | — | — |
| SWR-036 | ECU は、KeyUpdate を受けた時点か、そのカウンターを保存できた時点で、SWC の最後の知らせが「走行中」（車速 5 km/h 以上）か「車速が分からない」なら、正しい KeyUpdate でも鍵を替えない。SWC は 10 ms ごとに車の状態を知らせる。受信はその周期の SWC より先なので、**使うのは前の周期の知らせ**（同じ周期に届いた車速はまだ使わない）。前の周期までに届いた車速か解錠の要求を、保存を待ったあとに渡した周期・捨てたフレームのカウンターの保存が終わった周期では、更新を次の周期まで待たせ、その周期の SWC の知らせで決める（車速を捨てて「分からない」になった直後に、前の「停車中」で替えないため）。起動してから SWC が初めて知らせるまでは「分からない」とする。断ったときは、理由を1回だけ記録し、KeyStatus を返さず、鍵・出した問い・待っている操作・錠・タイマーを変えない。カウンターだけ進める。断った更新は捨て、停車しても替えない | SYS-006・SYS-007 | `SWR036_*`、`test_update_motion.py` の全部、生成器の `BROKEN_MODE` | — | — |
| SWR-037 | ECU が持つ鍵のうち、どれか2つが同じ値なら、起動しない。カウンターを読む前・CAN の口を開く前に比べ、CAN には何も送らない。理由と、その2つの鍵の番号を標準エラーに出し、鍵の値は出さない | SYS-006 | `SWR037_*`、`test_same_keys_stop_start`、`test_same_keys_are_found_first`、`test_restart_after_rejected_same_key` | SG-003・SG-004 | B |
| SWR-046 | 鍵・カウンターのファイルは、ふつうのファイルだけを読み書きする。リンク・名前付きパイプ・フォルダなら、待たずに失敗にする（起動のときは起動しない。行き先のないリンクも、工場出荷の状態とみなさない）。仮のファイル（`.new`）は、残っていれば消してから、持ち主だけが読める権限で新しく作り、すでにあるファイルには書かない | SYS-005・SYS-006 | `SWR046_*`、`test_odd_stored_file_stops_start`、`test_leftover_new_file_is_replaced` | SG-003・SG-004 | B |
| SWR-047 | 鍵の表と、保存を待っている中身（更新の新しい鍵が入る）は、正常に終わるときと、起動に失敗したときに消す。鍵を持っている間は、異常終了の記録を取らせず、ほかのプロセスに中をのぞかせない。その設定ができなければ起動しない。保存のプロセスは、鍵を読む前に分ける（鍵の写しを持たせない） | SYS-005・SYS-006 | `SWR047_*`、`test_keys_are_gone_after_run`、`test_memory_is_not_dumped`、`test_save_process_has_no_keys` | — | — |
| SWR-048 | 同じ ECU の、前の保存のプロセスが全部終わるまで、起動を最長5秒待つ。終わらなければ、理由を出して起動しない。印にするファイル（`lock_<ECU の名前>`）が、ふつうのファイルでなければ、待たずに起動しない。同じ ECU を2つ同時に動かすことも断る | SYS-005・SYS-006 | `test_old_save_does_not_overwrite_new_one`、`test_start_waits_up_to_five_seconds`、`test_second_instance_does_not_start`、`test_odd_lock_file_stops_start` | SG-003・SG-004 | B |

片方の ECU だけ替わった間は、解錠できない（`test_one_side_updated_then_recovers`）。停車中に、道具が両方の ECU の更新をやり直せば直る。道具は、両方の証拠が届くまで「終わっていない」と知らせる。

`ecu_b` の車速は、最後の受信から 500 ms で「分からない」になる（SWR-042）。前の周期の知らせを使うので、更新は 500 ms に届いたものまで通り、510 ms から断る。解錠より1周期（10 ms）遅い。

### フレームの形

どのフレームを暗号化し、どのフレームに MAC（改ざんを見つけるための値）を付けるかの一覧は、[ネットワーク構成図の表](../network.md#2-can-のメッセージ)にある。ここは、フレームの中の並びだけを書く。

| メッセージ | CAN ID・data_id | 向き | 中身 | 中身のほかに認証するデータ（フレームのデータ部には入れない） |
| --- | --- | --- | --- | --- |
| UnlockStart | 0x121 | `ecu_a` → `ecu_b` | 全部 0（8） | CAN ID（4）‖ data_id（2） |
| UnlockChallenge | 0x122 | `ecu_b` → `ecu_a` | 問い（8） | CAN ID（4）‖ data_id（2） |
| UnlockCmd | 0x120 | `ecu_a` → `ecu_b` | 0 バイト目が要求（1 = 解錠）、残りは 0（合わせて 8） | CAN ID（4）‖ data_id（2）‖ 問い（8） |
| SpeedStart | 0x141 | `ecu_a` → `ecu_b` | 全部 0（8） | CAN ID（4）‖ data_id（2） |
| SpeedChallenge | 0x142 | `ecu_b` → `ecu_a` | 問い（8） | CAN ID（4）‖ data_id（2） |
| VehicleSpeed | 0x140 | `ecu_a` → `ecu_b` | 0 バイト目が車速（0〜250 km/h、254 = 分からない）、残りは 0（合わせて 8） | CAN ID（4）‖ data_id（2）‖ 問い（8） |
| KeyUpdateA・KeyUpdateB | 0x130・0x131 | 道具 → `ecu_a`・`ecu_b` | 替える鍵の番号（1）‖ 0（7）‖ 新しい鍵（16） | CAN ID（4）‖ data_id（2） |
| KeyStatusA・KeyStatusB | 0x132・0x133 | `ecu_a`・`ecu_b` → 道具 | 受け入れた KeyUpdate のカウンター（8） | CAN ID（4）‖ data_id（2） |

フレームの長さは「中身＋24 バイト」。KeyUpdate は 48 バイト、ほかは 32 バイト。使う鍵は、KeyUpdate が ECU ごとの更新専用の鍵（KEY_UPDATE_A・KEY_UPDATE_B）、車速の3つ（SpeedStart・SpeedChallenge・VehicleSpeed）が車速専用の鍵（SPEED。CAN からは替えられない）、ほかは解錠用の鍵（UNLOCK_CMD。KeyStatus は、替えたあとの新しい値）。

UnlockCmd と VehicleSpeed の残りの 7 バイトは、送り手が 0 にする。受け手は確かめない（作れるのは鍵を持つ送り手だけ）。

UnlockCmd と VehicleSpeed では、問いを送らない。両方の ECU が知っているので、認証の計算にだけ入れる。下の図は、問いを入れる前の共通の部分。

![32 バイトのフレーム。カウンター8、暗号文8、認証タグ16 の順。CAN ID と番号（data_id）、カウンター、暗号文を同じ鍵で計算して、認証タグを作る](../images/secured-frame.png)

| 位置 | 長さ | 中身 |
| --- | --- | --- |
| 0 | 8 | カウンター（ビッグエンディアン、1 から） |
| 8 | 8（KeyUpdate は 24） | 暗号文 |
| 16（KeyUpdate は 32） | 16 | 認証タグ |

- nonce（12 バイト）＝ data_id（2）‖ 0（2）‖ カウンター（8）
- 数は、どれもビッグエンディアン。問いは、8 バイトをそのままの順で使う
