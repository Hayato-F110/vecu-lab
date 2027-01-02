# Claude Code の設定（`.claude/`）

Claude Code に決まりを守らせるための、Hook・スキル・サブエージェント・権限の説明。流用するときは、作業項目のキーと欄の ID（`project.json`）、守るフォルダの名前（`protect-secrets.mjs`・`review-before-pr.mjs`）、長い処理の一覧（`guard-long-foreground.mjs`）、検査の命令の一覧（`guard-commit.mjs`。コミットとのつなぎ方を見るので、すぐ終わる検査も入り、長い処理の一覧とは中身が違う）、ブランチの名前の形（`review-before-pr.mjs`）、`CLAUDE.md` の見本の PR の URL を、自分のプロジェクトに合わせる。

## Hook（決まりを機械で守らせる仕組み）

```mermaid
flowchart LR
    c["Claude が<br/>道具を使う"]:::main --> pre{"使う前の Hook<br/>鍵・削除・<br/>コミット・PR"}:::warn
    pre -->|決まりに反する| stop["止めて<br/>理由を返す"]:::ng --> c
    pre -->|よい| run["実行"]:::ok --> post["使った後の<br/>Hook<br/>整形と検査"]:::main
    post --> reply{"返答の前の<br/>Hook<br/>日本語・用語"}:::warn
    reply -->|抜けがある| c
    reply -->|よい| owner["オーナーに届く"]:::ok
    classDef main fill:#d9e8f7,stroke:#1a1a1a,color:#1a1a1a
    classDef warn fill:#fde8d7,stroke:#1a1a1a,color:#1a1a1a
    classDef ok fill:#dcefe0,stroke:#1a1a1a,color:#1a1a1a
    classDef ng fill:#fbdada,stroke:#c81414,color:#1a1a1a
```

| Hook | すること |
| --- | --- |
| `protect-secrets` | 鍵・`.env` などに触る操作と、秘密の文字列の書き込みを止める |
| `guard-delete`・`guard-settings-stash`・`guard-no-verify` | 消す操作に確認を出す（リモートのブランチの削除は出さない。GitHub の画面や手元から戻せるため。残るリスク：手元にも PR にもないブランチは戻しにくい。`main` は GitHub の決まりで守る）。設定の退避・検査の飛ばしを止める |
| `guard-commit`・`review-before-pr`・`guard-merge-head` | 検査なしのコミット、レビューなしの PR、テストした版と違うマージを止める。`gh pr create` と同じコマンドで先に切り替え・コミットをしたもの、作成が2つ以上あるもの、場所かブランチが実行するまで分からないものも止める（確かめる差分が決まらないため） |
| `guard-jira-fields`・`guard-done-evidence` | 担当者・親・優先度・ポイント・期限・開始日の抜けと、スプリントへの投入、証拠の表なしの完了を止める |
| `guard-long-foreground`・`guard-inline-backslash` | 長い処理を裏に回す（`/code-review` は、会話の本体で呼ぶと止め、裏の担当に任せる書き方を示す。検査をパイプにつなぐもの・`sleep` のくり返しは止める。裏で流すときも、上限のない `sleep` のくり返しと、`&` で始めて `wait` で待たない長い処理は止める）。Windows で壊れる書き方を止める |
| `format-and-lint` | 編集の直後に、C は clang-format、Python は ruff をかける |
| `answer-first`・`answer-in-final` | 途中に届いた質問に、先に、最後の返答で答えさせる |
| `japanese-reply`・`plain-terms`・`link-paths` | 日本語、用語の説明、開けるリンク |
| `no-idle-stop`・`wait-needs-next` | 進められる作業があるのに止まらせない |
| `main-checkout-stale`・`leftover-changes`・`save-agent-report` | 元の場所（Hook が動くフォルダ）の main が古いことを知らせる。マージ済みと同じ中身の、未コミットの残りを知らせる。サブエージェントの報告を残す |

`guard-long-foreground` が見つけられない、終わらない待ち：スクリプトのファイルの中のくり返し、`sleep` を使わない待ち、終わらないコマンドそのもの、二重引用の中の `$(…)` に書いたくり返し、`echo '…' | bash` でシェルに渡す文、`1`・`true` 以外のいつも真の条件の `for`。`while`・`until` は、中で回数を数えていても、`while read` でファイルを最後まで読むだけでも止める（`timeout` で包むか、`for` に書き直す）。表で流す `sh -c '…'` の中の待ちは、長い命令として裏へ回すときだけ見る。

作業項目のキー・Jira の欄の ID は `.claude/hooks/project.json`。全部の Hook が使う部品は `hook-io.mjs`（入力と会話の記録の読み取りと、返答を止める Hook に共通の「直す行だけを書き、返答を終える」の文）。`state-file.mjs`（前に見たことの記録）は `leftover-changes` と `main-checkout-stale` が使う。`pr-command.mjs` は `review-before-pr`、`background-reviews.mjs`（裏の担当に任せたレビューの読み取り。理由とテストの一覧は、部品の先頭の説明にある文書）は `review-before-pr` と `guard-long-foreground`、`inert-text.mjs` は `protect-secrets` が使う。`answer-in-final`・`answer-first`・`japanese-reply`・`no-idle-stop` の関数は、ほかの Hook も使うので、変えるときは使う側も確かめる。

コマンドを読む Hook の部品：

| 部品 | すること | 使う所 |
| --- | --- | --- |
| `shell-commands.mjs` | コマンドの文を、命令ごとの語に分ける。引用符・`$( )`・`bash -c "…"` の中も読む。Bash と PowerShell で読み方を変える | `guard-` で始まる Hook のうちコマンドを見るもの全部と、`pr-command.mjs` |
| `git-call.mjs` | 命令の中の git を見つけ、`-C x` のような前の指定を飛ばして、サブコマンドと働く場所を返す | 同上（`guard-inline-backslash` は使わない） |
| `work-place.mjs` | `cd`・`popd` などの移動と、`export` で決めた設定を追い、命令ごとの働く場所を決める。命令の名前だけを取り出す関数もある | `shell-commands.mjs`・`git-call.mjs`・`pr-command.mjs` と、`guard-commit`・`guard-delete`・`guard-inline-backslash`・`guard-long-foreground` |
| `inert-text.mjs` | 実行されないと確かに読めた文だけを外す。読めなければ、全部を調べる側に残す | `protect-secrets` だけ。読み違いが秘密情報の見逃しになるので、上の部品と混ぜない |
| `markdown-table.mjs` | 文の中の表を見つけ、行をセルに分ける（セルの中の `\|` も読む） | `guard-done-evidence`・`guard-merge-head` |

`settings.json` で `"onFailure": "block"` を付けた Hook は、時間切れや中のエラーのときにも、操作を止める（付けないと通る。[公式の文書](https://code.claude.com/docs/en/hooks)、2026-12-27 に確認）。`review-before-pr` には付けていない。`gh pr create` のほかのコマンドも全部この Hook を通り、時間切れで止めるとふだんの作業も止まるため。残るリスク：git が15秒答えないと、レビューなしの PR を通す。マージの前に、PR の説明のレビューの記録で気づける。

## スキル（決まった手順）

| スキル | 使うとき |
| --- | --- |
| `start-day`・`end-day` | 1日の始めと終わり。引き継ぎ・Jira・作業の記録をそろえる |
| `story` | 作業項目を1つ進める。設計案、承認、テスト、実装、確かめの順 |
| `design-decisions`・`retro` | スプリントの最終日。設計判断の説明と、ふりかえり |
| `sec-check` | 秘密情報・入力の検証・権限・依存関係を確かめる |
| `whats-new` | Claude Code の新機能を、公式の変更履歴で調べる |
| `away` | オーナーが離席する間に、承認の要らない作業を進める |

## サブエージェント（読むだけの確認担当）

| 名前 | 見るもの |
| --- | --- |
| `security-reviewer` | 暗号・認証・鍵・入力の境界に関わる変更。脅威・対策・残るリスク・鍵の手順の文書を変えたとき。PR を出す前 |
| `test-plan-reviewer` | テストの一覧と、要求・テストのコードの突き合わせ。承認をお願いする前と、承認のあとに変えた PR を出す前 |
| `general-purpose`（もとからある汎用の担当） | 変えた文書すべて（CLAUDE.md「進め方」の、文書のレビュー）。PR を出す前 |

## 権限（[settings.json](../.claude/settings.json)）

| 分け方 | 例 | 理由 |
| --- | --- | --- |
| `deny`（断る） | 鍵と環境変数のファイルを読む、強制 push、main へ直接 push、リポジトリの公開範囲の変更 | 取り消せないか、秘密が漏れる |
| `ask`（確認を出す） | ファイルの削除と、手元のブランチの強制の削除（リモートの枝は、Git で元に戻せるので出さない） | オーナーの承認が要る |
| `allow`（聞かずに行う） | テスト・ビルド・Git の状態を見る操作 | 毎回聞くと、作業が進まない |

## 作らなかった Hook：5時間の使用量の知らせ

5時間の使用量が80%を超えたことを、Claude に自動で知らせる Hook は作っていない。Claude が使用率の数字を受け取る方法が、VS Code の拡張では見つからなかったため。**これまでどおり、オーナーが画面の使用量を見て、80%を超えたら Claude に知らせる**。知らせを受けたら、Claude は新しい大きな作業を始めず、今の作業をコミット・PR にして引き継ぎを更新する。

Claude Code 2.1.358・Windows で確かめたこと：

| 調べた所 | 結果 |
| --- | --- |
| Hook への入力（[公式の資料](https://code.claude.com/docs/en/hooks)） | 使用率の数字が渡るという記載を見つけられなかった |
| ステータスライン（画面の下に情報を出す小さなプログラム。[公式の資料](https://code.claude.com/docs/en/statusline)） | 使用率 `rate_limits.five_hour.used_percentage` が渡る。VS Code の拡張で動くかは、書いていない |
| VS Code の拡張で、ステータスラインが動くか | 動かなかった。Git に入らない自分用の設定に、5秒ごとに時刻と使用率をファイルに書く設定を入れ、新しい会話で返事を1回受け取ったが、一度も呼ばれなかった。同じスクリプトを手で流すと、ファイルに書けた |
| 会話の記録のファイル | 使用率の欄がなかった |

確かめていないこと：同じ設定が、ターミナルの Claude Code で動くか。

作り直すきっかけ：拡張でステータスラインが動くようになったとき、または Hook への入力に使用率が入ったとき（`/start-day` の新機能の確認で気づける）。

## 分かっている誤検知

`protect-secrets` は、コマンドの文の中に、守る対象のファイル名が**文章として**あるだけでも止める（例：ヒアドキュメントで `.gitignore` を作る）。ファイルは書き込みの道具で作れば通る。Bash では、`python` に直接渡すコードの変数（`bench.key`）と、`grep` に引用符でくくって渡す探す文字（`'\.key'`）は、止めない。残る誤検知と見逃しの一覧は、`protect-secrets.mjs` の先頭にある。

Hook のテスト：`node --test tests/hooks/*.test.mjs`
