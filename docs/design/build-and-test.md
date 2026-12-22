# 作り方と試し方の設計判断

目次は [design-decisions.md](../design-decisions.md)。

## DD-005 時計を OS の外に置く

```mermaid
flowchart LR
    r["本当の時計<br/>（ふだんの起動）"]:::main --> e["EcuM<br/>いつ進めるか決める"]:::main
    m["テストの tick 命令<br/>（--manual）"]:::main --> e
    e --> o["Os_RunTick<br/>時刻を知らない"]:::ok
    classDef ok fill:#dcefe0,stroke:#1a1a1a,color:#1a1a1a
    classDef ng fill:#fbdada,stroke:#c81414,color:#1a1a1a
    classDef main fill:#d9e8f7,stroke:#1a1a1a,color:#1a1a1a
```

**判断**：周期の処理（`Os_RunTick`）は、本当の時刻を知らない。いつ1周期進めるかは、起動の部品 [EcuM.c](../../bsw/platform/EcuM.c) が決める。`--manual` を付けると、試験の側が `tick 1000` のように進める。

```c
else if (Manual && (sscanf(line, "tick %lu", &value) == 1))
{
    for (unsigned long i = 0U; i < value; i++)
    {
        RunOneTick();
    }
```

**採らなかったら**：再ロックを確かめるテストが、毎回本当に10秒待つ。PC が混んでいると周期がずれ、コードが正しくても時々落ちる。「9.99 秒では施錠せず、10.00 秒で施錠する」という1周期の違いも確かめられない。

**代わりに受け入れたこと**：手で進める試験だけでは、本当の時計で動く部分を通らない。そこで `test_relocks_after_10s_in_real_time` の1本だけは、本当に10秒待つ。

**落ちるテスト**：この判断そのものを見るテストはない。1周期の違いは、「守りを外す確かめ」の「1周期早く施錠する」「1周期遅く施錠する」で、テストが落ちることを確かめている。

**車載でいうと**：実機のタイマーの割り込みを、試験の装置からの合図に替えて動かすのと同じ。

## DD-006 生成したコードをリポジトリに入れない

**判断**：`config/` の YAML を正本とし、`Rte.c` などはビルドのたびに `build/` に作る。`build/` は [.gitignore](../../.gitignore) で外す。

```text
# ---- 生成したもの（正本は config/ の YAML。ビルドのたびに作り直す） ----
build/
```

**採らなかったら**：生成したコードも入れておくと、急いでいる人が `Rte.c` を直接直せてしまう。動くので気づかれず、次に YAML から作り直したとき、その直しが消える。YAML だけを直して、コードを作り直さずに入れる間違いも起きる。

**代わりに受け入れたこと**：GitHub の画面だけでは、生成したコードを読めない。読むには手元でビルドが要る。

**落ちるテスト**：`build/` をコミットすると落ちるテストはない。同じ設定から同じコードが出ることは `test_same_config_gives_same_code_and_is_not_rewritten`、YAML の値がコードに届くことは `test_yaml_value_reaches_c_code` が見る。

**車載でいうと**：ARXML を正本とし、設定の道具が出したコードを手で直さない決まりと同じ。
