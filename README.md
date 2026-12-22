# vecu-lab：2つの仮想 ECU の開発・検証基盤

PC の上のデジタルツインで、2つの仮想 ECU を仮想 CAN につなぎ、車載の組み込みソフトウェア開発の流れ（設定からのコード生成、層の分離、機能安全とサイバーセキュリティ、自動テスト）を体験する個人の学習プロジェクトです。データはすべて架空で、実在の会社・製品の情報は含みません。

**図で読みたいとき**：[学習マニュアル（PDF、36枚）](docs/manual/vecu-lab-manual.pdf)。全体像、AUTOSAR との対応、スプリントごとの学習の流れと用語を、図でまとめています（スプリント2・3は予定の内容）。

題材は**スマートアンロック**：暗号化した CAN FD のフレームで解錠し、10秒以内にドアが開かなければ、自動で施錠します。

```mermaid
flowchart LR
    key["キーの模擬"] -->|解錠の操作| a["ecu_a<br/>キー受付"]:::main
    a ==>|暗号化した 32 バイト| bus{{"CAN FD<br/>信頼しない"}}:::warn
    bus ==> b["ecu_b<br/>ドア制御"]:::main
    b -->|解錠・施錠| lock["錠の模擬"]
    door["ドアの模擬"] -->|閉・開・不明| b
    attacker["攻撃者<br/>（試験の道具）"]:::ng <-.->|盗み見・再送・改ざん| bus
    classDef main fill:#d9e8f7,stroke:#1a1a1a,color:#1a1a1a
    classDef warn fill:#fde8d7,stroke:#1a1a1a,color:#1a1a1a
    classDef ng fill:#fbdada,stroke:#c81414,color:#1a1a1a
```

10秒の約束は、次の4つの場面で決めています（[要求 SWR-003〜SWR-006](docs/standard/02-requirements.md)）。

![解錠からの時間の図。開かなければ10.00秒で施錠。4秒で開いたら解錠のまま。6秒でもう一度要求が来たら、数え直して16秒で施錠。10秒ちょうどに開いたら解錠のまま](docs/images/relock-timing.png)

## 動かし方

必要なもの：Docker Desktop（WSL2）。C のコンパイラーなどは、イメージの中にそろえてあります。

```sh
docker compose build dev                              # 道具のイメージを作る（最初の1回）
docker compose run --rm dev sh tools/check.sh         # ビルドと、全部の検査
docker compose run --rm dev python tests/mutation/mutate.py   # 守りを外すとテストが落ちるか
```

生成器だけを手元で動かすときは、[uv](https://docs.astral.sh/uv/) を使います：`uv run vecugen generate`、`uv run pytest`。

### 仮想 CAN が使えないとき

`NG vcan` と出たら、カーネルに仮想 CAN のモジュールが読み込まれていません。

- Windows（Docker Desktop）：`wsl -d docker-desktop modprobe vcan`
- Linux：`sudo modprobe vcan`（なければ `linux-modules-extra` のパッケージを入れる）

## 構成

```mermaid
flowchart LR
    yaml["config/<br/>設定の正本<br/>YAML"]:::warn --> gen["tools/vecugen/<br/>生成器"]:::main
    gen -->|"RTE と BSW の設定"| build["build/<br/>生成した C"]:::ok
    swc["ecu_a/・ecu_b/<br/>機能の部品<br/>SWC"]:::main --> exe["2つの仮想 ECU"]:::ok
    bsw["bsw/<br/>基本ソフト"]:::main --> exe
    build --> exe
    exe --> test["tests/<br/>単体・結合・攻撃"]:::warn
    yaml -.->|同じ値を読む| test
    classDef main fill:#d9e8f7,stroke:#1a1a1a,color:#1a1a1a
    classDef warn fill:#fde8d7,stroke:#1a1a1a,color:#1a1a1a
    classDef ok fill:#dcefe0,stroke:#1a1a1a,color:#1a1a1a
```

| 場所 | 中身 |
| --- | --- |
| [config/](config/) | 設定の正本（YAML）と、その形の決まり |
| [tools/vecugen/](tools/vecugen/) | YAML から RTE と BSW の設定の C のコードを作る生成器 |
| [ecu_a/](ecu_a/)・[ecu_b/](ecu_b/) | アプリケーションの部品（SWC）と入口 |
| [bsw/](bsw/) | 共通の基本ソフト（暗号化・認証・再送の検知、CAN、OS、保存） |
| [tests/](tests/) | 単体・生成器・結合・攻撃のテスト |
| [docs/standard/](docs/standard/README.md) | アジャイルな標準（要求・設計・進め方・安全とセキュリティ） |
| [docs/manual/](docs/manual/) | 学習マニュアル（PDF） |

## セキュリティ

守り方と残るリスクは [docs/standard/06-safety-and-security.md](docs/standard/06-safety-and-security.md)、脆弱性の報告は [SECURITY.md](SECURITY.md)。学習用で、実際の車両に使うことは想定していません。

## ライセンス

このリポジトリのコードは [MIT](LICENSE)。[wolfSSL](https://www.wolfssl.com/)（GPLv3）は含まず、ビルドのときに取得します。**ビルドしたイメージやバイナリには GPLv3 の条件がかかる**ので、配らないでください。スクラムガイドの写しは CC BY-SA 4.0（[docs/reference/scrum-guide/](docs/reference/scrum-guide/README.md)）。
