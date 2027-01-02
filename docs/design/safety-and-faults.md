# 安全と故障の設計判断

目次は [design-decisions.md](../design-decisions.md)。

## SWR-002・SWR-006 閉と分かったドアだけを施錠する

```mermaid
flowchart LR
    t["起動した／<br/>10秒たった"]:::main --> d{"ドアは？"}
    d -->|閉| l["施錠する"]:::ok
    d -->|開| k["錠を動かさない"]:::ng
    d -->|不明| f["錠を動かさない<br/>故障を出す"]:::ng
    classDef ok fill:#dcefe0,stroke:#1a1a1a,color:#1a1a1a
    classDef ng fill:#fbdada,stroke:#c81414,color:#1a1a1a
    classDef main fill:#d9e8f7,stroke:#1a1a1a,color:#1a1a1a
```

**判断**：自動で施錠するのは、解錠から10秒たち、ドアが「閉」と分かったときだけ。「開」と「分からない」では錠を動かさない。起動しただけでは、「閉」でも動かさない（DTE-99 で変えた。前は、起動して「閉」と分かると施錠していた）。

コードは [SmartUnlock.c](../../ecu_b/swc/SmartUnlock.c)。

```c
STATE_HOLD = 0,
STATE_LOCKED, /* 施錠 */
```

```c
if (door == DOORSTATE_CLOSED)
{
    LockCheck_Order(LOCKCOMMAND_LOCK);
    Current = STATE_LOCKED;
```

**採らなかったら**：

- 起動で施錠すると：降りたあとに ECU が再起動しただけで、車内に残った子どもや、事故のあとの人を、外から助けられなくなりうる（SG-002）。ドアが開いている間なら、錠が閉まった状態で動き、鍵を車内に残したまま閉め出されることもある
- 10秒を数えている途中だったかを保存して、起動のあとに数え直すと：盗難は減るが、ドアが開いた印を保存する前に電源が切れると、閉じ込める。保存の故障も増える
- 「開でなければ施錠」と書くと：ドアのセンサーの線が切れて「分からない」になったとき、開いているドアを施錠する。条件を「閉と分かった」にすると、知らない値が増えても安全な側に倒れる

**代わりに受け入れたこと**：センサーが故障している間は、自動の再ロックが働かず、解錠のまま残る。10秒の間に再起動したときも、解錠のまま残る。だから、故障のときは黙って止まらず、`DoorFault` で故障を出す。

**落ちるテスト**：`test_start_never_moves_lock`・`test_restart_after_exit_does_not_lock`（起動のとき）、`test_invalid_door_value_becomes_unknown`（読めない値を「分からない」として扱う）。10秒たったときの「分からない」は、単体テスト [test_smart_unlock.c](../../tests/unit/test_smart_unlock.c) の `SWR006_unknown_door_is_not_relocked_and_is_reported` が見る。

**車載でいうと**：センサーの値に「無効」を持たせ、無効のときは安全な側の動きに切り替えるのと同じ。

**ISO/SAE 21434 との対応**：TARA の影響の評価では、財産（盗難）より安全（けが・閉じ込め）を重く見た場面に当たる。

## SWR-013 壊れた値では起動しない

**判断**：保存したカウンターが壊れている（2つの欄の両方）、または置き場所のフォルダがなければ、起動しない。カウンターのファイルだけがないときは、工場出荷の状態とみなして 0 から始める。

コードは [SecPdu.c](../../bsw/secpdu/SecPdu.c)・[NvM.c](../../bsw/platform/NvM.c)・[NvM_File.c](../../bsw/platform/NvM_File.c)。

```c
read = NvM_ReadCounter(message->dataId, &stored);
SecPduHeld_SetCounter(messageIndex, stored);
if (read == E_NOT_OK)
{
    /* 壊れた値で動くと、再送を受け入れたり nonce を使い回したりする。動かさない */
    Dem_Report(DEM_NVM_COUNTER_INVALID, message->name);
}
else
{
    result = SaveFirst(messageIndex, read, stored);
}
```

**採らなかったら**：読めないときに 0 から始めると、攻撃者は保存した値を壊すだけで、昔に録った解錠のフレームを全部使えるようになる。「故障のときの便利な既定の値」が、そのまま攻撃の入口になる。

**残るリスク**：カウンターのファイルだけを消されると、工場出荷の状態と区別できず、0 から始まる（[06-safety-and-security.md](../standard/06-safety-and-security.md) の「残るリスク」）。

**落ちるテスト**：`test_broken_counter_file_stops_start`、`test_missing_nvm_folder_stops_start`。鍵については `test_broken_key_stops_start`。

**車載でいうと**：NvM のブロックの CRC が合わないとき、守りに関わる値だけは ROM の既定の値で補わない。

## SWR-007 ドアの入力が止まったら「分からない」とみなす

**判断**：ドアの開閉の値に、200 ms の使用期限を付ける。期限までに新しい値が届かなければ「分からない」とし、自動で施錠しない。

期限は [system.yaml](../../config/system.yaml) に書く。

```yaml
# 要求 SWR-007：センサーは 50 ms ごとに送る。2回続けて抜けても使い、200 ms 届かなければ UNKNOWN になる
- { name: DoorInput, direction: in, kind: state, type: DoorState, io: door_state, initial: UNKNOWN, max_age_ms: 200 }
```

コードは、この設定から生成する。ひな形は [Rte.c.j2](../../tools/vecugen/templates/Rte.c.j2)。`{{ }}` の所に、設定の名前と値が入る。ドアでは、最後の行が `DOORSTATE_UNKNOWN` になる。

```jinja
age = now - ReceivedTick_{{ p.id }};
if (age >= {{ p.max_age_macro }})
{
    /* 古い値を信じ続けない。書き換えておくので、時計が一周しても生き返らない */
    Buffer_{{ p.id }} = {{ p.type | upper }}_{{ p.initial }};
}
```

**採らなかったら**：ドアが閉まっているときにセンサーの線が切れると、ECU は最後に届いた「閉」を信じ続ける。そのあとドアが開いても気づかず、解錠から10秒で、開いたドアを施錠する。「範囲外の値は分からないとする」だけでは防げない。値が届かないので、範囲を見る処理が動かないため。

**代わりに受け入れたこと**：

- 解錠のあとに入力が止まると、施錠されないまま残る。`DoorFault` で故障を出し、手で施錠してもらう
- 入力が止まってから 200 ms の間は、最後の値を使う。期限を短くすると、送信が1〜2回抜けただけで故障になる

**落ちるテスト**：`test_does_not_lock_after_door_input_stops`、`SWR007_door_expires_exactly_at_max_age`、`SWR007_expired_door_never_revives`（時計が一周しても、古い値が戻らない）。

**車載でいうと**：受信の期限の監視（AUTOSAR の COM の deadline monitoring）で、途絶したら信号を無効の値に替えるのと同じ。

**規格との対応**：ISO 26262 の「故障に気づいて、決めた時間のうちに安全な側へ移る」に当たる。セキュリティでは、車速の期限（DD-009）と同じ考え方。

## SWR-044 出力が読まれなくても、ECU を止めない

**判断**：標準出力の読み手がいない、または読まれずにいっぱいのときは、待たずにその行を捨てる。施錠と CAN の処理を優先する。出力の値だけは、最後の値を覚えて、書けるようになったら出し直す。**錠への指示は覚えずに捨て、SWC が、錠の状態と今のドア・車速で決め直す**（SWR-053）。

コードは [EcuM_Output.c](../../bsw/platform/EcuM_Output.c) と [EcuM.c](../../bsw/platform/EcuM.c)。

```c
advanced = WriteOnce(sent, end);
sent += advanced;
if (advanced == NO_LETTERS)
{
    end = 0U; /* 書けない残りは捨てる。待つと、施錠と CAN の処理が止まる */
    ok = FALSE;
}
```

```c
/* 出力の読み手がいなくなっても、終わらずに動き続ける（SWR-044）。起動の失敗の理由を書く前に設定する。
 * 書き込みは失敗を返すだけになる。SIGPIPE に対しては失敗しないので、結果を見ない */
(void)signal(SIGPIPE, SIG_IGN);
```

**採らなかったら**：起きることが2つある。

- 読み手がいなくなったとき：Linux は、読み手のいないパイプに書いたプログラムを終わらせる。ログを読む側が落ちただけで ECU も終わり、解錠したドアが施錠されない
- 読まれずにたまったとき：書き出しの関数が、空きができるまで戻らない。認証に通らないフレームを大量に流すと、断った記録の行でパイプがいっぱいになる。攻撃者は、鍵を持たずに10秒の施錠を遅らせられる

出し直しを採らなかったら：いっぱいの間に来た施錠の指示が失われる。ECU の中は施錠、錠の模擬は解錠のまま、次の操作まで食い違う。

錠への指示も BSW が覚えて出し直すと（前の作り）：詰まっている間にドアが開いても、古い「施錠」がそのまま出る。BSW はドアも車速も知らないので、出してよいかを判断できない。判断は、両方を知る SWC がする。

```c
else if (Tries < limit)
{
    Try();
}
```

`limit` は3回。3回で施錠できなかったあとは、10秒ごとに2回。1回だけにすると、出力がいっぱいの間は、その1回が毎回捨てられ、いつまでも施錠できない。捨てたあとの 500 ms は場所を空けておくので、300 ms あとの2回目は書ける。

この前に、待つ間にドアが1周期でも「閉」でなければ、出し直さずにやめる（[LockCheck.c](../../ecu_b/swc/LockCheck.c) の `RetryLock`）。

**代わりに受け入れたこと**：記録の行は失われる。出力の値は、途中の値と、読まれないまま終わったときの値が届かない。解錠の指示は 900 ms 届かなければやめ、施錠は最長で約10秒遅れる（[06-safety-and-security.md](../standard/06-safety-and-security.md) の「残るリスク」）。待たない設定にするのはパイプだけで、端末の表示が止まると、書き出しで待たされる。

**落ちるテスト**：`test_relocks_while_output_has_no_reader`、`test_relocks_while_output_is_not_read`、`test_requests_are_judged_while_output_is_not_read`。錠への指示は `test_door_opened_while_blocked_is_not_locked`、`test_moving_while_blocked_drops_unlock`、`test_lost_lock_command_is_sent_again`。

**車載でいうと**：診断やトレースの送信バッファがいっぱいでも、本来の機能のタスクを待たせない設計と同じ。

**ISO/SAE 21434 との対応**：可用性（使いたいときに使えること）への攻撃。守りの記録そのものが、機能を止める入口になる例。
