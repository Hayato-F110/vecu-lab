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

**判断**：起動のときも、10秒たったときも、ドアが「閉」と分かったときだけ自動で施錠する。「開」と「分からない」では錠を動かさない。

コードは [SmartUnlock.c](../../ecu_b/swc/SmartUnlock.c)。

```c
isFirstClosed = (Current == STATE_INIT) && (door == DOORSTATE_CLOSED);
```

```c
else if (isFirstClosed == true)
{
    /* 開いている・分からないドアは、起動のときも施錠しない（SWR-002） */
    (void)Rte_Write_SmartUnlock_LockOutput(LOCKCOMMAND_LOCK);
```

**採らなかったら**：

- 起動ですぐ施錠すると：ドアが開いている間に ECU が再起動しただけで、錠が閉まった状態で動く。そのままドアを閉めると、錠の金具がぶつかる・鍵を車内に残したまま閉め出される、といったことが起きうる
- 「開でなければ施錠」と書くと：ドアのセンサーの線が切れて「分からない」になったとき、開いているドアを施錠する。条件を「閉と分かった」にすると、知らない値が増えても安全な側に倒れる

**代わりに受け入れたこと**：センサーが故障している間は、自動の再ロックが働かず、解錠のまま残る。だから黙って止まらず、`DoorFault` で故障を出す。

**落ちるテスト**：`test_does_not_lock_at_start_until_door_is_closed`（起動のとき）、`test_invalid_door_value_becomes_unknown`（読めない値を「分からない」として扱う）。10秒たったときの「分からない」は、単体テスト [test_smart_unlock.c](../../tests/unit/test_smart_unlock.c) の `SWR006_unknown_door_is_not_relocked_and_is_reported` が見る。

**車載でいうと**：センサーの値に「無効」を持たせ、無効のときは安全な側の動きに切り替えるのと同じ。

**ISO/SAE 21434 との対応**：TARA の影響の評価では、財産（盗難）より安全（けが・閉じ込め）を重く見た場面に当たる。

## SWR-013 壊れた値では起動しない

**判断**：保存したカウンターが壊れている（2つの欄の両方）、または置き場所のフォルダがなければ、起動しない。カウンターのファイルだけがないときは、工場出荷の状態とみなして 0 から始める。

コードは [SecPdu.c](../../bsw/secpdu/SecPdu.c)・[NvM.c](../../bsw/platform/NvM.c)・[NvM_File.c](../../bsw/platform/NvM_File.c)。

```c
result = E_NOT_OK;
read = NvM_ReadCounter(message->dataId, &stored);
SecPduHeld_SetCounter(messageIndex, stored);
if (read == E_NOT_OK)
{
    /* 壊れた値で動くと、再送を受け入れたり nonce を使い回したりする。動かさない */
    Dem_Report("NVM_COUNTER_INVALID", message->name);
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
