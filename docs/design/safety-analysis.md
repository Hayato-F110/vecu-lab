# 部品ごとの故障の分析

「この部品が壊れたら、錠はどうなるか」を、部品と故障の型の全部の組で調べた表。[安全の目標](../standard/06-safety-and-security.md#安全の目標)（SG-001〜004）を破る故障を見つけ、対策・残るリスクのどちらかに行き着かせる。

## 方法

- **順番**：小さい所から大きい所へ見る。部品の出力がおかしくなったと仮定し、錠への影響をたどる（FMEA：故障の型と影響の分析）
- **故障の型**は4つ。ソフトウェアの部品は、すり減って壊れることがなく、決まった出力の誤りとして現れるので、出力の現れ方で分ける

| 型 | 意味 |
| --- | --- |
| 出ない | 出すはずの値・処理が、出ない |
| 誤る | 違う値を出す |
| 遅れる | 正しい値を、遅れて出す |
| 余分に出る | 出すはずのないときに出す。同じものを2回出す |

- **原因**は、設計・コードの誤りと、動いている間の異常（メモリーの値が化ける、止まる、入力が来ない）。ハードの故障の割合は、PC の上なので計算しない
- **扱い**は3つ。「対策あり」は、対策を確かめるテストがある。「残るリスク」は、[標準の一覧](../standard/06-safety-and-security.md#残るリスク)の行の、初めの言葉を書く。「安全に影響しない」は、SG-001〜004 のどれも破らない
- 部品・故障の型・行き先の抜けは、[test_safety_analysis.py](../../tests/docs/test_safety_analysis.py) が見つける。影響の読みが正しいかは、レビューでコードと突き合わせる
- 部品・守り・要求を足したら、この表にも足す

## 部品の ASIL

1つの ECU は1つのプロセスで、部品の間にメモリーの区切りがない。どの部品の誤りも、ほかの部品の値を壊せる。ISO 26262 は、干渉しないと示せない部品どうしが混ざるとき、全部をいちばん高い ASIL で作るよう求めるので、**全部を B として扱う**。

| 部品 | 受け持つ要求から決まる ASIL | 扱う ASIL |
| --- | --- | --- |
| KeyReceiver | QM | B |
| SpeedSender | B | B |
| SmartUnlock | B | B |
| RTE | B | B |
| SecPdu | B | B |
| Challenge | B | B |
| KeyM | QM | B |
| BswM | QM | B |
| Csm・Crypto | B | B |
| NvM | B | B |
| CanIf | B | B |
| EcuM・Dem・IoHwAb | B | B |
| Os | B | B |
| ECU の入口 | QM | B |

- 今は、書き方の決まり・レビュー・テストを、全部の部品に同じように当てている。QM だから軽くしたものはない
- 外の部品（wolfSSL・Linux・FreeRTOS）は、ASIL B で作られたものではない。使い道に合うかの確かめは[コードの出どころ](../standard/07-code-origin.md#選んだ理由と使い道に合うかの確かめ)

## 部品ごとの故障

| 番号 | 部品 | 故障の型 | 原因の例 | 影響 | 気づき方と対策 | テスト | 扱い |
| --- | --- | --- | --- | --- | --- | --- | --- |
| SA-001 | KeyReceiver | 出ない | 操作を読む前に、次の「要求なし」で上書きする | 解錠しない。錠は動かない | RTE が、操作を読まれるまで残す。持ち主が、もう一度操作する | `test_key_input_is_not_erased_by_following_none` | 安全に影響しない |
| SA-002 | KeyReceiver | 誤る | 決まっていない値を、解錠の操作と読む | 操作していないのに解錠の手順が始まる | 「解錠」の値のときだけ送る。走行中なら `ecu_b` が断る | `SWR001_other_value_is_not_sent`・`SWR015_undefined_key_operation_is_not_delivered`・`test_unlock_is_denied_when_moving` | 対策あり |
| SA-003 | KeyReceiver | 遅れる | 周期が遅れ、操作から時間がたって送る | 走り出したあとに要求が届きうる | `ecu_b` が、要求の届いた周期の車速で断る | `test_uses_speed_of_same_tick`・`test_unlock_is_denied_when_moving` | 対策あり |
| SA-004 | KeyReceiver | 余分に出る | 1回の操作を2回送る | 10秒を数え直し、施錠が遅れる | 1回の操作は1回だけ渡る | `SWR001_unlock_operation_is_sent_once`・`SWR015_key_operation_is_delivered_once` | 対策あり |
| SA-005 | SpeedSender | 出ない | `ecu_a` が止まる | `ecu_b` に車速が届かない。止まる直前の「停車中」が、500 ms までは残る（SG-004） | 500 ms 届かなければ「分からない」とし、解錠を断る。期限の中では見分けられない | `test_speed_age_window_is_500ms`・`test_unlock_needs_speed` | 残るリスク「走り出した直後の短い間は、解錠が通りうる」 |
| SA-006 | SpeedSender | 誤る | 車速の入力が止まり、最後の「停車中」を送り続ける | 走行中に解錠しうる（SG-004） | 範囲の外の値は「分からない」にする。もっともらしい誤りは見分けられない | `SWR040_invalid_input_is_sent_as_unknown` | 残るリスク「`ecu_a` への車速の入力は、確かめていない」 |
| SA-007 | SpeedSender | 遅れる | 送る周期と、問いの往復の分だけ古い | 走り出した直後に解錠しうる（SG-004） | 問いと期限で、古さを約 1.1 秒までに抑える | `test_speed_challenge_window_is_200ms`・`test_speed_age_window_is_500ms` | 残るリスク「走り出した直後の短い間は、解錠が通りうる」 |
| SA-008 | SpeedSender | 余分に出る | 続けて何度も送る | 処理が増え、周期が遅れうる | 問いのない車速は断る。1周期に読む数に上限があるが、上限の効き目は、テストで確かめられていない | `test_speed_without_challenge`・`test_speed_flood` | 残るリスク「大量のフレームで再施錠を遅らせる攻撃」 |
| SA-009 | SmartUnlock | 出ない | 解錠の指示を出さない | 中の人を、外から助けにくい（SG-002） | なし。機械の鍵で開けると仮定する。施錠の指示が出ないときは、解錠のままなので SG-001 は守れる | `SWR002_unlocks_on_request` | 残るリスク「部品が壊れたままだと」 |
| SA-010 | SmartUnlock | 誤る | 状態・10秒の数え・ドアの値が、動いている間に化ける | 開いたドアを施錠する（SG-001）、走行中に解錠する（SG-004） | 設計の誤りは、状態の表のテストで見る。化けた値には気づけない | `SWR006_unknown_door_is_not_relocked_and_is_reported`・`SWR043_threshold` | 残るリスク「動いている間に、`ecu_a`・`ecu_b` のメモリーの値」 |
| SA-011 | SmartUnlock | 遅れる | 10秒の数え方を誤る | 解錠のままの時間が延びる。または、10秒より早く施錠する | 秒からの換算は生成器が行い、周期を変えても10秒のまま | `SWR003_relocks_exactly_at_10s`・`SWR003_10s_does_not_depend_on_period` | 対策あり |
| SA-012 | SmartUnlock | 余分に出る | 要求がないのに解錠する。ドアを閉めたあとに施錠する | 走行中の解錠（SG-004）、降りた人の締め出し | 確かめた要求があるときだけ解錠する。一度開いたら、閉めても施錠しない | `SWR002_ignores_request_none`・`SWR004_door_open_stops_timer_and_close_does_not_relock` | 対策あり |
| SA-013 | RTE | 出ない | 受けた値を SWC に渡さない | SWC が、ドアや車速を知らないまま動く | 届かなければ「分からない」になる。ドアが分からなければ施錠せず、車速が分からなければ解錠しない | `SWR042_never_received`・`test_does_not_lock_at_start_until_door_is_closed` | 対策あり |
| SA-014 | RTE | 誤る | 別の口の値を渡す。範囲の外の値を渡す | 開いたドアの施錠（SG-001）、走行中の解錠（SG-004） | 口ごとに置き場所を分け、範囲の外は「分からない」にする | `SWR015_input_goes_to_its_own_port`・`SWR015_signal_is_read_from_its_byte`・`SWR015_output_goes_to_its_own_place`・`SWR042_range_boundaries`・`SWR015_undefined_door_becomes_unknown` | 対策あり |
| SA-015 | RTE | 遅れる | 入力が止まったあとも、前の値を渡す | 開いたドアを施錠しうる（SG-001）。止まる前の「停車中」で解錠しうる（SG-004。扱いは SA-005 と同じ） | 期限（ドア 200 ms、車速 500 ms）を過ぎた値は「分からない」にする。期限の中では気づけない | `SWR007_door_expires_exactly_at_max_age`・`SWR042_expires_exactly_at_max_age` | 残るリスク「ドアの開閉の入力が止まってから 200 ms の間は」 |
| SA-016 | RTE | 余分に出る | 1つの要求を、2回渡す | 断った要求が、停車したあとに通る | 読まれた要求は消す | `SWR043_denied_request_is_dropped`・`test_denied_request_is_not_replayed_after_stop` | 対策あり |
| SA-017 | SecPdu | 出ない | 正しいフレームを断る | 解錠しない。車速が届かなければ「分からない」になる。続くあいだ、解錠できない（SG-002） | 解錠を断る側に倒れる。断った理由を記録する | `test_unlock_needs_speed`・`test_fake_large_counter_does_not_lock_out` | 残るリスク「部品が壊れたままだと」 |
| SA-018 | SecPdu | 誤る | 壊れた・偽のフレームを通す | 走行中の解錠（SG-004） | 認証に通ったものだけを渡し、範囲も確かめる | `SWR011_every_flipped_bit_is_rejected`・`test_authenticated_but_undefined_value` | 対策あり |
| SA-019 | SecPdu | 遅れる | 番号の保存が遅い | 古い車速・古い要求を使う（SG-004） | 200 ms を過ぎたものは捨て、車速は「分からない」にする | `SWR024_late_save_is_not_delivered`・`SWR024_late_speed_becomes_unknown_before_next_command` | 対策あり |
| SA-020 | SecPdu | 余分に出る | 同じフレームを2回渡す | 要求が2回届いたことになる | 前に受けた番号以下は断る。保存を待ったものも1回だけ渡す | `SWR012_replay_is_rejected`・`SWR024_delivers_once_after_saved` | 対策あり |
| SA-021 | Challenge | 出ない | 乱数を作れず、問いを出せない | 解錠も車速の受け取りもできない。続くあいだ、解錠できない（SG-002） | 前の問いを使い回さず、有効な問いがない状態にする | `SWR020_random_failure`・`test_no_challenge_gives_up_and_recovers` | 残るリスク「部品が壊れたままだと」 |
| SA-022 | Challenge | 誤る | 同じ問いを、くり返し出す | 前の要求・前の車速が通りうる（SG-004） | 問いは毎回変わる。番号による再送の検知が効くのは、一度届いたフレームだけ。止めておいたフレームを断るのは、問いだけ。同じ問いが出たことに気づく仕組みはない | `test_challenges_differ`・`test_old_response_is_rejected_under_new_challenge` | 残るリスク「問いは真性乱数ではない」 |
| SA-023 | Challenge | 遅れる | 期限の切れた問いを、有効とみなす | 遅れて届いた車速・要求を使う（SG-004） | 200 ms ちょうどで無効にする。時計が一周しても戻らない | `SWR021_expires_exactly_at_timeout`・`SWR021_expired_never_revives` | 対策あり |
| SA-024 | Challenge | 余分に出る | 1つの問いに、2回答える・2回受ける | 1回の操作で、2回解錠する | 答えるのも、受けるのも1回だけ | `SWR021_challenge_is_used_once`・`SWR022_answers_once` | 対策あり |
| SA-025 | KeyM | 出ない | 保存に失敗し、鍵が替わらない | 前の鍵のまま動く。もう片方の ECU だけが替わっていれば、送り直しが通るまで解錠できない（SG-002） | 返事を返さず、道具が送り直す | `SWR031_store_failure_keeps_old_key`・`test_store_failure_then_retry` | 残るリスク「部品が壊れたままだと」 |
| SA-026 | KeyM | 誤る | 違う鍵を入れる。ほかの用途と同じ値の鍵を入れる | 解錠できない。車速を守る鍵と同じなら、車速を偽れる（SG-004） | 中身を確かめ、ほかの鍵と同じ値は断る。起動のときも比べる | `SWR030_new_key_differs_from_all_other_keys`・`SWR037_any_same_pair_stops_start` | 対策あり |
| SA-027 | KeyM | 遅れる | 鍵の保存が終わるまで、周期が止まる | 10秒の施錠と、入力の期限が遅れる。約 0.4 秒より長く止まると、たまった古い「閉」で、開いたドアを施錠しうる（SG-001。SA-047 と同じ） | 停車中の更新のときだけ起きる。止まる長さは見張っていない。テストは手で進める時計なので、止まる影響は見えない | `test_update_does_not_change_lock_or_timer` | 残るリスク「鍵の保存は、終わるまで周期を止める」 |
| SA-028 | KeyM | 余分に出る | 走行中に替える。昔の更新で前の鍵に戻す | 途中で止まると、片方の鍵だけが替わり、解錠できなくなる（SG-002） | 停車中だけ替え、昔の更新は断る。ただし、一度も届いていない更新は、次の更新が成功するまで通る（SA-043 も同じ） | `test_denied_when_moving`・`test_update_replay_does_not_roll_back` | 残るリスク「止めておいた鍵の更新は」 |
| SA-029 | BswM | 出ない | SWC の知らせが来ない・途中で止まる | 鍵の更新だけに効く。途中で止まると、最後の「停車中」のまま、走行中でも鍵の更新が通る。解錠は、SWC が自分で車速を見る | 初めの知らせまでは「分からない」とし、鍵を替えない。途中で止まったことには気づけない（期限がない） | `SWR036_unknown_until_first_report` | 残るリスク「動いている間に、`ecu_a`・`ecu_b` のメモリーの値」 |
| SA-030 | BswM | 誤る | 決まっていない値を「停車中」と読む | 走行中に鍵を替えうる | 決まっていない値は「分からない」にする | `SWR036_undefined_value_is_unknown` | 対策あり |
| SA-031 | BswM | 遅れる | 1周期前の知らせを使う | 走り出した直後に、鍵を替えうる | 前の周期の知らせを使うと決め、古さの上限を示した | `test_uses_motion_of_previous_tick` | 残るリスク「走り出した直後の短い間は、鍵の更新が通りうる」 |
| SA-032 | BswM | 余分に出る | 同じ知らせが、続けて来る | 最後の知らせが残るだけ | いらない | `SWR036_keeps_last_report` | 安全に影響しない |
| SA-033 | Csm・Crypto | 出ない | 暗号・復号に失敗する | 送れない・受け取れない。解錠しない。続くあいだ、解錠できない（SG-002） | 平文のまま送らない。受け手は、途中の値を消す | `SWR010_does_not_send_when_encryption_fails`・`SWR010_failed_decrypt_clears_output` | 残るリスク「部品が壊れたままだと」 |
| SA-034 | Csm・Crypto | 誤る | 認証の失敗を、成功と返す | 偽の車速・要求が通る（SG-004） | どの1ビットが変わっても断ることを、全部のビットで見る。別に作られた暗号の部品とも突き合わせる | `SWR011_every_flipped_bit_is_rejected`・`test_frame_on_bus_is_readable_only_with_key` | 対策あり |
| SA-035 | Csm・Crypto | 遅れる | 計算が長引き、周期が遅れる | 入力の期限が進まず、古い値を使う（SG-001・SG-004） | 1周期に読む数に上限がある。遅れそのものは見張っていない | `test_relocks_after_10s_in_real_time` | 残るリスク「時間は周期の数で測るので」 |
| SA-036 | Csm・Crypto | 余分に出る | 同じ番号で、2回暗号化する | 認証を破られ、車速を偽られうる（SG-004） | 番号は、使う前に保存しておく | `SWR014_sender_never_reuses_counter_after_restart`・`SWR014_does_not_send_beyond_failed_reservation` | 対策あり |
| SA-037 | NvM | 出ない | 番号を保存できない | フレームを受け取らない。続くあいだ、解錠できない（SG-002）。「停車中」のあとで走り出した車速を保存できないと、500 ms までは前の「停車中」で解錠しうる（SG-004。扱いは SA-005 と同じ） | 保存できるまで、SWC に渡さない | `SWR013_not_delivered_when_counter_cannot_be_stored`・`SWR013_failed_save_is_not_delivered` | 残るリスク「部品が壊れたままだと」 |
| SA-038 | NvM | 誤る | 保存した値が壊れる | 昔のフレームが通る。違う鍵で動く | 番号は2つの欄と検査の値で、鍵は反転した値で見つけ、起動しない。新しいほうの欄だけが壊れると、1つ前の番号に戻る | `SWR032_any_flipped_bit_is_detected`・`test_broken_counter_file_stops_start` | 残るリスク「カウンターの**新しいほうの欄**だけが」 |
| SA-039 | NvM | 遅れる | 記憶装置が遅い | 待つ間、施錠が止まる。保存が遅いままだと、解錠も鍵の更新もできない（SG-002） | 裏で保存し、周期を止めない。遅い保存では、解錠しない側に倒れる | `test_unlocks_and_relocks_with_slow_save`・`test_very_slow_save_does_not_unlock_or_stop_time` | 残るリスク「保存1回に約 90 ms 以上」 |
| SA-040 | NvM | 余分に出る | 書きかけの値が残る | 次の起動で、壊れた値を読む | 書く順番を決め、どこで止まっても、前か新しい値のどちらかになる | `SWR013_stop_at_every_step_leaves_old_or_new`・`SWR031_stop_at_every_step_leaves_one_valid_key` | 対策あり |
| SA-041 | CanIf | 出ない | CAN の口が止まる・消える | 車速も要求も届かない。解錠しない。続くあいだ、解錠できない（SG-002） | 記録し、戻ったら受信を再開する。10秒の施錠は続く | `test_reports_and_recovers_when_can_goes_down`・`test_reopens_when_can_interface_is_recreated`・`test_relocks_after_10s_while_can_is_down` | 残るリスク「部品が壊れたままだと」 |
| SA-042 | CanIf | 誤る | 違う種類のフレームを渡す。中身が化ける | 走行中の解錠（SG-004） | 種類と長さで断り、化けたものは認証で断る | `test_other_frame_kinds_are_ignored`・`test_tampering` | 対策あり |
| SA-043 | CanIf | 遅れる | 線が混み、フレームが遅れて届く | 古い車速・要求を使う（SG-004） | 問いの期限で断る。鍵の更新だけは問いを使わない（SA-028） | `test_held_speed_is_rejected_later`・`test_held_frame_is_rejected_later` | 対策あり |
| SA-044 | CanIf | 余分に出る | 大量のフレームが届く | 周期が遅れ、施錠が遅れる | 1周期に読む数を 64 個までにする | `test_relocks_after_10s_in_real_time`・`test_flood_of_garbage` | 残るリスク「大量のフレームで再施錠を遅らせる攻撃」 |
| SA-045 | EcuM・Dem・IoHwAb | 出ない | 周期の処理が止まったまま戻らない。錠への指示が、外に届かない | 錠は、最後の状態のまま動かない。解錠もできない（SG-002）。指示だけが届かないときは、ECU の中は施錠、錠は解錠のまま、という食い違いになる（残るリスク「標準出力のパイプが読まれずにいっぱいの間は」） | なし。止まったことを知らせる見張りも、錠の本当の状態の読み戻しもない | `test_relocks_while_output_is_not_read` | 残るリスク「部品が壊れたままだと」 |
| SA-046 | EcuM・Dem・IoHwAb | 誤る | ドアの「開」を「閉」と読む。施錠と解錠を、逆に出す | 開いたドアを施錠する（SG-001）。走行中に解錠する（SG-004） | 設計の誤りは、つないで動かすテストで見る。値の範囲の中の取り違えは、動いている間には気づけない | `test_does_not_lock_at_start_until_door_is_closed`・`test_key_press_unlocks_door_and_relocks_after_10s`・`test_opening_door_cancels_relock` | 残るリスク「動いている間に、`ecu_a`・`ecu_b` のメモリーの値」 |
| SA-047 | EcuM・Dem・IoHwAb | 遅れる | 周期が遅れる | 入力の期限が進まず、古い「閉」で施錠しうる（SG-001）。再開した直後に、止まる前の「停車中」と問いで解錠しうる（SG-004） | 遅れた分は、続けて動かして追いつく。止まっている間の値は見分けられない | `test_does_not_lock_after_door_input_stops_in_real_time` | 残るリスク「時間は周期の数で測るので」 |
| SA-048 | EcuM・Dem・IoHwAb | 余分に出る | 時計より多く、周期を進める | 10秒より早く施錠する。閉まったドアだけなので、SG-001 は守れる | 次の締め切りは、前の締め切りに1周期を足して決める | `test_relocks_after_10s_in_real_time` | 対策あり |
| SA-049 | Os | 出ない | Runnable（SWC の関数）を呼ばない | 施錠も解錠もしない。故障も知らせない | 設計の誤りは単体テストで見る。動いている間に呼ばれなくなっても、気づけない | `test_os.c` | 残るリスク「動いている間に、`ecu_a`・`ecu_b` のメモリーの値」 |
| SA-050 | Os | 誤る | 違う順番・違う周期で呼ぶ | 古い値で決める。10秒がずれる | 表の順に、表の周期で呼ぶ。2つの OS で、同じテストを流す | `test_os.c`・`SWR003_10s_does_not_depend_on_period` | 対策あり |
| SA-051 | Os | 遅れる | Runnable の処理が、1周期に収まらない | 周期が遅れる（SA-047 と同じ） | SWC は、待つ処理とくり返しを持たない。遅れそのものは見張っていない | `test_os_version.py` | 残るリスク「時間は周期の数で測るので」 |
| SA-052 | Os | 余分に出る | 1周期に2回呼ぶ | 10秒より早く施錠する。閉まったドアだけなので、SG-001 は守れる | 前に呼んでからの周期の数で決める | `test_os.c`・`SWR003_relocks_exactly_at_10s` | 対策あり |
| SA-053 | ECU の入口 | 出ない | 起動しない | 錠は動かない。解錠できない（SG-002） | 理由を出し、終了の番号で知らせる。機械の鍵で開けると仮定する | `test_start_failure_without_error_reader`・`test_broken_key_stops_start` | 残るリスク「部品が壊れたままだと」 |
| SA-054 | ECU の入口 | 誤る | 別の ECU の設定で動く | メッセージが合わず、解錠できない（SG-002） | 設定は、ECU ごとに分けて生成し、つないで動かして見る | `test_new_messages_are_the_expected_ones`・`test_key_press_unlocks_door_and_relocks_after_10s` | 対策あり |
| SA-055 | ECU の入口 | 遅れる | 起動に時間がかかる | 起動が終わるまで、錠は動かない | いらない | `test_does_not_lock_at_start_until_door_is_closed` | 安全に影響しない |
| SA-056 | ECU の入口 | 余分に出る | 動いている途中で、再起動する | ドアが閉まっていれば、すぐに施錠する。中に人がいると、外から助けにくい（SG-002） | 開いている・分からないドアは施錠しない。車内の人は分からない | `SWR002_does_not_lock_open_or_unknown_door_at_start` | 残るリスク「車に残された子どもに気づかず」 |

**「解錠できない」故障の扱い**：直るまで解錠できない故障は、どれも SG-002 に触れるとし、残るリスク「部品が壊れたままだと」につなぐ。もう一度の操作や、起動が終わるのを待てば直るもの（SA-001・SA-055）は、「安全に影響しない」とする。どちらも、機械の鍵で開けられるという[前提](../standard/01-architecture.md#対象の定義)を置いている。

## 1つの原因で一緒に起こる故障

2つの守りが独立に見えても、同じものに頼っていれば、1つの原因で一緒に外れる（従属故障）。きっかけの種類ごとに、共有しているものを洗い出した。種類の分け方は ISO 26262-9 の附属書 C の考え方で、本文では確かめていない。

| 番号 | きっかけ | 共有するもの | 一緒に失うもの | 起こりうるか・理由 | 対策 | テスト | 扱い |
| --- | --- | --- | --- | --- | --- | --- | --- |
| DF-001 | 共有の資源 | 1つのプロセスのメモリー | SWC の判断と、RTE の期限・範囲の確かめ | 起こりうる。部品の間に区切りがない | 書き方の決まり・メモリーの誤りを見つける道具・ファジングで、コードの誤りを減らす。動いている間の異常は防げない | `SWR015_unknown_index_is_rejected` | 残るリスク「動いている間に、`ecu_a`・`ecu_b` のメモリーの値」 |
| DF-002 | 共有の資源 | 周期の数で測る時計 | 車速の 500 ms・ドアの 200 ms・問いの 200 ms・10秒の、全部の期限 | 起こりうる。ECU が止まると、全部が一緒に止まる。SG-001 と SG-004 の両方に効く | なし。止まらない時計と比べていない | `SWR042_tick_wraparound` | 残るリスク「時間は周期の数で測るので」 |
| DF-003 | 共有の資源 | 記憶装置 | 鍵と、カウンター | 起こりうる。同じ装置に置く | 両方の欄が壊れるか、鍵が壊れれば、既定の値で動かず、起動しない。片方の欄だけなら、残った欄の値で起動する。ファイルがなければ、工場出荷とみなす（残るリスク「カウンターのファイルを**消す**と」） | `test_broken_key_stops_start`・`test_broken_counter_file_stops_start` | 残るリスク「カウンターの**新しいほうの欄**だけが」 |
| DF-004 | 共有の入力 | `ecu_a`（解錠の要求と車速の、両方を送る） | 解錠の要求と、それを止めるはずの車速 | 起こりうる。`ecu_a` が誤ると、「停車中」と「解錠」を一緒に送る | 鍵は別にしたが、同じ ECU の誤りは防げない | `test_unlock_key_cannot_make_speed` | 残るリスク「`ecu_a` への車速の入力は、確かめていない」 |
| DF-005 | 共有の入力 | 1つのドアのセンサー | 施錠してよいかの判断と、故障の知らせ | 起こりうる。「閉」のまま壊れると、どちらも働かない | なし。比べる相手がない | `SWR006_unknown_door_is_not_relocked_and_is_reported` | 残るリスク「ドアのセンサーが「閉」を送り続けたまま壊れると」 |
| DF-006 | 通信 | 1本の CAN | 解錠の要求・問い・車速 | 起こりうる。線が切れると、全部が止まる。つながるまで、外から解錠できない（SG-002） | 車速が「分からない」になり、解錠を断る。10秒の施錠は CAN に頼らない | `test_unlock_needs_speed`・`test_relocks_after_10s_while_can_is_down` | 残るリスク「部品が壊れたままだと」 |
| DF-007 | 同じ作り | `bsw/` のコードと wolfSSL（送り手と受け手の両方） | 送る側と受ける側の、暗号と再送の検知 | 起こりうる。両方が同じ誤りなら、つないでも合ってしまう | 試験の側は、別に作られた部品（Python の `cryptography`）で、フレームを作り、読む | `test_frame_on_bus_is_readable_only_with_key`・`test_attacks.py` | 対策あり |
| DF-008 | 同じ作り | 1つの設定と生成器（両方の RTE と、メッセージの表） | 両方の ECU の、値の範囲と期限 | 起こりうる。設定を誤ると、両方が同じように誤る | 期待の値をテストに直に書き、設定からは作らない | `test_new_messages_are_the_expected_ones`・`test_speed_age_window_is_500ms` | 対策あり |
| DF-009 | 同じ作り | コードとテストの書き手（どちらも AI） | コードの守りと、それを見るテスト | 起こりうる。要求を読み違えると、両方が同じように誤る | テストの一覧をオーナーが承認する。守りを外してテストが落ちることを見る | `SWR043_threshold` | 残るリスク「コードもテストも AI が書き」 |
| DF-010 | 環境 | 電源 | 2つの ECU と、保存の途中の値 | 起こりうる | 書く順番を決めて、どこで切れても正しい値が残る。起動のとき、開いたドアは施錠しない。閉まったドアは、すぐに施錠するので、中の人への助けが遅れうる（SG-002。SA-056 と同じ） | `SWR013_stop_at_every_step_leaves_old_or_new`・`test_replay_after_power_loss_during_save` | 残るリスク「車に残された子どもに気づかず」 |
| DF-011 | 環境 | 温度・電気の雑音・振動 | メモリーと計算 | 実車では起こりうる。PC の上では起こせない | なし | — | 残るリスク「動いている間に、`ecu_a`・`ecu_b` のメモリーの値」 |
| DF-012 | 思わぬ干渉 | 保存の裏の処理と、周期の処理が触る値 | 番号の保存の確かめと、フレームの受け渡し | 起こりうる。同時に触ると、保存の前に渡しうる | 一緒に触る値を1つだけにし、途中の値が見えない型を使う | `SWR024_saves_in_background_independently`・`SWR024_delivers_once_after_saved` | 対策あり |

**独立を、安全の根拠にしていない**：ASIL を2つの部品に分けて下げることも、メモリーの区切りで軽くすることもしていない。DF-001・002・004・005 で一緒に外れる守りは、2つあっても1つと数える。

## 目標ごとの判断

対策だけで守れる故障と、残るリスクになる故障を分け、目標ごとに「守れているか」を判断した。

| 目標 | 判断 | 守れない場合 |
| --- | --- | --- |
| SG-001 開いたドアを自動で施錠しない | 入力が来ない・範囲の外・遅い保存・大量のフレームでは守れる | センサーが「閉」のまま壊れる（DF-005）、期限の 200 ms の中（SA-015）、ECU が止まったあと（SA-047・DF-002）、鍵の保存で長く止まる（SA-027）、メモリーの値が化ける（SA-010）・入力を取り違える（SA-046） |
| SG-002 乗っている人が出られなくならない | **守る仕組みがない** | 車内の人が分からない（SA-056・DF-010）。範囲の外と決めた。部品が壊れたままだと、外から解錠できない（SA-009・SA-045・SA-053・DF-006 など） |
| SG-003 誤りが起きても、決まった状態になる | 保存した値・鍵・入力の誤りでは守れる | 周期が止まる（SA-045）、Runnable が呼ばれなくなる（SA-049） |
| SG-004 走行中に解錠しない | 偽・再送・古い・届かない車速では守れる | 車速の入力が、もっともらしく誤る（SA-006・DF-004）、走り出した直後の約 1.1 秒（SA-005・SA-007）、ECU が止まったあと（SA-047・DF-002）、同じ問いがくり返し出る（SA-022）、メモリーの値が化ける（SA-010。`ecu_a` の車速も） |

## 分析から分かったこと

| 分かったこと | したこと |
| --- | --- |
| メモリーの値が化ける・Runnable が呼ばれなくなることに、気づく仕組みがない（SA-010・SA-049・DF-001・DF-011） | [残るリスク](../standard/06-safety-and-security.md#残るリスク)に1行足した。実機で減らす方法も書いた |
| 解錠と、それを止める車速が、同じ `ecu_a` から来る（DF-004） | 前からある残るリスクの行につないだ。実車では、車速を別の ECU から受ける |
| 時間の守りが全部、同じ時計に頼る（DF-002） | 同上。実機では、周期の遅れを監視の回路（ウォッチドッグ）で見つける |
| CAN が切れても10秒の施錠が続くことを、見るテストがなかった（SA-041・DF-006） | `test_relocks_after_10s_while_can_is_down` を足した |
| 1回の操作が1回だけ渡ることと、決まっていない操作の値を SWC が断ることを、見るテストがなかった（SA-002・SA-004） | `SWR015_key_operation_is_delivered_once` を足し、`SWR001_other_value_is_not_sent` の値を増やした |
| 1周期に読む数の上限は、外してもテストが落ちない（SA-008） | 足していない。仮想の CAN では、上限が効く速さを作れない。残るリスクに書いてある |
| 部品が壊れたままだと、外から解錠できず、SG-002 に触れる（SA-009・SA-045 など） | 残るリスクに1行足した |
