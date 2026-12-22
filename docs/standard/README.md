# アジャイルな標準

初めてこのリポジトリを見た技術者が、1つの課題を最初から最後まで進められるようにするための決まり。規格の全部を満たすことは目指さず、**規格の考え方を、個人でも回せる量で体験する**ことを目的にする（規格への適合を主張するものではない）。

## 読む順番

| 文書 | 分かること |
| --- | --- |
| [01-architecture.md](01-architecture.md) | 2つの ECU の役割、層の境界、OS・言語の位置づけ |
| [02-requirements.md](02-requirements.md) | 何を作るか（要求）と、どのテストで確かめるか |
| [03-coding.md](03-coding.md) | C と Python の書き方、MISRA C・CERT C の扱い |
| [04-config-and-generator.md](04-config-and-generator.md) | 設定の正本（YAML）の書き方と、C のコードが生成される流れ |
| [05-process.md](05-process.md) | 課題の進め方、ID、チェックリスト、不具合と変更の扱い |
| [06-safety-and-security.md](06-safety-and-security.md) | 危険と脅威の分析、安全とセキュリティがぶつかるときの決め方 |

## 最初の1時間でやること

1. Docker Desktop を起動する
2. `docker compose build dev` で、道具の入ったイメージを作る
3. `docker compose run --rm dev sh tools/check.sh` で、ビルドと検査を全部流す。全部 `OK` なら準備は終わり
4. [config/system.yaml](../../config/system.yaml) の `RELOCK_TIMEOUT_MS` を `5000` に変えて、もう一度流す。10秒を確かめるテストが落ちる。設定 → 生成 → C のコード → テストがつながっていることが分かる。終わったら元に戻す

## 規格との対応

| 規格 | ここで体験すること | 置き場所 |
| --- | --- | --- |
| Automotive SPICE | 要求 → 設計 → 実装 → テストの対応づけ | [02](02-requirements.md)・[05](05-process.md) |
| ISO 26262（第2版） | 危険の分析、安全側の状態、独立した確かめ | [06](06-safety-and-security.md) |
| ISO/SAE 21434:2021 | TARA（脅威の分析）、セキュリティの要求、攻撃のテスト | [06](06-safety-and-security.md) |
| IATF 16949 | 変更の影響の分析、不具合の是正処置、記録 | [05](05-process.md) |
| MISRA C・CERT C | 静的解析と逸脱の管理 | [03](03-coding.md) |
