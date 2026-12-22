# 要求とテストの対応

ID の付け方は [05-process.md](05-process.md)。テストの列は、`tests/` の下のテストの名前（または、名前の先頭）。

## システムの要求（SYS）

| ID | 要求 | テスト |
| --- | --- | --- |
| SYS-001 | キーの操作で、ドアを解錠する | `test_key_press_unlocks_door_and_relocks_after_10s` |
| SYS-002 | 解錠から10秒以内にドアが開かなければ、施錠する | 同上、`test_relocks_after_10s_in_real_time` |
| SYS-003 | 10秒以内にドアが開いたら、自動では施錠しない | `test_opening_door_cancels_relock` |
| SYS-004 | ドアの開閉が分からないときは、起動のときも含めて自動では施錠せず、故障を出す | `test_invalid_door_value_becomes_unknown`、`test_does_not_lock_at_start_until_door_is_closed` |
| SYS-005 | 解錠の要求は、CAN の上で暗号化し、正規のものだけを受け入れる | `test_frame_on_bus_is_readable_only_with_key`、`test_attacks.py` の全部 |

## ソフトウェアの要求：SWC（SWR-001〜）

| ID | 要求 | 上位 | テスト |
| --- | --- | --- | --- |
| SWR-001 | `KeyReceiver` は、キーの操作1回につき、解錠の要求を1回送る。同じ周期に「要求なし」が続いても、操作を失わない | SYS-001 | `test_key_press_unlocks_door_and_relocks_after_10s`、`test_key_input_is_not_erased_by_following_none` |
| SWR-002 | `SmartUnlock` は、起動のあとドアが閉まっていると分かったら施錠する。開いている・分からない間は、錠を動かさずに待つ。解錠の要求には、どの状態でも解錠する | SYS-001・SYS-004 | `SWR002_*`、`test_does_not_lock_at_start_until_door_is_closed`、`test_request_is_not_erased_by_following_none` |
| SWR-003 | 解錠から 10.00 秒の周期で、ドアが閉まっていれば施錠する。Runnable の周期を変えても、10秒は変わらない | SYS-002 | `SWR003_*` |
| SWR-004 | 待っている間にドアが開いたら、タイマーを止め、解錠のままにする。10秒ちょうどに開いたときも同じ。閉めても施錠しない | SYS-003 | `SWR004_*` |
| SWR-005 | 解錠中に正当な要求が来たら、10秒を最初から数える | SYS-002 | `SWR005_*` |
| SWR-006 | ドアの開閉が分からない間は故障を出す。10秒の時点で分からなければ、施錠しない | SYS-004 | `SWR006_*` |

### 状態の表（SmartUnlock）

| 今の状態 | 起きたこと | 次の状態 | 出力 |
| --- | --- | --- | --- |
| 起動 | ドアが閉 | 施錠 | 施錠 |
| 起動 | ドアが開・不明 | 起動 | — |
| どの状態でも | 解錠の要求（ドアが閉・不明） | 待ち（0秒から） | 解錠 |
| どの状態でも | 解錠の要求（ドアが開） | 解錠のまま | 解錠 |
| 待ち | ドアが開 | 解錠のまま | — |
| 待ち | 10秒、ドアが閉 | 施錠 | 施錠 |
| 待ち | 10秒、ドアが不明 | 解錠のまま | — |

同じ周期に重なったときの優先：解錠の要求 → ドアが開 → 10秒。

## ソフトウェアの要求：通信の守り（SWR-010〜）

| ID | 要求 | 上位 | テスト |
| --- | --- | --- | --- |
| SWR-010 | 要求を AES-128-GCM で暗号化し、認証に通ったものだけを RTE へ渡す | SYS-005 | `SWR010_*`、`test_spoofing_without_key`、`test_plaintext_command` |
| SWR-011 | フレームのどの1ビットが変わっても断る | SYS-005 | `SWR011_*`、`test_tampering` |
| SWR-012 | 最後に受け入れたカウンター以下のフレームを断る。断ったときは、錠とタイマーを変えない。認証に通る前に断ったときは、カウンターも変えない（認証に通ったあとに値の範囲で断ったときは、カウンターだけ進める） | SYS-005 | `SWR012_*`、`test_replay*` |
| SWR-013 | 受け入れたカウンターを保存し、再起動のあとも SWR-012 を守る。保存できない・壊れている・保存先のフォルダがないときは受け入れない | SYS-005 | `SWR013_*`、`test_replay_after_ecu_restart`、`test_broken_counter_file_stops_start`、`test_missing_nvm_folder_stops_start` |
| SWR-014 | 送り手は、同じ鍵で同じカウンターを二度と使わない（再起動・書き込みの失敗・使い切り・保存先を別の ECU と分け合う場合を含む） | SYS-005 | `SWR014_*`、`test_sender_restart_does_not_reuse_counter`、`test_ecus_sharing_nvm_folder_keep_separate_counters` |
| SWR-015 | 長さ・CAN ID・値の範囲が決まりと違うものを断る | SYS-005 | `SWR015_*`、`test_frame_for_other_message`、`test_other_frame_kinds_are_ignored`、`test_authenticated_but_undefined_value` |
| SWR-016 | 1周期に読むフレームを 64 個までにし、大量のフレームで SWC を止めない | SYS-005 | `test_flood_of_garbage` |
| SWR-017 | 鍵がない・長さが違うときは起動しない | SYS-005 | `test_missing_or_wrong_size_key_stops_start` |
| SWR-018 | 断った理由を、出来事として記録する | SYS-005 | `test_attacks.py`（各テストの `events`） |
| SWR-019 | CAN の口が止まった・消えたら、続く間に1回だけ記録し、戻ったら受信を再開する | SYS-001 | `test_reports_and_recovers_when_can_goes_down`、`test_reopens_when_can_interface_is_recreated` |

### フレームの形（UnlockCmd、CAN ID 0x120、32 バイト）

| 位置 | 長さ | 中身 |
| --- | --- | --- |
| 0 | 8 | カウンター（ビッグエンディアン、1 から） |
| 8 | 8 | 暗号文（中身の 0 バイト目が要求。1 = 解錠、残りは 0） |
| 16 | 16 | 認証タグ |

- nonce（12 バイト）＝ data_id（2）‖ 0（2）‖ カウンター（8）
- 暗号化しないが認証するデータ（6 バイト）＝ CAN ID（4）‖ data_id（2）。どれもビッグエンディアン
