# 引き継ぎ（今の状態だけを書く）

## いまの状態

- スプリント1（12/22〜12/23）は開始済み。課題は DTE-6〜DTE-12。ゴールは [backlog.md](backlog.md)
- `Hayato-F110/vecu-lab` の main は README だけ。中身は最初の PR（ブランチ `feature/DTE-6-first-import`）で入れる
- `/code-review` 1回目の指摘11件は直した。上限は2回
- GitHub の設定は、main がなくても入れられるものを前のプロジェクトから引き継いだ

## 次にやること

1. DTE-6〜DTE-11：最初の PR を出し、CI が緑になることを確かめる
2. DTE-11：main に入ったあと、残りの GitHub の設定（main を守るルール、code scanning、dependabot）を入れる
3. DTE-12：設計判断の説明とふりかえり
4. DTE-23：学習マニュアル（スプリント2）

## オーナーの作業

- `.github/workflows/` を含む PR のマージ（GitHub の画面で行う決まり）
- DTE-23 を「DTE Sprint 2」に入れる
- DTE-21 の前に、MATLAB Online を無料で使えるかの確認と登録

## つまずき防止

- Docker Desktop が止まっていたら `docker desktop start`
- Git Bash は、コマンドの `/` で始まるパスを Windows のパスに書き換える。コンテナに渡すパスは `/` で始めない
- Jira の優先度は DTE の画面に欄がないが、道具からは設定できる
