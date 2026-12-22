# 引き継ぎ（今の状態だけを書く）

## いまの状態

- Jira につながった。スプリント1〜3の課題（DTE-6〜DTE-22）を登録済み。ゴールは [backlog.md](backlog.md)
- `.claude/hooks/project.json` の ID は、実際の Jira で確かめた
- スプリント1の中身（標準の骨子、YAML と生成器、2つの ECU の1フレームの疎通、攻撃のテスト）は、手元で動いている
- 公開リポジトリ `Hayato-F110/vecu-lab` は空

## 次にやること

1. DTE-6〜DTE-10：最初の PR（`/code-review` は2回まで）
2. DTE-11：GitHub Actions で同じ検査が通るか確かめる
3. DTE-12：設計判断の説明とふりかえり

## オーナーの作業

- DTE-6〜DTE-12 を「DTE Sprint 1」に入れて開始する
- GitHub の画面で main に最初のコミットを作る（空のリポジトリには PR の相手の main がなく、main への直接の push は deny のため）
- `.github/workflows/` を含む PR のマージ（GitHub の画面で行う決まり）
- DTE-21 の前に、MATLAB Online を無料で使えるかの確認と登録

## つまずき防止

- Docker Desktop が止まっていたら `docker desktop start`
- Git Bash は、コマンドの `/` で始まるパスを Windows のパスに書き換える。コンテナに渡すパスは `/` で始めない
- Jira の優先度は DTE の画面に欄がないが、道具からは設定できる
