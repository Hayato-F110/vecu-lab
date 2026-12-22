# 引き継ぎ（今の状態だけを書く）

最終更新：2026-12-22 18:19

## いまの状態

- スプリント1（12/22〜12/23）の1日目が終わった。ゴールは [backlog.md](backlog.md)、今日の記録は [devlog/2026-12-22.md](devlog/2026-12-22.md)
- 完了：DTE-6〜DTE-10・DTE-24
- 進行中：
  - DTE-11：残りは、テストが通った行と分岐の計測（[PR #7](https://github.com/Hayato-F110/vecu-lab/pull/7)）だけ。CI の設定を変えるので、オーナーがマージする
  - DTE-12：設計判断の説明の下書きが、手元のブランチ `feature/DTE-12-sprint1-retro` にある（まだ push していない）
  - DTE-23：学習マニュアル（PDF・PowerPoint）、図の元、README は main に入った。スプリントの入れ先をオーナーが決めたら完了にする

## 次にやること（12/23）

1. PR #7 がマージされたら、DTE-11 の証拠の表に完了条件4を足して、完了にする
2. DTE-12：設計判断の文書に図を足して main に入れる。スプリント1の完了条件5つを確かめ、ふりかえり（`/design-decisions`・`/retro`）をする
3. スプリント2（12/24〜）の課題をオーナーと決める

## オーナーの作業

- PR #7 のマージ（GitHub の画面で「Merge pull request」）
- DTE-23 をスプリント1に移すかを決める
- DTE-21 の前に、MATLAB Online を無料で使えるかの確認と登録

## つまずき防止

- Docker Desktop が止まっていたら `docker desktop start`
- Git Bash は、コマンドの `/` で始まるパスを Windows のパスに書き換える。コンテナに渡すパスは `/` で始めない
- Jira の優先度は DTE の画面に欄がないが、道具からは設定できる
- Hook `protect-secrets` は、Python の `import secrets` を秘密情報のフォルダと取り違えて止めることがある。編集の道具で直せば通る
- 文書の Mermaid の図を直したら、[diagrams/](diagrams/README.md) の同じ図も直す
