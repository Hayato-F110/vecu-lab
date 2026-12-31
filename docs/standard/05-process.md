# 進め方と ID

## ID の体系

| ID | もの | 正本 |
| --- | --- | --- |
| `DTE-123` | 課題（ストーリー・タスク・バグ） | Jira |
| `SYS-001` | システムの要求 | [02](02-requirements.md) |
| `SWR-001` | ソフトウェアの要求（001〜 は SWC、010〜 は通信の守り、030〜 は鍵の更新、040〜 は車速） | [02](02-requirements.md) |
| `DD-001` | 設計の判断 | [01](01-architecture.md) |
| `SG-001` | 安全の目標 | [06](06-safety-and-security.md) |
| `HE-001` | 危険な出来事（場面と誤った動きの組） | [06](06-safety-and-security.md) |
| `SA-001` | 部品ごとの故障 | [故障の分析](../design/safety-analysis.md) |
| `DF-001` | 1つの原因で一緒に起こる故障のきっかけ | [故障の分析](../design/safety-analysis.md) |
| `AS-001` | 資産（守るもの） | [06](06-safety-and-security.md) |
| `DS-001` | 損害のシナリオ | [06](06-safety-and-security.md) |
| `TS-001` | 脅威のシナリオ | [06](06-safety-and-security.md) |
| `AP-001` | 攻撃の道筋 | [06](06-safety-and-security.md) |
| `DEV-001` | MISRA C の逸脱 | [03](03-coding.md) |
| `RK-01` | プロジェクトのリスク（期限・量・道具など） | [project-risks.md](../project-risks.md) |

番号は使い回さない。やめた要求は消さず、「廃止。SWR-xxx に替えた」のように、替わりの要求を書く。

**つなぎ方**（1つの脅威から、証拠までたどれる）：

```mermaid
flowchart LR
    ts["TS-001<br/>脅威：再送"]:::ng --> swr["SWR-012<br/>要求"]:::warn
    sg["SG-001<br/>安全の目標"]:::warn --> swr2["SWR-006<br/>要求"]:::warn
    swr --> code["コード"]:::main
    swr2 --> code
    dd["DD-004<br/>設計の判断"]:::base --> code
    code --> test["テスト<br/>名前か説明に ID"]:::ok
    dte["DTE-12<br/>課題"]:::base --> pr["ブランチ<br/>コミット・PR"]:::base --> code
    classDef main fill:#d9e8f7,stroke:#1a1a1a,color:#1a1a1a
    classDef warn fill:#fde8d7,stroke:#1a1a1a,color:#1a1a1a
    classDef ok fill:#dcefe0,stroke:#1a1a1a,color:#1a1a1a
    classDef ng fill:#fbdada,stroke:#c81414,color:#1a1a1a
    classDef base fill:#efefed,stroke:#1a1a1a,color:#1a1a1a
```


- 要求 → テスト：テストの名前か説明に ID を書く（例：`SWR003_relocks_exactly_at_10s`）
- 変更 → 課題：ブランチ `feature/DTE-12-短い説明`、コミットの先頭 `DTE-12`、PR の説明の1行目 `Jira の課題：[DTE-12]`
- 課題 → 要求：課題の説明に、変える要求の ID を書く

ブランチ・コミット・PR の書き方の正本と、Jira が使えないときの書き方は [CLAUDE.md](../../CLAUDE.md) の「進め方」。

## 1つの課題の流れ

```mermaid
flowchart LR
    s1["1 要求"]:::warn --> s2["2 設計<br/>オーナーが承認"]:::warn --> s3["3 テストを先に<br/>落ちる"]:::ng --> s4["4 実装<br/>通る"]:::ok --> s5["5 結合・攻撃"]:::main --> s6["6 レビュー<br/>マージ<br/>証拠を書く"]:::main
    s5 -->|守りを1つ外しても落ちない| s3
    classDef main fill:#d9e8f7,stroke:#1a1a1a,color:#1a1a1a
    classDef warn fill:#fde8d7,stroke:#1a1a1a,color:#1a1a1a
    classDef ok fill:#dcefe0,stroke:#1a1a1a,color:#1a1a1a
    classDef ng fill:#fbdada,stroke:#c81414,color:#1a1a1a
```

| 段階 | すること | 出るもの | A-SPICE |
| --- | --- | --- | --- |
| 1 要求 | 要求を足す・直す。安全とセキュリティへの影響を見る | 02・06 の差分 | SYS.2・SWE.1 |
| 2 設計 | 層のどこを変えるか決める。大事な判断は DD に書く | 01・YAML の差分 | SWE.2・SWE.3 |
| 3 テストを先に | 要求ごとにテストを書き、**落ちることを確かめる** | 赤の記録 | SWE.4 |
| 4 実装 | テストを通す | コード | SWE.3 |
| 5 結合・攻撃 | 2つの ECU をつないで確かめる | `tests/integration` | SWE.5・SWE.6 |
| 6 レビュー・マージ | PR に証拠を書く | PR | SUP.8 |

守りに関わる変更では、守りを1つ外して、テストが落ちることも確かめる。

## チェックリスト

### 着手の前（準備ができているか）

- [ ] 完了条件が、確かめられる文になっている
- [ ] 関係する要求の ID が書いてある
- [ ] 安全・セキュリティに関わるかを決めた。関わるなら、[09 の「次の段階へ進む条件」](09-safety-plan.md#次の段階へ進む条件)を見た
- [ ] 新しい入口・新しく守る情報があるなら、設計の前に [06 の脅威の分析](06-safety-and-security.md#脅威の分析とリスク評価isosae-21434-の-tara)に行を足した

### PR の前（終わったか）

- [ ] `tools/check.sh` が全部 OK
- [ ] 足した要求に、テストが1つ以上ある
- [ ] 新しい入口（CAN のメッセージ・入力）には、断るテストがある
- [ ] MISRA C の逸脱を足したなら、理由を 03 に書いた
- [ ] 鍵・人の名前・会社や実在の製品の情報が入っていない

### 変更の影響（SUP.10・IATF 16949）

- [ ] 変える要求から、設計・コード・テストをたどった
- [ ] フレームの形・鍵・カウンターの扱いが変わるなら、送り手と受け手の両方を直した
- [ ] 06 の危険と脅威の表を見直した

## 不具合の扱い（SUP.9・IATF 16949 の是正処置）

```mermaid
flowchart LR
    b1["1 記録"]:::base --> b2["2 影響を決める"]:::warn --> b3["3 再現するテスト<br/>落ちる"]:::ng --> b4["4 直す<br/>通る"]:::ok --> b5["5 原因を2つ<br/>なぜ起きた<br/>なぜ見逃した"]:::main --> b6["6 仕組みで防ぐ"]:::main
    classDef main fill:#d9e8f7,stroke:#1a1a1a,color:#1a1a1a
    classDef warn fill:#fde8d7,stroke:#1a1a1a,color:#1a1a1a
    classDef ok fill:#dcefe0,stroke:#1a1a1a,color:#1a1a1a
    classDef ng fill:#fbdada,stroke:#c81414,color:#1a1a1a
    classDef base fill:#efefed,stroke:#1a1a1a,color:#1a1a1a
```

1. Jira にバグを作る：起きたこと、再現の手順、コミット、関係する要求の ID
2. 影響を決める：安全・セキュリティに関わるものは、今のスプリントに入れるかをオーナーが決める。安全に関わるものは、[09 の「安全の異常の扱い」](09-safety-plan.md#安全の異常の扱い)も守る
3. **再現するテストを先に足し、落ちることを確かめる**
4. 直す
5. 原因を2つ書く：なぜ起きたか、なぜ今まで見つからなかったか
6. 同じ種類の誤りがほかにないかを探し、仕組み（テスト・検査・生成器の確かめ）で防ぐ

記録は Jira と PR に残す。文書の改訂の履歴は Git に任せ、文書の中には書かない。
