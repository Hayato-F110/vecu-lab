# 引き継ぎ（2026-12-28 の午後の時点）

スプリント4の1日目の途中。全体の期限は 2026-12-29、スプリント4は 12/29 23:00 まで。main は d629c37（PR #86 まで）。DTE-55 は完了。

## 作業中のブランチ

| ブランチ | 作業場所 | 状態 |
| --- | --- | --- |
| `feature/DTE-40-timing` | `.claude/worktrees/DTE-40` | レビューの指摘3件を直し、測り直した値で文書を替えた。main も取り込んだ。全体の検査が通ったら push して PR を出す（説明は `tmp/pr-DTE-40-1228.md`）。**レビューのあとにコードを直したので、マージはオーナーが決める** |
| `feature/DTE-32-mapping-tables` | `.claude/worktrees/DTE-32` | 対応表と、15章の順に書き直した脅威の分析をコミットした。残りは、レビュー1回・全体の検査・PR・Jira の証拠の表 |
| `feature/DTE-57-iso9001` | `.claude/worktrees/DTE-57` | IATF 16949 の一覧に、土台の ISO 9001:2015 の56件を足した（オーナーの承認で5→8ポイント）。残りは、レビュー1回・PR・対応表 |

測定（`tools/timing.sh`）は、ほかの処理を流さずに行う。同時に流した回は、約 29 ms の外れ値が出たので使っていない。Git Bash から流すときは `MSYS_NO_PATHCONV=1` を付ける。

## 残る課題

DTE-40 → DTE-32 → DTE-57（IATF 16949 の対応表の下書きは、元の場所の `tmp/worktree-DTE-55-1228/map2/iatf-16949.csv`、103件。ISO 9001・ISO 26262・MISRA C・CERT C はこれから）→ DTE-33 → DTE-34 → DTE-35。最後にエピック DTE-1・2・5 を閉じる。

## オーナーに頼むこと

- 脅威の点数の確かめ（DTE-32）：[安全とセキュリティ](standard/06-safety-and-security.md)の「影響」「攻撃のしやすさ」「リスクの値」
- DTE-40 の PR のマージの判断
- DTE-33：`.github/workflows/` の PR を GitHub の画面でマージ、リリースの承認
- DTE-34：スライドの構成案の承認。DTE-35：次の案を3つから選ぶ
- CLAUDE.md の置き場所の一覧に `tests/timing/` を足すか
- `tmp/` の片付けの承認（ふりかえりのとき）
