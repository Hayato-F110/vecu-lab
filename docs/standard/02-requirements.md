# 要求とテストの対応

ID の付け方は [05-process.md](05-process.md)。テストの列は、`tests/` の下のテストの名前（または、名前の先頭）。

## 要求のつながり

大きなつながりだけの図。1つずつの対応は、下の表を見る。

```mermaid
flowchart LR
    y1["SYS-001<br/>キーで解錠"]:::warn --> w1["SWR-001・002<br/>SWR-019"]:::main
    y2["SYS-002<br/>10秒で施錠"]:::warn --> w2["SWR-003・005"]:::main
    y3["SYS-003<br/>開いたら<br/>施錠しない"]:::warn --> w3["SWR-004"]:::main
    y4["SYS-004<br/>不明なら<br/>施錠しない"]:::warn --> w4["SWR-002・006"]:::main
    y5["SYS-005<br/>正規の要求だけ"]:::warn --> w5["SWR-010〜018"]:::main
    w1 & w2 & w3 & w4 --> t1["tests/unit/<br/>test_smart_unlock.c ほか"]:::ok
    w5 --> t2["tests/unit/ と<br/>test_attacks.py"]:::ok
    w1 & w2 & w3 & w4 --> t3["tests/integration/"]:::ok
    classDef main fill:#d9e8f7,stroke:#1a1a1a,color:#1a1a1a
    classDef warn fill:#fde8d7,stroke:#1a1a1a,color:#1a1a1a
    classDef ok fill:#dcefe0,stroke:#1a1a1a,color:#1a1a1a
```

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

### 状態の図と表（SmartUnlock）

図の「解錠の要求」は、ドアが閉・不明のとき（開のときは「解錠のまま」になる）。待ちの間にもう一度要求が来たら、10秒を0から数え直す。図は大事な矢印だけなので、食い違うときは表を正とする。

```mermaid
stateDiagram-v2
    state "起動（待つ）" as Init
    state "施錠" as Locked
    state "待ち（10秒を数える）" as Wait
    state "解錠のまま" as Hold
    [*] --> Init
    Init --> Locked: ドアが閉
    Init --> Wait: 解錠の要求
    Locked --> Wait: 解錠の要求
    Wait --> Wait: 解錠の要求（0秒から）
    Wait --> Locked: 10秒、ドアが閉
    Wait --> Hold: ドアが開
    Wait --> Hold: 10秒、ドアが不明
    Hold --> Wait: 解錠の要求
```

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

受け手は、次の順に確かめる。カウンターを進めるのは、認証と保存のあと。

```mermaid
flowchart TB
    f["届いたフレーム"] --> g1["① 長さ：32 バイトか"]:::main -->|合う| g2["② 新しさ：前より大きいか<br/>（比べるだけ）"]:::main
    g2 -->|新しい| g3["③ 認証：タグが合うか"]:::main -->|通る| g4["④ 保存：保存できたか"]:::main
    g4 -->|できた| c["カウンターを進める"]:::ok --> g5["⑤ 値の範囲：決めた値か"]:::warn -->|正しい| swc["SWC へ渡す"]:::ok
    g1 & g2 & g3 & g4 -->|断る| n1["何も変えず<br/>理由を記録"]:::ng
    g5 -->|断る| n2["錠とタイマーは変えず<br/>理由を記録<br/>（カウンターは進んでいる）"]:::ng
    classDef main fill:#d9e8f7,stroke:#1a1a1a,color:#1a1a1a
    classDef warn fill:#fde8d7,stroke:#1a1a1a,color:#1a1a1a
    classDef ok fill:#dcefe0,stroke:#1a1a1a,color:#1a1a1a
    classDef ng fill:#fbdada,stroke:#c81414,color:#1a1a1a
```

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

![32 バイトのフレーム。カウンター8、暗号文8、認証タグ16 の順。CAN ID と番号（data_id）、カウンター、暗号文を同じ鍵で計算して、認証タグを作る](../images/secured-frame.png)

| 位置 | 長さ | 中身 |
| --- | --- | --- |
| 0 | 8 | カウンター（ビッグエンディアン、1 から） |
| 8 | 8 | 暗号文（中身の 0 バイト目が要求。1 = 解錠、残りは 0） |
| 16 | 16 | 認証タグ |

- nonce（12 バイト）＝ data_id（2）‖ 0（2）‖ カウンター（8）
- 暗号化しないが認証するデータ（6 バイト）＝ CAN ID（4）‖ data_id（2）。どれもビッグエンディアン
