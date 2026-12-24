# 引き継ぎ（今の状態だけを書く）

最終更新：2026-12-24 20:03

## いまの状態

- スプリント3（〜2026-12-27 23:00）の2日目が終わった。**残りは8件・42ポイント**
- PR が2つ開いている。どちらも、最後に見たとき CI は実行中（`check` と `mutation` 2つ。ほかは合格）

| 順 | 課題 | 内容 | ポイント | 状態 |
| --- | --- | --- | --- | --- |
| 1 | DTE-31 | リファクタリング（58個のうち15個が済） | 13 | 進行中。①は PR #55、②は手元 |
| 2 | DTE-40 | 処理ごとの実行時間と、10 ms に対する割合を測る | 3 | 設計案の承認待ち（期限 12-26） |
| 3 | DTE-32 | 車載の規格との対応の一覧表 | 8 | 進行中（CERT C の写しは PR #56）。残りは設計案の承認待ち |
| 4 | DTE-33 | 品質保証の論証 | 5 | 設計案の承認待ち |
| 5 | DTE-45 | Simulink のモデルから C を生成して比べる | 3 | 設計案の承認待ち。DTE-35 の前 |
| 6 | DTE-34 | 報告用のパワーポイント | 5 | 設計案の承認待ち（DTE-40 の結果も入れる） |
| 7 | DTE-35 | README・次のプロジェクトの案・引き継ぎ | 3 | 設計案の承認待ち |
| 8 | DTE-22 | 設計判断の説明・ふりかえり・全体の完了条件の決定 | 2 | 最終日（12/27）に行う |

途中の作業場所（`.claude/worktrees/` の下）

| 作業場所 | ブランチ | 状態 |
| --- | --- | --- |
| `DTE-31` | `feature/DTE-31-generator-refactoring` | 2b95ff8。push ずみ（[PR #55](https://github.com/Hayato-F110/vecu-lab/pull/55)） |
| `DTE-31-c` | `feature/DTE-31-handwritten-c` | 57bd2a4。**push はまだ** |
| `DTE-32` | `feature/DTE-32-cert-c-reference` | 1ac6702。push ずみ（[PR #56](https://github.com/Hayato-F110/vecu-lab/pull/56)） |

## 次にやること

1. **PR #56**（文書だけ）：[CI](https://github.com/Hayato-F110/vecu-lab/actions/runs/51570051426) が緑なら Claude がマージし、ブランチと作業場所を片付ける。DTE-32 は一部だけなので、完了にしない
2. **PR #55**（①）：[CI](https://github.com/Hayato-F110/vecu-lab/actions/runs/51570069158) が緑なら、CI の結果を `tmp/ci-f619fee.txt` と同じ形で抜き出し、`python tmp/fill_pr31.py 51570069158 <抜き出したファイル>` で説明（`tmp/pr31-final.md`）を作って反映する。最後のレビューのあとに直しがあるので、**マージはオーナーに伺う**
3. **②（手書きの C）**：全体の検査（`tools/check.sh`）→ `tools/coverage.sh` で [coverage-gaps.md](coverage-gaps.md) が今のコードと合うかを確かめる → push。PR は①のマージのあと、main を取り込んでから
   - 説明の下書きは `tmp/pr31-2.md`、壊し方の前後の表は `python tmp/mutant_table.py`（消えた壊し方は0件）
   - ①のマージのあとに行うこと：`config/c_rules.yaml` の `remaining` を消す。`memcpy`・`memset`・`strcpy`・`printf` の戻り値は、捨てる理由を求めない（根拠は CERT C の ERR33-C-EX1）。コメントだけの else を、重なりに数えない。CERT C の表（`tmp/cert2.md`）を標準の5章へ入れる。②の15個の観点を、別の Claude が判定する。レビューは2回まで
4. ②が終わったら、実績から DTE-31 の見積もりを出し直す。残る③④が多く、13ポイントに収まらない見込み。スプリント3から外す課題の案もオーナーに見せる
5. 設計案6つ（作業場所 `DTE-31` の `tmp/plan-DTE-*.md`）の承認。1つずつ説明する。DTE-40 から
6. DTE-50 のスプリントを決めてもらう（おすすめはスプリント4）
7. DTE-31 の Jira の説明にある「今の状態」の表を、11個から15個に直す
8. 片付け（12/27 の `/retro` で承認をもらう）：stash `DTE47-ff-1`、元の場所の `tmp/from-worktree-*`、`tmp/` に取った規格の本文らしい写し2つ（`from-worktree-DTE-48-1224/dte32-gh/` の `mofn.yaml`・`rhyme.md`。使わない）、空のフォルダ `.claude/worktrees/DTE-48`

## オーナーが決めたこと（スプリント3）

- 整備のたびに、両方の ECU の更新専用の鍵も新しくする（DTE-38）
- 生成した C は書き換えない。直すのは生成器とテンプレートだけ。C の書き方の決まり4つは、テストの C に当てない（DTE-31）
- 規格には「準拠」と書かず「対応づけ」と書く。ISO 26262・ISO/SAE 21434 は、無料で確かめられた範囲だけ（DTE-32）
- DTE-21 は、スプリント3の間に30日の体験版で行う
- Simulink のモデル（`.slx`）はリポジトリに入れない。入れるのは、作るスクリプト・画像・CSV（DTE-21）
- ECU では Rust を使わない。比べるための試験だけに入れる（DTE-20）
- 基本は C。外から来たデータを最初に読み解く新しい部品だけ、条件がそろえば Rust。今ある C は書き直さない（DTE-20）
- 新しい版の知らせは、木曜 13:23（日本時間）に動かす（DTE-43）
- 裏で流すときも、上限のない待ちは止める。`while` の中で回数を数える形も止める（DTE-44）
- DTE-45 をスプリント3に入れ、DTE-35 の前に終える
- DTE-49 をスプリント3に入れ、DTE-31 の前に終える
- 58個（PR と観点の組み合わせ）は、初見の第3者が達成を判断できる形にする。課題は分けず、DTE-31 で全部終わらせる（DTE-31）
- 守りを外す確かめは2つに分け、CI で同時に流す（DTE-31）
- CERT C の原文の写しを、GitHub でも公開する（DTE-32）
- 対応の一覧表の骨組み：ISO/SAE 21434 は要求の番号118件、Automotive SPICE は109件、開発で使う AI は別の表（DTE-32）

## MATLAB の体験版（2026-12-23 に、コマンドで確かめた）

- 個人の PC に R2026b。使う権利を確かめたもの：MATLAB・Simulink・Stateflow・MATLAB Coder・Simulink Coder・Simulink Test・Simulink Coverage
- Simulink Copilot は開ける（オーナーが画面で確かめた）。MATLAB Copilot は入っているが、開けるかは確かめていない
- Embedded Coder は使う権利がない（問い合わせ中）。12/26 までに使えなければ、Simulink Coder で C を生成する（[進め方](matlab-trial.md)）
- 評価版の終了日は 2027-01-22（オーナーが確かめた）。それまでに、図と結果を画像とテキストで残す

## オーナーの作業

- PR #55 のマージの可否と、設計案6つの承認（明日、Claude から伺う）
- Embedded Coder の返事が来たら、Claude に伝える

## つまずき防止

- Docker Desktop が止まっていたら `docker desktop start`
- コンテナの `build/` は、手元のフォルダとは別の領域。コンテナから手元に渡すファイルは `tmp/` に書く
- Git Bash は、コマンドの `/` で始まるパスを Windows のパスに書き換える。コンテナは、その課題の作業場所の中で流す
- `tests/gen` をコンテナで単独で流すときは `-e PYTHONPATH=tools` を付ける
- PR の説明のファイルは、`gh pr create` とは別のコマンドで先に作り、絶対パスで渡す
- 週1回の脆弱性の検査（`audit.yml`）は、時刻で自動に起動する（12/24 に確認）。予定より数時間遅れることがある
- ファジングの要約（digest）は、流す順番で変わる。前後を比べるときは `-shuffle=0` と同じ種を付ける
- `tools/check.sh` は、2つ同時に流さない（本当の時計のテストが、時間切れになる）
- main を取り込んだら、`uv run python tools/ide_setup.py` を流し直す（VS Code の誤った指摘を防ぐ）
- 文書の Mermaid の図を直したら、[diagrams/](diagrams/README.md) の同じ図も直す
