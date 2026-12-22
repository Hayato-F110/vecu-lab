# 引き継ぎ（今の状態だけを書く）

## いまの状態

- スプリント1（12/22〜12/23）は開始済み。課題は DTE-6〜DTE-12。ゴールは [backlog.md](backlog.md)
- 最初の PR は main に入った（[PR #1](https://github.com/Hayato-F110/vecu-lab/pull/1)）
- GitHub の設定は、main を守るルール（PR と `ci-ok` の成功を必須にする）・code scanning・`dependencies` ラベルまで入れた。部品の更新は `.github/dependabot.yml`

## 次にやること

1. DTE-6〜DTE-11：完了条件ごとの証拠を課題のコメントに書いて、完了にする
2. DTE-12：設計判断の説明とふりかえり
3. DTE-23：学習マニュアル（スプリント2）

## オーナーの作業

- `.github/workflows/` を含む PR のマージ（GitHub の画面で行う決まり）
- DTE-21 の前に、MATLAB Online を無料で使えるかの確認と登録

## つまずき防止

- Docker Desktop が止まっていたら `docker desktop start`
- Git Bash は、コマンドの `/` で始まるパスを Windows のパスに書き換える。コンテナに渡すパスは `/` で始めない
- Jira の優先度は DTE の画面に欄がないが、道具からは設定できる
