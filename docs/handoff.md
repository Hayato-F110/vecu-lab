# 引き継ぎ（今の状態だけを書く）

最終更新：2026-12-23 23:31

## いまの状態

- スプリント3（〜2026-12-27 23:00）の途中。終わった課題：DTE-18・28・29・30・36・37・38
- 課題の PR で開いているものはない。したことと失敗は [2026-12-23 の記録](devlog/2026-12-23.md)
- 途中のブランチ（すべて push 済み。作業場所は `.claude/worktrees/<課題キー>`）

| 課題 | ブランチ | 状態 |
| --- | --- | --- |
| DTE-19 | `feature/DTE-19-freertos`（8a5df22） | 作り終わった。レビュー1回目（上限2回）の指摘1件を直すところ |
| DTE-31 | `feature/DTE-31-generator-refactoring`（e7647d6） | 設計案は承認済み。確かめる道具とテスト65件まで。土台は 10a5d44 |
| DTE-20 | `feature/DTE-20-rust-parser`（b20e8eb） | 下書きだけ。**ビルドもテストもしていない**。土台は 970af59 |
| DTE-21 | なし | 体験版が使える。設計案はこれから |

## 次にやること

1. **DTE-19**：`tools/vecugen/model.py` に処理の数の上限（8）を足し、ECU ごとの Runnable の合計が超えたら設定の誤りにする。`Bsw.h` の `OS_MAX_TASKS` と比べるテスト（`tests/gen` の `test_message_limit_matches_c_code` と同じ形）と、`docs/standard/04-config-and-generator.md` の説明も足す → `docs/os-comparison.md` に RTOS の選定理由の節を足す（完了条件5。課題のコメント）→ `check.sh` 全体 → `mutate.py os` → 2回目のレビュー → PR（下書きは作業場所の `tmp/pr19.md`）→ マージ
2. **DTE-21**：設計案を作り、オーナーの承認をもらう。体験版は30日なので、期限のない課題より先にする
3. **DTE-31**：main を取り込む → `config/c_rules.yaml` → `tools/check.sh` への組み込み → `03-coding.md` → 生成器の直し。文書の「手書きの関数69個」は、道具で数えた67個と違うので確かめる
4. **DTE-20**：DTE-19 のマージのあとに main を取り込む。解析を切り出す前の入力の一式と、足す前の行数・イメージの大きさ・CI の時間を先に測る。案の D7 と違う点（長さの誤りでも番号を返す）を文書に書く
5. DTE-32・33・39・34・35、最後に DTE-22
6. スプリント4の計画で決める：DTE-40（処理ごとの実行時間を測る。DTE-19 のあと）

## オーナーが決めたこと（スプリント3）

- 整備のたびに、両方の ECU の更新専用の鍵も新しくする（DTE-38）
- 生成した C は書き換えない。直すのは生成器とテンプレートだけ。C の書き方の決まり4つは、テストの C に当てない（DTE-31）
- 規格には「準拠」と書かず「対応づけ」と書く。ISO 26262・ISO/SAE 21434 は、無料で確かめられた範囲だけ（DTE-32）
- DTE-21 は、スプリント3の間に30日の体験版で行う

## MATLAB の体験版（2026-12-23 に、コマンドで確かめた）

- 個人の PC に R2026b。使う権利を確かめたもの：MATLAB・Simulink・Stateflow・MATLAB Coder・Simulink Coder・Simulink Test・Simulink Coverage
- Simulink Copilot は開ける（オーナーが画面で確かめた）。MATLAB Copilot は入っているが、開けるかは確かめていない
- Embedded Coder は使う権利がない（問い合わせ中）。使えなければ、Stateflow のモデルと手書きの C を比べる（[進め方](matlab-trial.md)）
- 期限の日は確かめていない。30日なので、2027-01-21 ごろまでに、図と結果を画像とテキストで残す

## オーナーの作業

- Embedded Coder の返事が来たら、Claude に伝える

## つまずき防止

- Docker Desktop が止まっていたら `docker desktop start`
- コンテナの `build/` は、手元のフォルダとは別の領域。コンテナから手元に渡すファイルは `tmp/` に書く
- Git Bash は、コマンドの `/` で始まるパスを Windows のパスに書き換える。コンテナは、その課題の作業場所の中で流す
- `tests/gen` をコンテナで単独で流すときは `-e PYTHONPATH=tools` を付ける
- PR の説明のファイルは、`gh pr create` とは別のコマンドで先に作り、絶対パスで渡す
- 週1回の脆弱性の検査（`audit.yml`）は、時刻で自動に起動する（12/24 に確認）。予定より数時間遅れることがある
- 文書の Mermaid の図を直したら、[diagrams/](diagrams/README.md) の同じ図も直す
