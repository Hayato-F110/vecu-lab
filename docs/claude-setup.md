# Claude Code の設定（`.claude/`）

前のプロジェクト（ecu-sec-3tier）から写し、このプロジェクトに合わせて直したもの。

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
| `guard-delete`・`guard-settings-stash`・`guard-no-verify` | 消す操作に確認を出す。設定の退避・検査の飛ばしを止める |
| `guard-commit`・`review-before-pr`・`guard-merge-head` | 検査なしのコミット、レビューなしの PR、テストした版と違うマージを止める |
| `guard-jira-fields`・`guard-done-evidence` | 担当者・親・優先度・ポイント・期限の抜けと、スプリントへの投入、証拠の表なしの完了を止める |
| `guard-long-foreground`・`guard-inline-backslash` | 長い処理を裏に回す（検査をパイプにつなぐもの・`sleep` のくり返しは止める。裏で流すときも、上限のない `sleep` のくり返しは止める）。Windows で壊れる書き方を止める |
| `format-and-lint` | 編集の直後に、C は clang-format、Python は ruff をかける |
| `answer-first`・`answer-in-final` | 途中に届いた質問に、先に、最後の返答で答えさせる |
| `japanese-reply`・`plain-terms`・`link-paths` | 日本語、用語の説明、開けるリンク |
| `no-idle-stop`・`wait-needs-next` | 進められる作業があるのに止まらせない |
| `main-checkout-stale`・`leftover-changes`・`save-agent-report` | 古い作業場所を知らせる。マージ済みと同じ中身の、未コミットの残りを知らせる。サブエージェントの報告を残す |

`guard-long-foreground` が見つけられない、終わらない待ち：スクリプトのファイルの中のくり返し、`sleep` を使わない待ち、終わらないコマンドそのもの、二重引用の中の `$(…)` に書いたくり返し、`echo '…' | bash` やヒアストリング（`<<<`）でシェルに渡す文、`1`・`true` 以外のいつも真の条件の `for`。`while`・`until` は、中で回数を数えていても、`while read` でファイルを最後まで読むだけでも止める（`timeout` で包むか、`for` に書き直す）。表で流す `sh -c '…'` の中の待ちは、長い命令として裏へ回すときだけ見る。

課題キー・Jira の欄の ID は `.claude/hooks/project.json`。Hook が共通で使う部品は `hook-io.mjs`（入力と会話の記録の読み取り）・`pr-command.mjs`・`inert-text.mjs`。

## 前のプロジェクトから変えたこと

| 変えたもの | 内容 |
| --- | --- |
| 外した | `guard-aws-cost`、スキル `aws-session`、サブエージェント `aws-cost-reviewer`、AWS・Terraform・npm・Alembic の権限（使わないため） |
| 直した | 「コードの場所」（`ecu_a/`・`bsw/` など）、「長い処理」（`cmake --build`・`ctest`・`docker compose run`）、課題キー |
| 書き直した | `format-and-lint`、スキル `sec-check`、サブエージェント `security-reviewer` |
| 足した | 権限：`keys/` を読ませない |

## 分かっている誤検知

`protect-secrets` は、コマンドの文の中に、守る対象のファイル名が**文章として**あるだけでも止める（例：ヒアドキュメントで `.gitignore` を作る）。ファイルは書き込みの道具で作れば通る。Bash では、`python` に直接渡すコードの変数（`bench.key`）と、`grep` に引用符でくくって渡す探す文字（`'\.key'`）は、止めない。残る誤検知と見逃しの一覧は、`protect-secrets.mjs` の先頭にある。

Hook のテスト：`node --test tests/hooks/*.test.mjs`
