# 引き継ぎ（最終更新：2026-12-31 10:55。スプリント5の2日目の途中。5時間の使用量の上限で中断）

スプリント5は 2027-01-02 23:30 まで（76ポイント）。作業場所は `.claude/worktrees/` の下。
順番：DTE-79 → 73 後半 → 68 → 74。並行して 64 → 61（80 は完了）。DTE-74 は、バックログへ戻る見込みとオーナーに伝えてある。ゴールは変えない。

## オーナーが決めたこと（2026-12-31）
- 安全計画は、3つ（認めない理由を先に読む・兼務をやめる条件・規格の本文で確かめていないこと）を足して承認。反映済み。
- 構想（DTE-81）ができるまで**待つ**のは、安全の目標・守り方を変える、外からの入力を足す、機能を足す課題。**進めてよい**のは、ECU の中の作りを変える課題（DTE-73・79 など）。増えたやり取りは、脅威の分析と安全分析に入れる。
- NvM.c は、保存を別のプロセスに任せる形（案 A）で作り直し、スプリント5に入れる。スレッドとアトミックは、環境に依存するので使わない（規約に足す）。
- `_Static_assert` を使わない（DTE-73 の後半で直す）。全部の部品を ASIL B として扱う。
- サイバーセキュリティ計画への指摘21件は、DTE-61 で直す。
- 規格の全文の写しは開かない。ライセンスのある資料と、自分の言葉の要約だけを使う。

## 課題ごとの状態
### DTE-80（安全計画）：完了（PR #116 をマージ、4bfb0fe）
- 作業場所とブランチは片付けた。一時ファイルの控えは `tmp/dte80-1231/`。DTE-64 と 79 のブランチには、これからこの main を取り込む（対応表の件数と安全計画が変わった）。

### DTE-79（保存を別のプロセスに）：実装は終わり。検査の失敗を直す途中
- 作業場所 DTE-79、feature/DTE-79-save-process、先頭 ae4694c（途中の控え。検査の失敗が残ったままコミットし、push 済み。PR はまだ）。設計とテストの一覧は、その作業場所の `docs/test-plans/DTE-79.md`。
- 済んだこと：C の書き直し、テスト、スレッドを断る検査（決まり42）、要求（SWR-024・047・048）、設計、脅威の分析（AP-027・028）、対応表の一部、守りの外し方（`tests/mutation/mutants.py`。まだ流していない）、`tools/vecugen/reserved.py`。
- 単体テストは33件とも合格（直したコードで）。
- `tmp/static1.txt` の結果（終わり）：OK は cppcheck・mypy・ruff・FreeRTOS の版（ビルドと単体）。**NG は c-includes・c-rules・clang-format・MISRA（ecu_a・ecu_b）**。中身はまだ読んでいない。そのファイルで読んで直す。
- 裏で流していた2つの結果は、終わっていれば読める：`tmp/static1.txt`（静的な検査と FreeRTOS の版）、`tmp/integ2.txt`（`test_save_process.py` と `test_slow_save.py`。終わり：43件とも合格）。最後の行に `exit` がなければ、終わっていない。
- `tmp/py-r2.txt`（tests/ci・docs・gen）：30件失敗。外し方と `reserved.py` を直す**前**の結果なので、流し直してから直す。
  - `test_mutation_texts`・`test_reserved_names`：直したので、通る見込み（未確認）
  - `test_generated_code_follows_include_rules`（18件）：原因は未調査
  - `test_code_excerpts`・`test_diagrams`・`test_safety_goals`（3件）・`test_standard_mapping`（件数、攻撃の道筋、8進数の定数）・`test_refactoring_results`（2件）：文書とコードを変えたことによる見込み。1件ずつログを読む
- 残り：
  1. 上の失敗を直す。文書の残り：`docs/coverage-gaps.md`、`docs/refactoring-2026-12-23.md`、`docs/timing.md`（測り直し）、`docs/test-plans/DTE-79.md`（別ファイルに分けた `NvM_Process.c`・`NvM_Lock.c`、規約の番号は 42 で `03-coding.md` にある）、`tools/c_rules_forms.py` の atomic の注釈
  2. 守りを外す確かめ。待つ時間（5秒）と、終わりを待つことは、手で1回ずつ外す
  3. コミット → 全体の検査 → `/code-review`（2回まで、裏の担当）→ PR → 完了条件の表

### DTE-64（安全分析）：feature/DTE-64-safety-analysis、先頭 6ee6f97（push 済み）
- 残り：main の取り込み、安全計画との照らし直し、脅威の番号（SA-022・034・036）、部品の数の違い（08 は15、安全分析は14）の理由、作っていない別の Claude の確認、全体の検査、`tmp/pr64.md` の仕上げ、PR（マージはオーナーが決める）。DTE-79 の保存のプロセスも、安全分析に入れる。

### DTE-73 の後半：作業場所 DTE-73-forms、feature/DTE-73-c-forms、3ee24e5
- 製品の C 19か所とテストの C から `_Static_assert` をなくす。`docs/standard/03-c-rules.md`（このブランチだけにある）に、その規約と、並行処理の規約（DTE-79 の決まり42）を入れる。

### そのほか
- DTE-61：64 のあと。サイバーセキュリティ計画の指摘21件もここで直す。DTE-68：設計は承認済みで、73 のあと。DTE-74：未着手。

## 次にすること（この順）
1. DTE-79 のブランチに main を取り込む。
2. DTE-79 を完了まで進める。待つ間に DTE-64。
3. DTE-73 の後半 → 68。
4. 1日の終わりに `/end-day`（今日の devlog と作業時間は、まだ書いていない）。

## つまずき防止
- Hook `protect-secrets` は、Bash の文の中の「bench」に「.key」をつなげた綴りを、鍵のファイルと見て止める。テストでは `bench.key_for(...)` を使う。
- `tmp/integ.sh` は、引数を足しても結合テストの全部が流れる。pytest を直接使う。静的な検査だけなら `tmp/static.sh`（どちらも DTE-79 の作業場所）。
- `ecu-sec-*` のコンテナは、別のプロジェクトのもの。
