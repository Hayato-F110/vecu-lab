# 大量のフレームへの守りを BSW に足す：設計とテストの一覧

Jira の課題：DTE-88。設計案は、オーナーの承認待ち

## 1. 直すもの

1周期に読むのは64個まで（SWR-016）という守りだけがあり、関係のない ID のフレームも読んで数える。64個の全部が暗号の計算になりうる。多すぎることの記録もない。

## 2. 設計

```mermaid
flowchart LR
    bus["CAN の線"]:::base --> filter["① 受信の入口<br/>使わない ID を捨てる<br/>（OS の受信フィルター）"]:::main
    filter --> total["② 1周期に<br/>64個まで読む<br/>（今ある守り）"]:::base
    total --> each["③ ID ごとに<br/>1周期 4個まで<br/>超えた分は、暗号の<br/>計算をせずに捨てる"]:::main
    each --> auth["④ 認証・再送<br/>（今ある守り）"]:::base
    each -.-> record["多すぎる・間隔が<br/>短すぎることを記録<br/>フレームは捨てない"]:::warn
    classDef base fill:#efefed,stroke:#1a1a1a,color:#1a1a1a
    classDef main fill:#d9e8f7,stroke:#1a1a1a,color:#1a1a1a
    classDef warn fill:#fde8d7,stroke:#1a1a1a,color:#1a1a1a
```

車載の部品で言うと、①は CAN コントローラーの受信フィルター、③は通信の部品の受信の上限に当たる。

| 番号 | 決めること | 案 | 採らないと起きること |
| --- | --- | --- | --- |
| D1 | 使わない ID | SocketCAN の `CAN_RAW_FILTER` に、その ECU が受け取る ID だけを渡す。ID は、設定から作った表（`Bsw_Messages`）から取る。標準の ID だけを通す | 関係のない ID が、64個の枠を使う |
| D2 | 口を開き直したとき | フィルターも、開くたびに設定する。設定できなければ、開けなかったことにする | 開き直したあと、守りが消える |
| D3 | 二重の確かめ | 今ある `SecPdu` の ID の確かめは残す | フィルターの設定の誤りに気づけない |
| D4 | ID ごとの上限 | 設定に `max_per_tick`（書かなければ 4）。正規の送り手は、どの ID も 1周期に1個まで。通信や周期の遅れで固まって届く分を見て、4倍にする | 1つの ID だけで、64回の暗号の計算をさせられる |
| D5 | 超えた分 | 数えて捨てる。暗号・カウンター・問いには触らない | — |
| D6 | 多すぎることの記録 | ID ごとに、上限を超えた最初の1回だけ `FRAME_FLOOD` を記録する。1秒の間、超えなければ、記録できる状態に戻す | 攻撃の間、記録の行があふれる |
| D7 | 間隔が短すぎること | 周期の決まった3つ（車速）だけ、設定の `min_interval_ms: 100`（周期の半分）より短ければ `FRAME_TOO_SOON` を、D6 と同じ数え方で記録する。**フレームは捨てない** | 偽のフレームを先に流されると、本物が捨てられる |
| D8 | 読む個数の上限 | 64個のまま | — |

AP-031（線を埋める）は、①③でも防げない。1つの ID を大量に流されると、同じ ID の本物が上限で捨てられる。錠が開く側には倒れない。

### 直す要求と文書

SWR-016・新しい要求（3つ）、`config/system.yaml`・スキーマ・`04-config-and-generator.md`、TS-004・TS-013 の道筋と値、安全分析（CanIf の行）、残るリスク、`timing.md`。

## 3. 完了条件とテストの対応

| 完了条件 | テスト |
| --- | --- |
| 1. 使わない ID を入口で捨てる | 結合 `test_unused_ids_do_not_use_the_budget`（関係のない ID を 64個の前に流しても、同じ周期に正規の要求が通る。今は通らないので落ちる）、`test_filter_survives_reopen`、`tests/gen`（ID の表） |
| 2. ID ごとの上限。暗号の計算をせずに捨てる | 単体 `SWR016_drops_over_limit_before_crypto`（4個は計算し、5個目はしない。計算の回数を数える）、次の周期に枠が戻る |
| 3. 多すぎること・短すぎることを記録し、続く間はくり返さない | 単体 `SWR016_flood_is_recorded_once`・`SWR016_too_soon_is_recorded_once`（999・1000 ms の境目） |
| 4. 間隔が短いだけでは捨てない | 結合 `test_early_fake_does_not_block_real_speed` |
| 5. 10 ms に間に合うかを測る | `tests/timing` に、全部の ID を上限まで流す場面を足し、値を `timing.md` に書く |
| 6. 攻撃のテスト。最後に正規の入力が通る | 攻撃 `test_flood_of_each_id`（ID ごとに 64個。10秒の施錠が遅れない。最後に正規の解錠） |
| 7. 文書 | `tests/docs` |

| 外し方 | 落ちるはずのテスト |
| --- | --- |
| フィルターを設定しない | `test_unused_ids_do_not_use_the_budget` |
| 開き直したときに設定しない | `test_filter_survives_reopen` |
| 上限を見ない／認証のあとで数える | `SWR016_drops_over_limit_before_crypto` |
| 短すぎるフレームを捨てる | `test_early_fake_does_not_block_real_speed` |
| 記録を毎回出す | `SWR016_flood_is_recorded_once` |

## 4. 確かめてから始めること・決めること

- `CAN_RAW_FILTER` の、標準の ID だけを通す書き方と、フィルターで捨てたフレームが受信の待ち行列を使わないことを、Linux の公式の文書で確かめる（まだ確かめていない）
- **故障の知らせ方**：BSW が記録する出来事（`event` の行）にする。DTE-85 の故障（`FaultState` を出力する形）とは違う形になる。おすすめ：出来事。理由：SWC は CAN を知らない決まりなので、SWC から知らせられない
- 上限の 4 は、仮の値。ECU が止まって追い付くとき（DTE-96）に、正規のフレームが何個固まるかを測って決める
