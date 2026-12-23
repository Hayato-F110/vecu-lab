# 設定の正本と生成器

[config/system.yaml](../../config/system.yaml) が、通信・型・鍵の番号・SWC の口・周期の**ただ1つの正本**。AUTOSAR の ARXML に当たる。C のコードと試験は、ここから値を取る。

```mermaid
flowchart LR
    y["config/system.yaml<br/>ただ1つの正本"]:::warn --> s{"形の確かめ<br/>JSON Schema"}:::main
    s -->|正しい| m{"つじつまの確かめ<br/>model.py"}:::main
    s & m -->|誤り| ng["誤りを全部出して<br/>止まる"]:::ng
    m -->|正しい| a["ecu_a 用<br/>Rte.h・Rte.c・Bsw_Cfg.c"]:::ok
    m -->|正しい| b["ecu_b 用<br/>Rte.h・Rte.c・Bsw_Cfg.c"]:::ok
    classDef main fill:#d9e8f7,stroke:#1a1a1a,color:#1a1a1a
    classDef warn fill:#fde8d7,stroke:#1a1a1a,color:#1a1a1a
    classDef ok fill:#dcefe0,stroke:#1a1a1a,color:#1a1a1a
    classDef ng fill:#fbdada,stroke:#c81414,color:#1a1a1a
```

1つの値が C のコードに届くまで：

```mermaid
flowchart LR
    y["system.yaml<br/>RELOCK_TIMEOUT_MS: 10000"]:::warn -->|生成| r["Rte.h<br/>SMARTUNLOCK_RELOCK_TIMEOUT_MS"]:::ok -->|使う| c["SmartUnlock.c<br/>周期の数に<br/>直して数える"]:::main
    y -->|読む| t["テスト<br/>同じ値で確かめる"]:::warn
    classDef main fill:#d9e8f7,stroke:#1a1a1a,color:#1a1a1a
    classDef warn fill:#fde8d7,stroke:#1a1a1a,color:#1a1a1a
    classDef ok fill:#dcefe0,stroke:#1a1a1a,color:#1a1a1a
```

| 命令 | すること |
| --- | --- |
| `uv run vecugen check` | 確かめるだけ |
| `uv run vecugen generate` | `build/generated/` に C のコードを書く（読んで学ぶ用。ビルドは CMake が自分で呼ぶ） |

## 項目

| 節 | 書くこと | 生成されるもの |
| --- | --- | --- |
| `types` | 口を通る値の名前と数（0〜254。255 は「読めない値」の印） | 型と定数。RTE の値の範囲の確かめ |
| `keys` | 鍵の番号と名前。**値は書けない**（スキーマが断る） | 鍵の番号 |
| `messages` | CAN ID、data_id、鍵、送り手、受け手、信号の位置。**鍵は必須**（守りのないメッセージは書けない）。信号は1つのメッセージに1つ、メッセージは1つの ECU に 8 個まで | `Bsw_Messages` |
| `messages.*.challenge` | そのメッセージを、問いに答える形にする（SWR-020〜023）。`start`（問いを頼む）・`challenge`（問いを返す）のメッセージの名前と、`timeout_ms`（200 など。tick の倍数）。使う2つは、中身が 8 バイトで `signals: []`。受け手は1つだけ。書かなければ、カウンターだけで守る | `Bsw_Messages` の役割・組になる番号・待ち時間 |
| `messages.*.key_update` | そのメッセージで鍵を替えられるようにする（SWR-030〜035）。`target`（替える鍵の名前）と `status`（返事のメッセージの名前）。中身は 24 バイト、返事は 8 バイトで、どちらも `signals: []`。送り手は `externals` の道具、受け手は1つの ECU。`target` を使う ECU の全部に、1つずつ要る。使う鍵は、このメッセージだけのものにする（ほかで使うと断る） | `Bsw_Messages` の役割・替える鍵の番号・返事の番号 |
| `externals` | ECU ではない送り手・受け手の名前（鍵を更新する道具など）。コードは作らない | なし |
| `ecus.*.swcs.runnables` | 関数の名前と周期 | `Os_Tasks` |
| `ecus.*.swcs.params` | 調整する値（10秒など）。名前が `_MS` で終わる時間は、Runnable の周期の倍数にする | `SMARTUNLOCK_RELOCK_TIMEOUT_MS`・`SMARTUNLOCK_STEP_PERIOD_MS` のような定数 |
| `ecus.*.swcs.ports` | 口。`io`（模擬の入出力）か `signal`（CAN）のどちらかにつなぐ | `Rte_Receive_*` などの関数 |

口の種類は2つ。`event` は1回読むと消える（解錠の要求）。`state` は最後の値が残る（ドアの開閉）。

```mermaid
sequenceDiagram
    participant I as 入力
    participant R as RTE
    participant S as SWC（10 ms ごとに読む）
    rect rgba(253, 232, 215, 0.4)
        Note over I,S: event（解錠の要求）
        I->>R: UNLOCK
        S->>R: 読む
        R-->>S: UNLOCK
        S->>R: 次の周期に読む
        R-->>S: NONE（もう消えている）
    end
    rect rgba(217, 232, 247, 0.4)
        Note over I,S: state（ドアの開閉）
        I->>R: CLOSED
        S->>R: 読む
        R-->>S: CLOSED
        S->>R: 次の周期に読む
        R-->>S: CLOSED（残っている）
    end
```

- `event` の値 `NONE` は「出来事なし」で、まだ読まれていない出来事を消さない。読む前に別の出来事が来たら、最後のものだけが残る
- `state` の型に `UNKNOWN` があれば、読めない値が届いたとき `UNKNOWN` になる（前の値を信じ続けない）

## SWC を1つ足す手順

```mermaid
flowchart LR
    s1["1 要求を足す"]:::warn --> s2["2 YAML に<br/>口と周期"]:::warn --> s3["3 Rte.h を生成"]:::ok --> s4["4 テストを書く<br/>落ちる"]:::ng --> s5["5 SWC を書く<br/>通る"]:::ok
    classDef warn fill:#fde8d7,stroke:#1a1a1a,color:#1a1a1a
    classDef ok fill:#dcefe0,stroke:#1a1a1a,color:#1a1a1a
    classDef ng fill:#fbdada,stroke:#c81414,color:#1a1a1a
```

1. [02-requirements.md](02-requirements.md) に要求を足す
2. `config/system.yaml` の `swcs` に、口と Runnable を足し、`uv run vecugen check` を通す
3. `uv run vecugen generate` で作られた `Rte.h` を見て、使う関数を知る
4. `tests/unit/` に、`Rte_*` を差し替えたテストを先に書き、落ちることを確かめる
5. `ecu_x/swc/` に書く（CMake が自動で取り込む）

## 鍵の扱い

鍵は `VECU_KEY_DIR` のフォルダの `key_<ECU の名前>_<番号>.bin`（32 バイト。鍵 16 と、その全ビットを反転した 16）から読む。反転した値は、壊れたことに気づくため。名前に ECU を入れるのは、片方だけを替えられるようにするため。試験は、毎回新しい鍵を作って使い、終わると消える。リポジトリには、試験用でも鍵を入れない（見本の鍵がそのまま使われる事故を防ぐため）。

## ARXML

今は使わない。体験したくなったら、Python の OSS（`cantools`・`autosar-data` など）で読み書きする道具を `tools/` に足し、正本は YAML のままにする。
