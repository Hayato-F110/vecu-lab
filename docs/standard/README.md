# アジャイルな標準

初めてこのリポジトリを見た技術者が、1つの作業項目を最初から最後まで進められるようにするための決まり。規格の全部を満たすことは目指さず、**規格の考え方を、個人でも回せる量で体験する**ことを目的にする（規格への適合を主張するものではない）。

## 読む順番

左で決めたことを、右で確かめる（点線の対応）。要求の番号が、両方をつなぐ。

```mermaid
flowchart LR
    r["02 要求<br/>何を作るか"]:::warn --> a["01 構成<br/>どの層に書くか"]:::warn
    a --> c["04 設定<br/>03 書き方"]:::main
    c --> u["単体テスト<br/>静的解析"]:::main
    u --> i["結合テスト<br/>2つをつなぐ"]:::main
    i --> k["攻撃のテスト<br/>断れることを示す"]:::warn
    a -.-|対応| i
    r -.-|対応| k
    p["全体を支える<br/>05 進め方<br/>06 安全と守り"]:::base
    classDef main fill:#d9e8f7,stroke:#1a1a1a,color:#1a1a1a
    classDef warn fill:#fde8d7,stroke:#1a1a1a,color:#1a1a1a
    classDef base fill:#efefed,stroke:#1a1a1a,color:#1a1a1a
```

| 文書 | 分かること |
| --- | --- |
| [01-architecture.md](01-architecture.md) | 2つの ECU の役割、層の境界、OS・言語の位置づけ |
| [02-requirements.md](02-requirements.md) | 何を作るか（要求）と、どのテストで確かめるか |
| [03-coding.md](03-coding.md) | C と Python の書き方、MISRA C・CERT C の扱い |
| [03-c-rules.md](03-c-rules.md) | C の書き方の決まり60件（理由・NG の例・OK の例） |
| [04-config-and-generator.md](04-config-and-generator.md) | 設定の正本（YAML）の書き方と、C のコードが生成される流れ |
| [05-process.md](05-process.md) | 作業項目の進め方、ID、チェックリスト、不具合と変更の扱い |
| [06-safety-and-security.md](06-safety-and-security.md) | 危険と脅威の分析、安全とセキュリティがぶつかるときの決め方 |
| [07-code-origin.md](07-code-origin.md) | 自分で書いたコード・生成したコード・外の部品の見分け方。版の管理と、リファクタリングの対象 |
| [08-security-plan.md](08-security-plan.md) | サイバーセキュリティの活動の計画（だれが・いつ・何を残すか）、部品が関わるかの判断、省いた活動とその理由 |
| [09-safety-plan.md](09-safety-plan.md) | 機能安全の活動の計画（順番・だれが・いつ・何を残すか）、次の段階へ進む条件、独立した人がいないために足りないこと |
| [10-key-procedures.md](10-key-procedures.md) | 鍵を、はじめに書く・整備で書き直す・消すときの手順 |
| [11-safety-concept.md](11-safety-concept.md) | 安全の構想（目標を、車の要求と部品の要求に分けたもの）、守りのない目標と減らす手、目標を果たしたと言える基準 |
| [12-verification.md](12-verification.md) | 検証の計画（段階ごとの方法・合格の基準・環境・順番）と、時間・メモリー・通信の量の上限 |

## 最初の1時間でやること

```mermaid
flowchart LR
    s1["1 Docker を起動"]:::main --> s2["2 イメージを作る"]:::main --> s3["3 検査を流す<br/>全部 OK"]:::ok
    s3 --> s4["4 10秒を<br/>5秒に変える<br/>テストが NG"]:::ng --> s5["元に戻す<br/>全部 OK"]:::ok
    classDef main fill:#d9e8f7,stroke:#1a1a1a,color:#1a1a1a
    classDef ok fill:#dcefe0,stroke:#1a1a1a,color:#1a1a1a
    classDef ng fill:#fbdada,stroke:#c81414,color:#1a1a1a
```

1. Docker Desktop を起動する
2. `docker compose build dev` で、道具の入ったイメージを作る
3. `docker compose run --rm dev sh tools/check.sh` で、ビルドと検査を全部流す。全部 `OK` なら準備は終わり
4. [config/system.yaml](../../config/system.yaml) の `RELOCK_TIMEOUT_MS` を `5000` に変えて、もう一度流す。10秒を確かめるテストが落ちる。設定 → 生成 → C のコード → テストがつながっていることが分かる。終わったら元に戻す

## 規格との対応

要求1つずつの対応と、足りない所は、[標準と規格の対応表](../standard-mapping/README.md)にある（自己評価。ISO/SAE 21434・Automotive SPICE・IATF 16949 と ISO 9001・ISO 26262・MISRA C・CERT C）。

| 規格 | ここで体験すること | 置き場所 |
| --- | --- | --- |
| Automotive SPICE | 要求 → 設計 → 実装 → テストの対応づけ | [02](02-requirements.md)・[05](05-process.md) |
| ISO 26262（第2版） | 活動の計画、危険の分析、安全側の状態 | [09](09-safety-plan.md)・[06](06-safety-and-security.md) |
| ISO/SAE 21434:2021 | TARA（脅威の分析）、セキュリティの要求、攻撃のテスト | [06](06-safety-and-security.md) |
| IATF 16949 | 変更の影響の分析、不具合の是正処置、記録 | [05](05-process.md) |
| MISRA C・CERT C | 静的解析と逸脱の管理 | [03](03-coding.md) |
