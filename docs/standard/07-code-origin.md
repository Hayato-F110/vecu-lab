# 07 コードの出どころ：直してよいもの・いけないもの

同じ C のコードでも、だれが作ったかで、版の管理のしかたと、手を入れてよいかが変わる。リファクタリング・静的解析・部品の更新を始める前に、対象がどれかをここで確かめる。

**結論**

1. **手を入れてよいのは、自分で書いたコードだけ**
2. 生成したコードは、生成器（テンプレート）か設定を直して、作り直す
3. 外の部品は、版を固定してそのまま使う。中身は直さず、**自分で書いた「つなぐ層」で合わせる**
4. 今、手を入れた外の部品は**ない**

## 4つの種類

| 種類 | 例 | 置き場所 | Git に入れるか |
| --- | --- | --- | --- |
| A 自分で書いたコード | `bsw/`・`ecu_a/`・`ecu_b/`・`tools/`・`tests/` | リポジトリ | 入れる |
| A のうち、つなぐ層 | `bsw/os_freertos/`（FreeRTOS）、`bsw/crypto/`（wolfSSL） | リポジトリ | 入れる |
| B 生成したコード | `Rte.c`・`Rte.h`・`Bsw_Cfg.c` | `build/` | 入れない。設定と生成器から、いつでも同じものを作れる（例外：比べるために残した、Simulink のモデルから生成した C） |
| C 外の部品（そのまま使う） | FreeRTOS・wolfSSL・Unity の本体、Python の部品など（下の「外の部品の一覧」） | ほとんどは開発用のイメージの中 | 入れない。取る版だけを書く（例外：スクラムガイドと CERT C の写し） |
| D 外の部品に手を入れたもの | **今はない** | — | 下の「どうしても直すとき」 |

## まちがえやすい所：`bsw/os_freertos/` は FreeRTOS の本体ではない

名前に FreeRTOS と付くが、中身は**自分で書いたつなぐ層**（種類 A）。

| ファイル | 種類 | 中身 |
| --- | --- | --- |
| [bsw/os_freertos/OsFreeRtos.c](../../bsw/os_freertos/OsFreeRtos.c) | A | 処理ごとにタスクを作り、1つずつ、終わるまで待って動かす |
| [bsw/os_freertos/FreeRTOSConfig.h](../../bsw/os_freertos/FreeRTOSConfig.h) | A | FreeRTOS の設定。項目の名前は FreeRTOS が決めたもので、変えられない。値は自分で決める |
| [bsw/os/OsOwn.c](../../bsw/os/OsOwn.c) | A | 自作の版で使うコード。ビルドのときに、FreeRTOS の版とどちらかを選ぶ |
| イメージの `/opt/freertos/`（`tasks.c`・`list.c`・`queue.c`、Linux 用の `port.c` など） | C | **FreeRTOS の本体**。タスクを切り替える |

車載の開発に例えると、買った OS（C）と、それに合わせて自分で書いた設定と層（A）の関係と同じ。

`.vscode/ide/` にある FreeRTOS や wolfSSL のヘッダーは、VS Code で読むための写し。直しても、ビルドには使われない。

## 種類ごとの扱い

| 種類 | 版の管理 | リファクタリング | 静的解析・書き方の検査 | 誤りを見つけたら |
| --- | --- | --- | --- | --- |
| A 自分で書いたコード | Git のコミット | **対象** | かける。範囲は [03 の「MISRA C」](03-coding.md) | 直す |
| A つなぐ層 | 同上 | **対象**。ただし、外の部品が決めた名前・引数の型・呼び方は変えない | 同上。外の都合で守れない決まりは、逸脱の表に書く（例：DEV-004） | 直す |
| B 生成したコード | 設定と生成器のコミット | **しない**。直すのは生成器とテンプレート | かける（悪い所は、生成器の誤りとして扱う） | 生成器か設定を直して、作り直す |
| C 外の部品 | 部品ごとに違う（下の一覧） | **しない** | 中身の指摘は出さない。公開された脆弱性は調べる | 下の順で対処する |

Simulink が生成した C（[tests/model/generated/](../../tests/model/generated/)）も、手で直さない。ECU には載せず、モデルとの比較だけに使うので、書き方の決まりと静的解析はかけない。作り直し方は [model-comparison.md](../model-comparison.md) の「使い方」。

外の部品をリファクタリングしない理由：

- 元の版との差が分からなくなり、新しい版や脆弱性の直しを取り込みにくくなる
- 作った側が確かめた内容が、手を入れた版には当てはまらなくなる
- 脆弱性の検査は、公式のコミットの番号で調べる（[tools/audit_native.py](../../tools/audit_native.py)）。手を入れると、調べた相手と実物が違うものになる

## 外の部品の一覧

どれも、**手を入れない・リファクタリングの対象にしない**。変えてよいのは、右端の「自分たちが直す所」だけ。

| 部品 | 使う所 | 実物がある所 | 版の固定 | 版の更新 | 自分たちが直す所 |
| --- | --- | --- | --- | --- | --- |
| FreeRTOS V11.3.3（MIT） | FreeRTOS の版の ECU | イメージの `/opt/freertos/` | 版の名前＋コミットの番号 | 手作業 | `bsw/os_freertos/` |
| wolfSSL v5.9.6-stable（GPLv3） | ECU の暗号の計算 | イメージの `/opt/wolfssl/` | 同上 | 手作業 | `bsw/crypto/`、Dockerfile の `./configure` の指定 |
| Unity v2.7.0（MIT） | C の単体テストだけ | イメージの `/opt/unity/` | 同上 | 手作業 | `tests/unit/` |
| Python の部品（cryptography・pytest など。ほとんどが MIT・BSD・Apache-2.0。`python-can` は LGPL-3.0、`pathspec` は MPL-2.0、`typing-extensions` は PSF-2.0、`cffi` は MIT-0） | 生成器・試験・静的解析 | イメージの `/opt/venv/`、手元の `.venv/` | `uv.lock`（版とハッシュ） | PR が自動で作られる | `pyproject.toml` の範囲と設定 |
| hatchling（Python の部品をまとめる道具。MIT） | 生成器 `vecugen` を入れるとき | 入れるときだけ取る | **固定していない**（`uv.lock` に載らない） | 入れるたびに新しい版になる | `pyproject.toml` の `build-system` |
| もとになるイメージ（debian は中の部品ごとに違う。uv は MIT か Apache-2.0） | 開発用のイメージ | Docker の中 | 中身のハッシュ（digest） | PR が自動で作られる | Dockerfile の `FROM` の行 |
| `apt` で入れる道具（gcc・cmake・cppcheck・clang・rustc など。ライセンスは道具ごとに違い、gcc・cppcheck・make は GPL） | ビルド・静的解析・ファジング・Rust との比較 | イメージの `/usr/` | **固定していない**。イメージを作り直した日の版になる。`rustc` だけは 1.85.1 に固定し、Debian の修正版は受け入れる | イメージの作り直しで変わる | Dockerfile の `apt-get install` の行 |
| Linux の追加の部品（`linux-modules-extra`。仮想 CAN の `vcan` が入っている。GPL-2.0） | CI の仮想 CAN | GitHub の実行環境に `vcan` がないときだけ取る | **固定していない**（実行環境の Linux の版に合わせる） | 実行環境と一緒に変わる | `.github/workflows/ci.yml` の「vcan を読み込む」の段 |
| GitHub のアクション（checkout・setup-node・setup-uv。どれも MIT） | CI | GitHub が実行のたびに取る | コミットの番号 | PR が自動で作られる | `.github/workflows/` の呼び出し |
| Node.js（MIT。中の部品は別の条件） | CI の Hook のテスト | GitHub の実行環境が取る | 大きい版（26）だけ | 小さい版は自動で変わる | `.github/workflows/ci.yml` の `node-version` |
| Trivy（イメージの脆弱性の検査。Apache-2.0） | CI | CI が実行のたびに取る | 版＋ハッシュ（SHA-256） | 手作業 | `.github/workflows/audit.yml` |
| スクラムガイド 2020 の写し（CC BY-SA 4.0） | 進め方の根拠 | [docs/reference/scrum-guide/](../reference/scrum-guide/README.md)（**リポジトリの中**） | 2020年版 | しない | なし |
| SEI CERT C Coding Standard の写し（本文 CC BY 4.0、コードの例 MIT） | C のコードを決まりと照らす | [docs/reference/cert-c/](../reference/cert-c/README.md)（**リポジトリの中**） | コミットの番号 | 手作業 | [README](../reference/cert-c/README.md) だけ |
| Simulink Coder が生成した C（MathWorks の条件。体験版で作ったので、使えるのは評価だけ。このリポジトリの MIT の対象外） | モデルと手書きの C の比較だけ | [tests/model/generated/](../../tests/model/generated/)（**リポジトリの中**） | 作った道具の版を [tools.txt](../../tests/model/generated/tools.txt) に書く | モデルを変えたときに作り直す | モデルを作る `tests/model/build_smart_unlock_model.m` |

ライセンスの条件が効くのは、部品か、部品の入ったイメージ・バイナリを**配るとき**。このリポジトリは、上の表で「リポジトリの中」とした3つのほかは、どちらも配らない。3つの条件は [README の「ライセンス」](../../README.md#ライセンス)にある。流用して配るなら、部品ごとに条件を確かめ直す：Python の部品は中の `METADATA`、`apt` の道具はイメージの `/usr/share/doc/<名前>/copyright`。

正本は [docker/Dockerfile](../../docker/Dockerfile)・[pyproject.toml](../../pyproject.toml) と `uv.lock`・`.github/workflows/`。この表と違うときは、そちらが正しい。

コミットの番号も書くのは、版の名前が、あとから別の中身に付け替えられることがあるため。取ったものと番号が違えば、イメージの作成が止まる。

`apt` の道具は、作り直した日で版が変わりうる。検査の結果が急に変わったら、自分のコードだけでなく、道具の版も疑う。

### 版の上げ方

「PR が自動で作られる」ものは [.github/dependabot.yml](../../.github/dependabot.yml) の設定による。**FreeRTOS・wolfSSL・Unity は対象にならない**。新しい版が出ると、週1回の検査（[versions.yml](../../.github/workflows/versions.yml)）が赤になって知らせるので、次の手順で上げる。手元で調べるときは `uv run python tools/new_versions.py`。

1. 公式の変更履歴とセキュリティ情報を読む
2. `docker/Dockerfile` の版の名前とコミットの番号を、一緒に直す
3. `docker compose build dev` でイメージを作り直す
4. `docker compose run --rm dev sh tools/check.sh` を流す
5. つなぐ層の直しが要るなら、同じ PR に入れる。外の部品の更新と、関係のないリファクタリングは、別の PR に分ける（落ちたときに、原因を分けられるように）
6. VS Code を使っているなら、`uv run python tools/ide_setup.py` を流し直す

## 外の部品が、そのままでは合わないとき

上から順に試す。

1. **設定で変える**（`FreeRTOSConfig.h`、wolfSSL の `./configure` の指定）
2. **つなぐ層で合わせる**
3. **直っている版に上げる**
4. **別の部品に替える**
5. どうしても直すとき（種類 D）

**2 の実例**：FreeRTOS の Linux 版は、1 ms ごとの合図で、待たされている読み書きを中断する。そのままだと、カウンターの保存が途中で失敗しうる。本体の `port.c` を直すこともできたが、つなぐ層の `ContinueInterruptedCalls` で、中断した読み書きを続ける設定を足した。本体を直していたら、版を上げるたびに、同じ直しを手で入れ直すことになる。

### どうしても直すとき（種類 D）

まだ起きていない。起きたら、始める前にオーナーの承認をもらい、次の形にする。

- 本体を直に書き換えず、**差分のファイル**を `docker/patches/` に置き、イメージを作るときに当てる。もとの版と、直した所が分かれて残る
- 差分ごとに、理由・当てる版・外す条件（公式のどの版で直るか）を書く
- 差分は、直しに要る行だけにする。整形やリファクタリングをしない
- 直した動きを確かめるテストを、同じ PR に入れる
- 脆弱性の検査では、差分の部分が調べられないことを、残るリスクに書く
- 公式に報告するか、ライセンスの条件（配るときのソースの公開など）を満たすかを、オーナーと確かめる
