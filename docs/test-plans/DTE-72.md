# 標準出力が読まれなくても ECU が止まらないようにする：設計とテストの一覧

Jira の課題：DTE-72

## 1. 直すもの

標準出力の読み手が、閉じずに読まないだけだと、パイプがいっぱいになった所で ECU が書き出しで待たされる。その間は、施錠も CAN の処理も止まる（本当の時計で、10秒の施錠が15秒になった）。断るたびに1行書くので、読み手が止まっていれば、CAN の大量のフレームで早くいっぱいにできる。

## 2. 設計

| 場所 | 変えること |
| --- | --- |
| `bsw/platform/EcuM_Output.c`・`EcuM_Output.h`（新しい） | 出力の行（ready・io・event・done）を、`EcuM.c` から分けて1か所に集める |
| `EcuMOutput_Init` | 標準出力がパイプなら、「待たずに失敗を返す」設定（`O_NONBLOCK`）にする。できなければ起動しない |
| `WriteLine` | 1行を `snprintf` で作り、`write` で書く。途中までしか書けなければ残りを書き、書けない行は捨てる |
| `bsw/platform/EcuM.c` の `Prepare` | いちばん先に、この設定をする |

- 1行は 128 バイトまで。4096 バイト（Linux の `PIPE_BUF`）以下なので、全部書けるか、1文字も書かずに失敗する（[pipe(7)](https://man7.org/linux/man-pages/man7/pipe.7.html)）。パイプでは、途中で切れた行は出ない
- 端末では、書き出しの途中で合図（FreeRTOS の時計など）が来ると、書けた分だけで戻る。残りを書き、1文字も進まなければ残りを捨てる
- `printf` をやめる理由：ためてから書くので、書けなかった分が、あとの行に混ざりうる
- パイプのときだけにする理由：端末では、標準入力と標準出力が同じ設定を使う。待たない設定にすると、`--manual` で入力を待てず、ECU が終わる
- `poll` で書けるかを先に尋ねる方法は採らない。「書ける」と返っても、待たされることがある（[poll(2)](https://man7.org/linux/man-pages/man2/poll.2.html)）
- 標準エラーは変えない。書くのは起動の失敗だけで、そのときは施錠がまだ動いていない
- この設定は、同じパイプを使うほかの口にも効く。`2>&1` で標準エラーを同じパイプにつなぐと、いっぱいのときに起動の失敗の理由が欠けうる（終了コードは残る）。同じパイプに書くほかのプログラムも、待たずに失敗しうる

## 3. 完了条件とテストの対応

| 完了条件の文（課題から） | 確かめるテスト |
| --- | --- |
| 標準出力を読まないまま15秒たっても、解錠から10秒で施錠することを、先に落ちるテストで確かめた | `test_keeps_time_while_output_is_not_read_for_15s`・`test_relocks_while_output_is_not_read` |
| 読まない間も、CAN の開始の合図に問いを返すことを、先に落ちるテストで確かめた | `test_keeps_time_while_output_is_not_read_for_15s` |
| 自作の OS と FreeRTOS の版の両方で確かめた | `tools/check.sh` の `integration`・`integration-realtime`・`integration-freertos` |
| 直しを戻すとテストが落ちることを、tests/mutation で確かめた | `tests/mutation/mutate.py` の、足した2つ |
| docs/standard/06-safety-and-security.md の「残るリスク」の行を直した | `uv run pytest tests/docs` と、差分の確認 |

## 4. テストの一覧

置き場所は `tests/integration/test_output.py`（最後の2行は `test_os_version.py`）。パイプは 4 KB に小さくし、知らないコマンドを300行送っていっぱいにする。

| 確かめること | テスト | 確かめない範囲（理由） |
| --- | --- | --- |
| いっぱいのまま 999 周期進め、読み切ってから1周期進めると、ちょうど 1000 周期目に施錠する。残った行は切れていない | `test_relocks_while_output_is_not_read` | 捨てた行の数（失われてよい） |
| いっぱいの間も、正規の要求では10秒を数え直す。違う鍵の300個の要求では数え直さない | `test_requests_are_judged_while_output_is_not_read` | なし |
| `ecu_a`・`ecu_b` とも、いっぱいのまま `quit` を送ると、終了コード 0 で終わる | `test_ends_normally_while_output_is_not_read` | なし |
| 本当の時計で15秒読まない。5秒の時点で、開始の合図に問いを返す。10秒の時点で施錠の行が書かれる（9.5秒で、読まずにパイプの大きさだけを広げ、たまった量で見る） | `test_keeps_time_while_output_is_not_read_for_15s` | なし |
| 1回に3文字しか書けない口でも、行が欠けず、混ざらない。失敗したら、くり返さずにあきらめる | `tests/unit/test_ecum_output.c` の `SWR044_*`（書き出しを代役に替える） | 本物の端末で合図と重なる時機 |
| ふつうの大きさ（64 KB）でも、6000行を読まれないまま最後まで動く | `test_unread_pipe_does_not_stop_ecu` | なし |
| パイプのほか（ソケット）では、読まれるまで待ち、1行も欠けない（FreeRTOS の版。前からある試験の、出力の先だけを替えた） | `test_tick_signal_does_not_lose_output` | 端末そのもの |

設定できないときに起動しないことは、テストがない。パイプの設定を失敗させる方法がないため。

## 5. 設計の判断

| 判断 | 採らなかったら何が起きるか |
| --- | --- |
| 書けない行は捨てる（オーナーの決定） | 出力の読み手が止まっただけで、施錠と CAN の処理が止まる |
| 1行ずつ書き、途中で切れたら残りを書く | 途中で切れた行が残り、読む側が値を取り違える |

捨てた行の中には、錠の模擬への指示（`io lock_command`）も入りうる。ECU の中では施錠していても、読み手には見えない。
