# vecu-lab：2つの仮想 ECU の開発・検証基盤

PC の上のデジタルツインで、2つの仮想 ECU を仮想 CAN につなぎ、車載の組み込みソフトウェア開発の流れ（設定からのコード生成、層の分離、機能安全とサイバーセキュリティ、自動テスト）を体験する個人の学習プロジェクトです。データはすべて架空で、実在の会社・製品の情報は含みません。

> 状態は、下の「進み具合」。全体の期限は 2027-01-19、完了条件は、未完了の課題がゼロになることです。

題材は**スマートアンロック**：暗号化した CAN FD のフレームで解錠し、10秒以内にドアが開かなければ、自動で施錠します。走行中（5 km/h 以上）と、車速が分からないときは、解錠しません。

```mermaid
flowchart LR
    key["キーの模擬"] -->|解錠の操作| a["ecu_a<br/>キー受付"]:::main
    speed["車速の模擬"] -->|0〜250 km/h| a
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

## 学習マニュアル

初めて見る人が、図で全体をつかむための資料です。

| 資料 | 内容 |
| --- | --- |
| [学習マニュアル（PDF、55枚）](docs/manual/vecu-lab-manual.pdf) | すぐ読める版。GitHub の画面でそのまま開けます |
| [学習マニュアル（PowerPoint、55枚）](docs/manual/vecu-lab-manual.pptx) | 同じ中身の、編集できる版。図形・線・表を直接直せて、ノートに説明があります |
| [図の元（Mermaid）](docs/diagrams/README.md) | 文書に載せている図の元。ほかの資料に貼って使えます |

| ページ | 分かること |
| --- | --- |
| 1〜3 | 使い方と、最初の1時間でやること |
| 4〜17 | 全体像（作りと守り）：フレームの中身、5つの関門、再送の攻撃、錠の状態、10秒の数え方、走行中に断る決まり、層、検査、残るリスク |
| 18〜20 | 全体像（標準と日程）：4つの安全の目標、6つの規格と突き合わせた件数、7つのスプリントの日程 |
| 21〜25 | AUTOSAR との対応：本物の構成とこの教材を並べた図、SecOC と E2E 保護の違い、規制から部品までのつながり |
| 26〜42 | スプリント1〜4：スプリントごとに、学習の目的、構成、流れ、用語（スプリント1だけ、用語が2枚） |
| 43〜54 | スプリント5〜7：同じ並び。中身は 2026-12-30 の時点の**予定**。2026-12-31 に、課題の順番と分け方を見直したので、新しい順番は [docs/backlog.md](docs/backlog.md) を見る |
| 55 | まとめ：車載の仕事とのつながり |

おすすめの読み方：最初に 1〜3ページ、次に 4〜25ページで全体をつかみます。そのあとは、スプリントを始める日に、そのスプリントの4〜5枚を開きます。「終わったら、説明できること」に自分の言葉で答えられたら、次へ進みます。

## 進み具合

2026-12-31 の時点。スプリント2・3は、前のスプリントが早く終わったので、早く始めました。課題の一覧は [docs/backlog.md](docs/backlog.md)。

| スプリント | 期間 | ゴール | 状態 |
| --- | --- | --- | --- |
| 1 | 12/22〜12/23 | 暗号化した1フレームで解錠し、10秒で再ロックする。それを CI でも確かめられる | 完了 |
| 2 | 12/23〜12/25 | 止めておいたフレームの悪用や、でたらめな入力に耐え、鍵も更新できる | 完了 |
| 3 | 12/23〜12/27 | 標準の手順だけで新しい信号を足せる。別の OS・言語・モデルとの違いを説明できる | 完了 |
| 4 | 12/28〜12/29 | プロジェクトの完了（未完了の課題をゼロにする） | 未達（残りは5〜7へ。[ふりかえり](docs/retro/sprint-4.md)） |
| 5 | 12/30〜01/02 | C のコードを変えるたびに MISRA C の違反が自動で見つかり、故障と攻撃への備えを説明できる | 進行中 |
| 6 | 01/06〜01/12 | 安全の論証を除き、6つの規格のどの要求にも、証拠か足りない理由を示せる | 予定 |
| 7 | 01/13〜01/19 | 初見の技術者が標準だけで小さい課題を進められ、結果を上司・同僚に報告できる | 予定 |

### スプリント1の完了条件

12/23 の[ふりかえり](docs/retro/sprint-1.md)で、5つとも達成を確かめました。

| # | 完了条件 | 証拠 |
| --- | --- | --- |
| 1 | 2つの ECU の役割と層の境界が、文書とコードで一致している | [構成の文書](docs/standard/01-architecture.md)、[ecu_a/](ecu_a/)・[ecu_b/](ecu_b/)・[bsw/](bsw/) |
| 2 | 標準の骨子・ID の体系・チェックリストがある | [docs/standard/](docs/standard/README.md)、[進め方と ID](docs/standard/05-process.md) |
| 3 | YAML から RTE と BSW の設定のコードが生成され、ビルドで使われている | [config/system.yaml](config/system.yaml)、[CMakeLists.txt](CMakeLists.txt) |
| 4 | 暗号化した CAN FD の1フレームで解錠し、10秒で再ロックすることを、自動テストで確かめている | [結合テスト](tests/integration/test_smart_unlock_e2e.py)、[攻撃のテスト](tests/integration/test_attacks.py) |
| 5 | 同じ検査が GitHub Actions で通る | [ci.yml](.github/workflows/ci.yml)、[CI の実行の一覧](https://github.com/Hayato-F110/vecu-lab/actions/workflows/ci.yml) |

## 動かし方

必要なもの：Docker Desktop（WSL2）。C のコンパイラーなどは、イメージの中にそろえてあります。

```sh
docker compose build dev                              # 道具のイメージを作る（最初の1回）
docker compose run --rm dev sh tools/check.sh         # ビルドと、全部の検査
docker compose run --rm dev python tests/mutation/mutate.py   # 守りを外すとテストが落ちるか
docker compose run --rm dev sh tools/fuzz.sh long     # でたらめな入力を、ECU ごとに30分入れる
docker compose run --rm dev sh tools/coverage.sh      # テストが通った行と分岐の割合
```

生成器だけを手元で動かすときは、[uv](https://docs.astral.sh/uv/) を使います：`uv run vecugen generate`、`uv run pytest`。

### 部品の脆弱性を調べる

使っている部品（wolfSSL・Unity・FreeRTOS・Python・uv・イメージの中の道具）に、あとから公開された脆弱性がないかを、[audit.yml](.github/workflows/audit.yml) が毎週1回と PR のたびに調べます。マージの条件にはしていません。手元で wolfSSL・Unity・FreeRTOS・uv だけを調べるときは、次を流します。

```sh
uv run python tools/audit_native.py
```

赤になったら：

1. 出てきた番号のリンクを開き、使っている機能に当たるかを見る
2. 当たるなら、直した版に上げる。その PR が入れたものでなければ、別の課題にする
3. 当たらないなら、[tools/audit_ignore.toml](tools/audit_ignore.toml) に、番号・理由・見直す期限を書く（wolfSSL・Unity・FreeRTOS・uv だけ）
4. 「調べられない」と出たら、脆弱性の有無は分かっていない。通信の失敗なら流し直す

wolfSSL・Unity・FreeRTOS に**新しい版**が出ると、[versions.yml](.github/workflows/versions.yml) が毎週1回の検査で赤になって知らせます。版の上げ方は[コードの出どころ](docs/standard/07-code-origin.md#版の上げ方)にあります。

### VS Code で C のコードを読む

ヘッダーの一部（wolfSSL・Unity・Linux）はイメージの中だけにあるので、そのまま開くと「ソース ファイルを開けません」と出ます。次のコマンドを1回流すと消えます（Docker と [uv](https://docs.astral.sh/uv/)、VS Code の拡張機能「C/C++」が要ります）。

```sh
uv run python tools/ide_setup.py
```

- 使うヘッダーを `.vscode/ide/` に写し、`.vscode/c_cpp_properties.json` を書きます（同じ名前のファイルがあれば、上書きします）
- `.vscode/` の中のこの2つは Git の対象外です。wolfSSL は GPLv3 なので、写したヘッダーを配らないでください
- C のファイルや `#include` を足したとき、YAML やイメージを変えたとき、それらが入った main を取り込んだときは、もう一度流します。「ソース ファイルを開けません」がまた出たら、写しが古い印です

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
| [ecu_a/](ecu_a/)・[ecu_b/](ecu_b/) | 機能の部品（SWC）と入口 |
| [bsw/](bsw/) | 共通の基本ソフト（暗号化・認証・再送の検知、CAN、OS、保存） |
| [tests/](tests/) | 単体・生成器・結合・攻撃のテストと、ファジング（でたらめな入力を大量に入れる試験） |
| [tools/](tools/) | 検査の道具（全部の検査、C の書き方の決まり、カバレッジ、部品の脆弱性） |
| [docker/](docker/) | 道具をそろえたイメージの作り方 |
| [docs/standard/](docs/standard/README.md) | アジャイルな標準（要求・設計・進め方・安全とセキュリティ） |
| [docs/standard-mapping/](docs/standard-mapping/README.md) | 6つの規格の要求と、標準との対応表 |
| [docs/manual/](docs/manual/) | 学習マニュアル（PDF・PowerPoint） |
| [docs/diagrams/](docs/diagrams/README.md) | 図の元（Mermaid）と、その使い方 |

## 使用技術

| 分野 | 技術 |
| --- | --- |
| ECU のソフト | C（C11）、CMake、Ninja |
| OS の層 | 自作の周期スケジューラ。比べるために、FreeRTOS の Linux 版にも替えられる |
| 通信 | CAN FD、SocketCAN の仮想 CAN（vcan） |
| 暗号 | AES-128-GCM。ECU 側は wolfSSL、試験側は Python の cryptography（OpenSSL） |
| 生成器 | Python、YAML、JSON Schema、Jinja2 |
| テスト | Unity（C の単体）、pytest（生成器・結合・攻撃）、libFuzzer（でたらめな入力）、ASan・UBSan |
| 静的解析 | cppcheck（MISRA C の一部を含む）、このプロジェクトの C の決まりを見る自作の道具（[tools/c_rules.py](tools/c_rules.py)）、clang-format、ruff、mypy |
| 環境 | Docker、docker compose、uv |
| CI | GitHub Actions、CodeQL、Dependabot、Trivy・OSV・uv audit（部品の脆弱性） |
| 進め方 | Jira（スクラム、2〜7日で1スプリント）、Claude Code |

比べた記録：[自作の OS の層と FreeRTOS](docs/os-comparison.md)、[処理ごとの実行時間](docs/timing.md)、[受信フレームの解析の C と Rust](docs/c-and-rust.md)、[状態遷移の Simulink のモデルと C](docs/model-comparison.md)。

## セキュリティ

要点だけを書きます（正本は [02 要求](docs/standard/02-requirements.md) と [06 安全とセキュリティ](docs/standard/06-safety-and-security.md)。下の一覧の最後の3つは [CLAUDE.md](CLAUDE.md)）。

この題材でいちばん大事なのは、**だれでも読み書きできる CAN の上で、正規の要求だけを錠に届けること**です。

- 長さ・新しさ・認証・保存・値の範囲の5つを順に確かめ、全部通った要求だけを機能の部品（SWC）に渡す。SWC は暗号も鍵も CAN も知らない
- カウンターは電源を切っても覚えておき、録ったフレームの再送を断る
- 解錠のたびに、ドア側が毎回ちがう値（問い）を出して答えさせ、止めておいたフレームをあとで流す攻撃を断る
- 車速も同じ方法で受け取る。届かない・古い車速は「分からない」とみなし、解錠を断る
- 断ったときは、錠も10秒のタイマーも変えず、理由だけを記録する
- 開いている・開閉が分からないドアは、自動で施錠しない（安全をセキュリティより優先する場面）。ドアの開閉が 200 ms 届かなければ「分からない」とみなす
- 出力（パイプ）が読まれなくても、待たずに行を捨て、施錠と CAN の処理を続ける
- 鍵や保存した値が読めない・壊れているときは、既定の値で動かず、起動しない
- 新しい入口を足すときは、攻撃の入力を断るテストを、同じ PR に入れる
- 鍵はリポジトリに入れない。試験の鍵も、試験のたびに作る

守り方と残るリスクは [docs/standard/06-safety-and-security.md](docs/standard/06-safety-and-security.md)、脆弱性の報告は [SECURITY.md](SECURITY.md)。学習用で、実際の車両に使うことは想定していません。独立したセキュリティの評価も受けていません。製品に使うなら、使う人が、脅威の分析と評価をやり直してください。

## 費用

Claude のサブスクリプションのほかは、0円で行います。PC と、公開リポジトリで無料の GitHub の機能だけを使い、有料のサービスには切り替えません（この決まりの正本は [CLAUDE.md](CLAUDE.md)）。

## Claude Code の使い方

コードは Claude Code が書き、オーナーは依頼・承認・判断を担当します。目的は「オーナーが説明できるようになること」なので、設計の理由も説明させます。

- 1つの課題の進め方：設計案 → オーナーが承認 → テストを先に書く（落ちることを確かめる）→ 実装 → レビュー → 証拠を PR に書く
- 決まりは、Hook（Claude の操作の前後に自動で動く検査）で守らせる。例：鍵のファイルへの操作、レビューなしの PR、証拠なしでの課題の完了を止める
- Hook・スキル・サブエージェント・権限の一覧と理由：[docs/claude-setup.md](docs/claude-setup.md)
- 決まりの全体：[CLAUDE.md](CLAUDE.md)

## 文書

| 場所 | 中身 |
| --- | --- |
| [docs/manual/](docs/manual/) | 学習マニュアル（PDF・PowerPoint） |
| [docs/diagrams/](docs/diagrams/README.md) | 図の元（Mermaid）と、その使い方 |
| [01 構成](docs/standard/01-architecture.md) | 2つの ECU の役割、層の境界、設計の判断 |
| [02 要求](docs/standard/02-requirements.md) | 何を作るかと、どのテストで確かめるか |
| [03 書き方](docs/standard/03-coding.md) | C と Python の書き方、MISRA C・CERT C の扱い |
| [04 設定と生成](docs/standard/04-config-and-generator.md) | YAML の書き方と、C のコードが生成される流れ |
| [05 進め方と ID](docs/standard/05-process.md) | 課題の進め方、チェックリスト、不具合と変更の扱い |
| [06 安全とセキュリティ](docs/standard/06-safety-and-security.md) | 危険と脅威の分析、ぶつかるときの決め方、残るリスク |
| [07 コードの出どころ](docs/standard/07-code-origin.md) | 自分で書いたもの・生成したもの・外の部品と、そのライセンス |
| [08 サイバーセキュリティの計画](docs/standard/08-security-plan.md) | だれが・いつ・何のために活動し、何を残すか。省いた活動と理由 |
| [09 安全計画](docs/standard/09-safety-plan.md) | 機能安全の活動の順番と担当、次の段階へ進む条件、独立した人がいないために足りないこと |
| [規格との対応表](docs/standard-mapping/README.md) | 6つの規格の要求1299件と標準を並べた、自己評価の表（準拠や認証を示すものではない） |
| [設計判断の説明](docs/design-decisions.md) | 「採らなかったら何が起きるか」を、実際のコードで説明（本文は [docs/design/](docs/design/)） |
| [テストの一覧](docs/test-plans/) | 課題ごとに、実装の前に決めたテスト |
| [通っていない行と分岐](docs/coverage-gaps.md) | カバレッジで残った所と、その理由 |
| [docs/reference/](docs/reference/) | 規格の要求の一覧、CERT C とスクラムガイドの写し |
| [docs/backlog.md](docs/backlog.md) | スプリントのゴールと課題 |
| [docs/retro/](docs/retro/) | スプリントごとのふりかえり |
| [進め方のリスク](docs/project-risks.md) | 期限や使用量などのリスクと、その対処 |
| [docs/devlog/](docs/devlog/) | 毎日の記録（したこと・失敗・学び） |
| [docs/handoff.md](docs/handoff.md) | 次の作業への引き継ぎ |
| [docs/claude-setup.md](docs/claude-setup.md) | Claude Code の設定 |

## ライセンス

このリポジトリのコードは [MIT](LICENSE)。ただし、**Simulink の体験版で生成した C（[tests/model/generated/](tests/model/generated/)）は MIT の対象外**で、使えるのは評価だけです。製品や業務に流用しないでください。[wolfSSL](https://www.wolfssl.com/)（GPLv3）・[FreeRTOS](https://www.freertos.org/)（MIT）・[Unity](https://github.com/ThrowTheSwitch/Unity)（MIT）は含まず、ビルドのときに取得します。**ビルドしたイメージやバイナリには GPLv3 の条件がかかる**ので、配らないでください。スクラムガイドの写しは CC BY-SA 4.0（[docs/reference/scrum-guide/](docs/reference/scrum-guide/README.md)）、CERT C の写しは本文が CC BY 4.0・コードの例が MIT（[docs/reference/cert-c/](docs/reference/cert-c/README.md)）。

## 素材の出典

| 素材 | 作者・出典 | ライセンス |
| --- | --- | --- |
| 図（[docs/images/](docs/images/)・[docs/diagrams/](docs/diagrams/README.md)）と学習マニュアル | 自作。AUTOSAR のページは、オーナーが作った入門資料の要約 | このリポジトリと同じ |
| 設定の値・ECU の名前 | 自作（架空） | このリポジトリと同じ |
| スクラムガイドの写し（[docs/reference/scrum-guide/](docs/reference/scrum-guide/README.md)） | <https://scrumguides.org/> | [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/) |
| SEI CERT C Coding Standard の写し（[docs/reference/cert-c/](docs/reference/cert-c/README.md)） | Carnegie Mellon University <https://cmu-sei.github.io/secure-coding-standards/> | 本文 [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)、コードの例 [MIT](https://opensource.org/license/mit) |
| 規格の要求の一覧の、CERT C の日本語の題名（[docs/reference/requirements/](docs/reference/requirements/README.md)） | JPCERT/CC <https://jpcertcc.github.io/secure-coding-standards-ja/>、© 2026 Carnegie Mellon University | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) |
