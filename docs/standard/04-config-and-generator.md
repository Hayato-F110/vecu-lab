# 設定の正本と生成器

[config/system.yaml](../../config/system.yaml) が、通信・型・鍵の番号・SWC の口・周期の**ただ1つの正本**。AUTOSAR の ARXML に当たる。C のコードは、ここから値を取る。試験がここから取るのは、フレームを組み立てる値（CAN ID・鍵の番号など）と、周期の数を秒に直す `tick_ms`。確かめる値（10秒など）は、要求から別に書く。

```mermaid
flowchart LR
    y["config/system.yaml<br/>ただ1つの正本"]:::warn --> s{"形の確かめ<br/>JSON Schema"}:::main
    s -->|正しい| m{"つじつまの確かめ<br/>model.py"}:::main
    s & m -->|誤り| ng["誤りを全部出して<br/>止まる"]:::ng
    m -->|正しい| a["ecu_a 用<br/>Rte.h・Rte.c・Rte_Valid.h・<br/>Rte_Valid.c・Bsw_Cfg.c"]:::ok
    m -->|正しい| b["ecu_b 用<br/>Rte.h・Rte.c・Rte_Valid.h・<br/>Rte_Valid.c・Bsw_Cfg.c"]:::ok
    classDef main fill:#d9e8f7,stroke:#1a1a1a,color:#1a1a1a
    classDef warn fill:#fde8d7,stroke:#1a1a1a,color:#1a1a1a
    classDef ok fill:#dcefe0,stroke:#1a1a1a,color:#1a1a1a
    classDef ng fill:#fbdada,stroke:#c81414,color:#1a1a1a
```

1つの値が C のコードに届くまで：

```mermaid
flowchart LR
    y["system.yaml<br/>RELOCK_TIMEOUT_MS: 10000"]:::warn -->|生成| r["Rte.h<br/>SMARTUNLOCK_STEP_RELOCK_TIMEOUT_COUNT<br/>1000（10 ms ごとに呼ぶ回数）"]:::ok -->|使う| c["SmartUnlock.c<br/>呼ばれた回数を<br/>数える"]:::main
    c -->|動きを見る| t["テスト<br/>要求の10秒を別に書き、<br/>設定の写し間違いも見つける"]:::warn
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
| `schema_version` | 設定の形の版。今は 1 だけ | なし |
| `tick_ms` | OS の基本の周期（1〜66 ミリ秒）。ほかの時間は、この倍数にする。上限は、カウンターの保存を待つ 200 ms の3分の1。車速と同じ周期に届いた鍵の更新は2周期待つので、これより長いと、正しい更新を「保存が遅すぎた」（`NVM_LATE`）として捨ててしまう。101 ミリ秒からは、どのフレームも捨てる | `RTE_TICK_MS` |
| `types.*.base` | 値の大きさ。今は `uint8`（1バイト）だけ | なし |
| `types` | 口を通る値の名前と数（0〜254。255 は「読めない値」の印） | 型と定数。RTE の値の範囲の確かめ |
| `types.*.range` | 値を1つずつ並べる代わりに、数の範囲を `min`・`max` で書く（車速の 0〜250 など）。`values` に書いた名前つきの値（`UNKNOWN: 254` など）は、範囲の外に置く。255 は使えない | RTE の値の範囲の確かめ |
| `keys` | 鍵の番号と名前。**値は書けない**（スキーマが断る） | 鍵の番号 |
| `messages` | CAN ID、data_id、鍵、送り手、受け手、中身の長さ（`payload_bytes`。8・24・40 バイトのどれか）、信号の位置。**鍵は必須**（守りのないメッセージは書けない）。信号は1つのメッセージに1つ、メッセージは1つの ECU に 1〜8 個 | `Bsw_Messages` |
| `messages.*.challenge` | そのメッセージを、問いに答える形にする（SWR-020〜023）。`start`（問いを頼む）・`challenge`（問いを返す）のメッセージの名前と、`timeout_ms`（200 など。tick の倍数）。使う2つは、中身が 8 バイトで `signals: []`。受け手は1つだけ。書かなければ、カウンターだけで守る | `Bsw_Messages` の役割・組になる番号・待ち時間 |
| `messages.*.key_update` | そのメッセージで鍵を替えられるようにする（SWR-030〜035）。`target`（替える鍵の名前）と `status`（返事のメッセージの名前）。中身は 24 バイト、返事は 8 バイトで、どちらも `signals: []`。送り手は `externals` の道具、受け手は1つの ECU。`target` を使う ECU の全部に、1つずつ要る。使う鍵は、このメッセージだけのものにする（ほかで使うと断る） | `Bsw_Messages` の役割・替える鍵の番号・返事の番号 |
| `externals` | ECU ではない送り手・受け手の名前（鍵を更新する道具など）。コードは作らない | なし |
| `ecus.*.swcs.runnables` | 関数の名前と周期（60000 ミリ秒まで）。Runnable は1つの ECU に合わせて 8 個まで（超えると、生成の前に断る） | `Os_Tasks` |
| `ecus.*.swcs.params` | 調整する値（10秒など）。名前が `_MS` で終わる時間は、Runnable の周期の倍数にする。1つの Runnable だけで数える時間には、`runnable` にその名前を書く | 時間は、その長さに Runnable を呼ぶ回数（`SMARTUNLOCK_STEP_RELOCK_TIMEOUT_COUNT` など）。ほかの値は、そのままの定数 |
| `ecus.*.swcs.ports` | 口。`io`（模擬の入出力）・`signal`（CAN）・`mode`（BSW への知らせ）のどれか1つにつなぐ。`io` の口は、1つの ECU に1つ以上、受ける口は9つまで。受ける・送るを合わせて255まで。大文字にすると定数の名前が重なる io・信号・型の値・期限のある口は断る | `Rte_Receive_*` などの関数 |
| `ecus.*.swcs.ports.initial` | `state` を受ける口の、はじめの値。まだ何も届いていないときに読むと、これが返る。必ず書く | RTE の変数のはじめの値 |
| `ecus.*.swcs.ports.max_age_ms` | CAN か模擬の入力（`io`）から受け取る `state` の口だけに書ける。最後に受け取ってからこの時間がたったら、値を `UNKNOWN` に替える。型に `UNKNOWN` が要る。SWC の Runnable のうち、**いちばん短い周期**の倍数で、それより長くする（同じ長さだと、模擬の入力の値は、最初に読むときにもう古い）。長いほうの周期で読む Runnable では、読むたびに期限が切れていることがある（安全な側の「分からない」）。**口は毎周期読む**（読んだときに時間を見て替えるため。読まない間に時計が一周すると、古い値が使われる） | `Rte_Read_*` の中の時間の確かめ |
| `ecus.*.swcs.ports.report_lost` | `max_age_ms` を書いた口だけに書ける（値は `true` だけ）。届かないことを、値と別に、読む関数の戻り値で返す：期限まで届かない＝`RTE_E_MAX_AGE_EXCEEDED`、起動してから一度も届いていない＝`RTE_E_NEVER_RECEIVED`（名前と番号は AUTOSAR の RTE と同じ）。ECU が止まって飛ばした周期は、この期限には数えない（値の期限 `max_age_ms` には数える）。相手が「分からない」と送ってきたときと見分け、故障を知らせるために使う | `Rte_Read_*` の戻り値、`Rte_OnMessageArrived` |
| `ecus.*.swcs.ports.keep_last` | `io` に出す口だけに書ける（値は `false` だけ）。標準出力が詰まって書けなかった値を、覚えずに捨てる。書かなければ、最後の値を覚えて、あとで出し直す。錠への指示のように、遅れて出ると危ない値に使う。届いたかは、SWC が別の入力（錠の状態）で確かめる（SWR-053） | `Bsw_IoKeepsLast` |
| `ecus.*.swcs.ports.mode` | `vehicle_motion` だけ。SWC が車の状態を BSW に知らせる口（SWR-036）。`state` の出力の口に書く。型の値は `UNKNOWN: 0`・`MOVING: 1`・`STOPPED: 2` だけ（BSW の `BSWM_MOTION_*` と同じ）。鍵の更新を受ける ECU に、ちょうど1つ要る | `BswM_SetVehicleMotion` を呼ぶ `Rte_Write_*` |

名前（型・Runnable・口・io・信号など）は、C の名前になる。次の名前は、理由を付けて断る。

| 断る名前 | 例 |
| --- | --- |
| C の言葉（予約語、`bool`・`NULL`、標準の型） | Runnable が `int`、型が `uint16`（生成すると `uint16_t` になる） |
| BSW の名前（`bsw/include/` のヘッダーが決める関数・型・定数） | Runnable が `Os_Start`、型 `E` の値が `OK`（生成すると `E_OK` になる） |
| 大文字と小文字だけが違う名前の組（型・Runnable・口。C の決まり49） | 2つの Runnable が `Step` と `step`。Runnable が `Value`（生成した関数の引数 `value` と紛らわしい） |
| 末尾に改行のある名前 | `io: "door_state\n"` |

C の言葉と BSW の名前の一覧は、`tools/vecugen/reserved.py` にある。BSW のヘッダーに名前を足したら、ここにも足す（忘れると、テストが落ちる）。標準ライブラリの関数と定数（`printf`・`UINT8_MAX` など）との重なりは見ない。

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
        R-->>S: E_NO_DATA（もう消えている。値は変えない）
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
- `state` の値は、届かなくなっても残り続ける。古い値で害が出る口には `max_age_ms` を書く
- `io` に出す値は、書けないと、あとで出し直される。遅れて出ると害がある指示には `keep_last: false` を書き、届いたかを確かめる入力も一緒に足す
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

## 信号を1つ足す手順

ECU の間で値を1つ送るときの手順。例は車速。**BSW は直さない**。直したくなったら、設計を見直す合図。

1. [02-requirements.md](02-requirements.md) に、値の範囲・送る周期・**届かない・古い・範囲外のときの動き**を書く。[06-safety-and-security.md](06-safety-and-security.md) に、偽る・止める・遅らせる脅威を書く
2. `types` に型を足す。届かないことがある値には、必ず `UNKNOWN` を入れ、最初の値（`initial`）も `UNKNOWN` にする
3. `messages` にメッセージを足す。古い値で害が出るなら `challenge` を付け、合図と問いのメッセージも足す（合わせて3つ）。1つの ECU のメッセージは8個まで
4. 送り手の SWC に、`signal` につなぐ出力の口を足す。受け手の口には `max_age_ms` を書く。送る周期の2倍より長くすると、1回届かなくても続けられる
5. `uv run vecugen check` を通し、`uv run vecugen generate` で作られた `Rte.h` を見る
6. テストを先に書く。攻撃（再送・止めておく・改ざん・なりすまし・長さ違い・ほかのメッセージとの取り違え）、期限の境目、範囲の境目。今ある結合テストに、新しい値が要らないかも見る（車速がないと、どの解錠も断られる）
7. SWC を書く。でたらめな入力の試験（`tests/fuzz/fuzz_judge.c`・`fuzz_deliver.c`・`fuzz_check.c`）の答え合わせに、新しい値の範囲を足す。`tests/mutation/mutants.py` に、守りの外し方を足す
8. 残るリスクを 06 に書く

## 鍵の扱い

鍵は `VECU_KEY_DIR` のフォルダの `key_<ECU の名前>_<番号>.bin`（32 バイト。鍵 16 と、その全ビットを反転した 16）から読む。反転した値は、壊れたことに気づくため。名前に ECU を入れるのは、片方だけを替えられるようにするため。試験は、毎回新しい鍵を作って使い、終わると消える。リポジトリには、試験用でも鍵を入れない（見本の鍵がそのまま使われる事故を防ぐため）。

## ARXML

今は使わない。体験したくなったら、Python の OSS（`cantools`・`autosar-data` など）で読み書きする道具を `tools/` に足し、正本は YAML のままにする。
