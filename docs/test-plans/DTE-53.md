# Hook の守りの見逃しを直す：設計とテストの一覧

Hook（Claude Code が操作の前に自動で流す検査）が、書き方によって見逃す操作を、止めるようにする。
原因は、コマンドの読み方が Hook ごとに別々に書いてあり、読める形が違うこと。読み方を1つの部品にまとめて直す。

## 1. 今の見逃し

今のコードに実際に渡して確かめた。★は、コードを読んで見つけたもので、テストを書いたときに落ちることを確かめる。

| Hook | 見逃す形（代表） | 今の結果 |
| --- | --- | --- |
| `guard-no-verify` | `(git commit --no-verify)`、`git status & git commit -n`、`/usr/bin/git commit --no-verify`、`git --git-dir .git commit -n`、`<<<` のあとの行、`git commit "--no-verify"`、`bash -c "git commit --no-verify"`、省略形の `--no-verif` | 通る |
| `guard-no-verify` | `git commit -mn`（文が「n」のコミット） | 誤って止まる |
| `guard-settings-stash` | `sl x; git stash`、`chdir x; …`、`Push-Location x; …` | 移る前の場所を調べる |
| `guard-settings-stash` | `cd "a b"; git stash`、`Set-Location -Path x; …`、`cd -- x; …` | 場所の名前を読み違える |
| `guard-settings-stash` | `bash -c "cd x && git stash"` | 通る |
| `guard-delete` | `git --namespace x push --force`、`"git" reset --hard`、`"C:/Program Files/Git/bin/git.exe" reset --hard`、`eval "git reset --hard"`、`git push origin "+main"` | 確認が出ない |
| `guard-delete` | `git commit -m "a; rm x"`（文の中の言葉） | 誤って確認が出る |
| `guard-merge-head` | `git --git-dir x push && gh pr merge 1`、`/usr/bin/git push && …` | push を見落とす |
| `guard-merge-head` | 「実施したテスト」の表のセルに `a\|b` がある | コミットを読めない |
| `guard-no-verify`・`guard-delete` ★ | 指定の前で行を続ける形（Bash の `\`、PowerShell のバッククォートのあとに改行） | 通る |
| `guard-delete` ★ | 省略形の `git reset --har`、引用符つきの `git push "--force"` | 確認が出ない |
| 上の4つ | Hook が時間切れになったとき | `guard-settings-stash` のほかは通る |

## 2. 設計

### いちばん大事な条件

**今止まる形を、1つも通さない。** 部品に替える前に、今の動きをテストに固定してから替える（4章の G）。

### 部品

`.claude/hooks/shell-commands.mjs` を作る。次の3つを、ここだけで行う（長さのため、git の前の指定は `git-call.mjs`、場所の移動は `work-place.mjs` に分けて置く）。

| 役割 | 決めること |
| --- | --- |
| 区切りを読む | 引用符・heredoc・`<<<`・かっこ・バッククォート・行の続き・`>`・`<` を読み分け、命令ごとの語の並びにする。Bash と PowerShell で読み方が違うので、道具の名前を必ず受け取る。終わりの行がない heredoc は、捨てずに命令として読む |
| git の前の指定を読む | `-C`・`-c`・`--git-dir`・`--work-tree`・`--namespace`・`--config-env`・`--attr-source` は次の語も飛ばす。`--exec-path` は `=` の形だけが値を取る（git 2.56.1 で確かめた） |
| 場所の移動を読む | `cd`・`chdir`・`sl`・`pushd`・`Set-Location`・`Push-Location` を追う。かっこや別のシェルの中の移動は、外へ残さない。`popd`・`Pop-Location`・`cd -` は1つ前へ戻す。読めないときは「分からない」と返し、Hook は止める |

中の命令の扱い：

- 命令のどの位置にあっても、シェル（`bash`・`sh`・`pwsh`・`cmd /c` など）に渡す文字と heredoc、`eval`・`iex`、`$( )`・バッククォートの中を読む。`docker compose run … sh -c "…"` や `cat <<EOF | bash` も当てはまる
- 中の命令は、外の並びと分けて返す。混ぜると、`guard-commit` が見ている「検査とコミットの間のつなぎ」がずれる
- git・gh は、命令の先頭だけでなく、どの語にあっても見る。`timeout 60 git …`・`xargs git …`・`find -exec git …` を通さないため

### Hook ごとに替えるもの・残すもの

| Hook | 部品に替える | 残す・理由 |
| --- | --- | --- |
| `guard-no-verify`・`guard-settings-stash`・`guard-delete` | 区切り・git の前の指定・場所の移動の全部 | 何を止めるかの判断だけ |
| `guard-merge-head` | 同上 | `gh pr merge` の読み方と、PR の本文の確かめ |
| `guard-commit`・`guard-inline-backslash` | 区切り・git の前の指定・移動の命令の一覧 | 前置きの命令（`xargs`・`env -i` など）の飛ばし方。見る目的が違うため |
| `guard-long-foreground` | 区切り・git の前の指定 | くり返しとパイプの形を見る正規表現。命令1つずつに分けると、形が見えなくなる |
| `pr-command.mjs` | git の前の指定・場所の移動 | `gh pr create` の見分け方。今より狭くしない |
| `protect-secrets`・`inert-text.mjs` | 替えない | 「確実に無害と読めた所だけを外し、読めなければ全部を調べる」役。混ぜると、読み違いが秘密情報の見逃しになる |

### 時間切れ・エラー

`.claude/settings.json` の `guard-no-verify`・`guard-delete`・`guard-merge-head` に `"onFailure": "block"` を足す（`guard-settings-stash` には、もうある）。

- 根拠：[公式の文書](https://code.claude.com/docs/en/hooks)（2026-12-27 に確認）。時間切れと、2 以外の終了コードは、そのままでは通る。`onFailure: "block"` なら止まる。v2.1.295 以降で使える（今は 2.1.358）
- **課題の文との違い**：`guard-delete` は「確認を出す側」とあるが、`onFailure` に選べるのは `continue` と `block` だけ。時間切れのときは**止める**。中のエラーのときは、今と同じく確認を出す

### 長い関数

課題にある13個を、役割で分ける。秘密を守る `readShell`・`copySources` は、先に今の動きをテストで固定してから分ける。分けないものは、理由を `docs/refactoring-2026-12-23.md` の表に書く。

### 採らなかった案

| 案 | 採らない理由 |
| --- | --- |
| 見逃した形を、Hook ごとに1つずつ足す | 同じ穴がほかの Hook に残る。今回の原因そのもの |
| `guard-commit` の読み方を、そのまま全部の Hook で使う | heredoc を捨て、バッククォートを読まないので、今止まる形が通るようになる |
| 外の部品（シェルの構文を読むライブラリ）を入れる | その部品の更新・配布元の乗っ取りが、守りに響く |
| 読めない形は全部止める | 正しいコマンドも止まり、Hook を外したくなる |

## 3. 完了条件とテストの対応

| 完了条件の文 | 確かめるテスト |
| --- | --- |
| 上の形を、1つずつテストに足し、直す前に落ちることを確かめる | B・C・D。Hook の単位で流し、落ちた一覧を PR に書く。A は、部品がない間は必ず落ちるので、証拠に数えない |
| 区切り・git の前の指定・場所の移動の読み方が、共通の部品1つになっている | F-1 |
| 時間切れ・エラーのときに、止める側（`guard-delete` は確認を出す側）になる。公式の文書で、設定の効き目を確かめる | E-1〜E-3。文書は2章 |
| 今のテスト 713件が全部合格する | `node --test tests/hooks/*.test.mjs` の全部と、G |
| 長くて追いにくい関数（`splitCommands`・`readShell`・`copySources`・`segments` など13個）を、役割で分けるか、分けない理由を書く | F-2 |

## 4. テストの一覧

置き場所は `tests/hooks/`。同じ書き方をどの Hook でも試すので、B〜E・G・H は `guard-missed-forms.test.mjs` の1つの表に並べる（E-1 だけ `hooks.test.mjs`）。A と F は `shell-commands.test.mjs`、I は `guard-inner-forms.test.mjs`。

| 番号 | 確かめること |
| --- | --- |
| A-1 | 区切り：`;`・`&&`・`\|\|`・`\|`・`&`・改行・`( )`・`{ }`・`$( )`・バッククォート（二重引用符の中も）。`2>&1`・`&>`・`< ファイル` では切らない。行の続きは1つの命令 |
| A-2 | 引用符・heredoc・ヒアストリング・注釈の中の言葉を、命令とみなさない。`<<<` のあとの行と、終わりの行がない heredoc、`(( 1 << 2 ))` のあとは、命令として読む |
| A-3 | 中の命令：`bash -c`・`-lc`・`-ec`、`pwsh -NoProfile -Command`、`cmd /c`、`eval`、`iex`、`bash <<EOF`、`cat <<EOF \| bash`、`bash <<< "…"`、`docker compose run dev sh -c "…"` |
| A-4 | git の前の指定7つと `=` の形。`"git"`・`git.exe`・場所つき（`/` と `\` の両方）も git とみなす |
| A-5 | 移動の6つの命令と、`-Path`・`-LiteralPath`・`--`・`/d`・空白のある場所・`/c/…`・`~`・`C:\…`（PowerShell）。2回続けた移動、戻る命令、かっこの中の移動 |
| B-1 | `guard-no-verify`：1章の形を止める。`commit`・`push`・`merge`・`pull` の `--no-verify`、`-n`・`-an`・`-anm x`、`--no-gpg-sign` |
| B-2 | `-c commit.gpgSign=false`（大文字・小文字・引用符つき）と、`-c core.hooksPath=…` を止める |
| B-3 | 通す：`git commit -m "--no-verify"`、`-m "-n"`、`-mn`、`-uno`、`git log --grep "--no-verify"`、`git log -n 3`、`git push -n` |
| C-1 | `guard-settings-stash`：移動の命令と `cd "a b"`・`-Path`・`--` ごとに、移った先の `.claude/` の変更で止める。変更のない場所なら通す（リポジトリを2つ作って、実際に動かす） |
| C-2 | `bash -c "cd x && git stash"`、`(cd きれいな場所); git stash`、`Push-Location きれいな場所; Pop-Location; git stash` を止める |
| D-1 | `guard-delete`：1章の形で確認が出る |
| D-2 | 通す：コミットの文の中の `git reset --hard`・`rm`、`git branch -d`、`git push origin --delete`、`git worktree remove`（`--force` なし） |
| D-3 | `guard-merge-head`：1章の形の push のあとのマージを止める |
| D-4 | 表のセルに `\|` があっても、コミットを読む。違うコミットなら、今と同じく止める |
| D-5 | `pr-command.mjs`：`git --git-dir x commit`（場所は今いる所）・`chdir x; git commit` を、コミットとして数える |
| E-1 | `settings.json` の4つの Hook に `onFailure: "block"` がある |
| E-2 | 壊れた入力（JSON でない文字）：`guard-no-verify`・`guard-settings-stash` は終了コード 2。`guard-delete` は確認。`guard-merge-head` は、`merge` の文字があれば 2、なければ今と同じく通す（関係のないコマンドまで止めないため） |
| E-3 | `guard-merge-head`：マージがいくつあっても、Hook の時間の上限より前に終わる。残り時間がなければ止める |
| E-4 | **正規の入力が通ること**：普通の `git commit -m`・`git push`・`git stash list` を、直したあとの Hook に渡すと通る。`gh pr merge` は、GitHub の答えを偽物にして確かめる |
| F-1 | 替える Hook が部品を取り込み、2章の表で「替える」とした読み方を、自分の中に持っていない |
| F-2 | 13個の関数ごとの、分けたあとの名前か、分けない理由 |
| G-1 | **今止まる形を固定する**（実装の前に、今のコードで合格させる）：`timeout 60 git stash`・`nice git stash`・`xargs git stash`・`find -exec git …`・`timeout 60 gh pr merge 5`・`function f { git stash; }`、``x=`git reset --hard` ``、`echo "$(rm x)"` |
| G-2 | 同じく：`docker compose run --rm dev sh -c "rm -rf build"`・`find . -exec rm {} \;`・`xargs -0 rm`・`cmd /c del x`・`docker compose exec -T dev bash <<EOF` の中の `git stash` |
| G-3 | 同じく、通る形：`python x.py < /c/a.txt`・`docker compose run dev sh -c "cd /work && git status"`・PowerShell の `cd C:\repo; gh pr merge 5` の場所 |
| H-1 | レビューで見つけた抜け：`-m"test" --no-verify`（くっついた値）、`git rebase -m --no-verify`（値を取らない `-m`）、`X=/a/git git commit -n`・`sudo -u git git …`（名前が git の値） |
| H-2 | 同じく：2つ目の `-exec rm`、`cmd /c "… rm x"`、`su -c`・`ksh -c`・`flock -c`、`git clean -evenv`（除外の名前の中の n） |
| H-3 | 後ろの命令を隠さない：`${B:-"{}"}`・`` `# 注釈` `` のあと。命令になる所を読む：`${x:-$(…)}` と、展開する heredoc の中の `$( )` |
| H-4 | 実行しないと分からない場所・番号（`$(cat n)`）は、元の書き方のまま残す。読めない場所なら止まる |
| H-5 | `gh pr merge` の前の `GH_REPO=cli/gh`、PowerShell の `$env:GH_REPO = 'o/r'`、戻り先の分からない `popd`、1回の時間の上限 |
| H-6・H-7 | `bash <<< '…'` の終わりのない待ちを止める。文の中の `gh pr checkout` を、ブランチの切り替えに数えない |
| I-1 | 2回目のレビューで見つけた抜け：`bash -c "$(cat <<EOF …)"`、`(bash) <<EOF`、`powershell -exec bypass -c`、`rmdir /s/q`、`cmd /d /c`、`trap`・`ssh`・`$SHELL -c` に渡す文、`@'` のあとの空白 |
| I-2 | `git rebase -x "… --no-verify"` |
| I-3 | 戻り先が分からないあとの相対の移動は、分からないまま。`then`・`do` のあとの `cd` も追う |
| I-4 | `GH_REPO` の設定は、設定したシェルの中だけで効く |
| I-5 | 誤って止めない：コミットの引数の `$(… \| …)`、`grep -rn git commit` |
| I-6・I-7 | `x=$(bash <<EOF …)` の終わりのない待ち。同じコマンドは2回目から読み直さない |

### 確かめないこと（残るリスク）

| 形 | 理由 |
| --- | --- |
| 変数・関数・git の別名・環境変数（`GIT_DIR` など）で組み立てたコマンド、`-EncodedCommand` | 実行しないと分からない |
| スクリプトのファイルの中の命令、Python など、ほかの言語から呼ぶ git | Hook に渡るのは、コマンドの文だけ |
| 一覧にない前置き（`setsid rm x`・`coproc …`・`stdbuf …`）と、`git submodule foreach` に渡す文 | 前から見ていない。使ったことがない |
| `git pull --autostash`、`git config core.hooksPath …`、`git checkout -- .`・`git push --mirror` など、今の決まりが見ていない操作 | 課題の範囲の外。止める操作を増やすときは、別の課題にする |
| Claude Code が、時間切れのときに本当に止めること | 公式の文書で確かめるだけ。実際の時間切れは起こさない |
| 部品が壊れると、使う Hook が全部影響を受け、`onFailure: "block"` の4つでコマンドが全部止まる | 部品のテストを CI で毎回流す。直すのは編集の道具（Edit）でできる |

この Hook は、うっかりを止めるための仕組みで、わざと避ける操作を全部防ぐものではない。
