# vecu-lab：2つの仮想 ECU の開発・検証基盤

PC の上のデジタルツインで、2つの仮想 ECU を仮想 CAN につなぎ、車載の組み込みソフトウェア開発の流れ（設定からのコード生成、層の分離、機能安全とサイバーセキュリティ、自動テスト）を体験する個人の学習プロジェクトです。データはすべて架空で、実在の会社・製品の情報は含みません。

題材は**スマートアンロック**：暗号化した CAN FD のフレームで解錠し、10秒以内にドアが開かなければ、自動で施錠します。

```text
キーの模擬 → ecu_a（キー受付） ══ 暗号化した CAN FD ══→ ecu_b（ドア制御） → 錠の模擬
```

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

| 場所 | 中身 |
| --- | --- |
| [config/](config/) | 設定の正本（YAML）と、その形の決まり |
| [tools/vecugen/](tools/vecugen/) | YAML から RTE と BSW の設定の C のコードを作る生成器 |
| [ecu_a/](ecu_a/)・[ecu_b/](ecu_b/) | アプリケーションの部品（SWC）と入口 |
| [bsw/](bsw/) | 共通の基本ソフト（暗号化・認証・再送の検知、CAN、OS、保存） |
| [tests/](tests/) | 単体・生成器・結合・攻撃のテスト |
| [docs/standard/](docs/standard/README.md) | アジャイルな標準（要求・設計・進め方・安全とセキュリティ） |

## セキュリティ

守り方と残るリスクは [docs/standard/06-safety-and-security.md](docs/standard/06-safety-and-security.md)、脆弱性の報告は [SECURITY.md](SECURITY.md)。学習用で、実際の車両に使うことは想定していません。

## ライセンス

このリポジトリのコードは [MIT](LICENSE)。[wolfSSL](https://www.wolfssl.com/)（GPLv3）は含まず、ビルドのときに取得します。**ビルドしたイメージやバイナリには GPLv3 の条件がかかる**ので、配らないでください。スクラムガイドの写しは CC BY-SA 4.0（[docs/reference/scrum-guide/](docs/reference/scrum-guide/README.md)）。
