# 出力の読み手が閉じても動き続け、復号に失敗した出力を消す：設計とテストの一覧

Jira の課題：DTE-59

## 1. 直すもの

| 直すもの | 今の動き | 直したあと |
| --- | --- | --- |
| 出力の読み手が閉じる | 次に標準出力・標準エラーに書いた所で、SIGPIPE（相手のいない出力に書いたときの停止の合図）で ECU が終わる。解錠中でも施錠されない | ECU は動き続け、10秒で施錠する。書けなかった行は失われてよい |
| 復号に失敗した出力 | `Crypto_Decrypt` は、失敗しても出力を消さない。ただし、いま唯一の呼び手の `SecPdu.c` の `Accept` が、成否にかかわらず消している（害はない） | 失敗を返すときは、`Crypto_Decrypt` が、出力の先頭から暗号文の長さだけを 0 にする（二重の守り） |

## 2. 設計

| 場所 | 変えること |
| --- | --- |
| `bsw/platform/EcuM.c` の `EcuM_Run` | 準備（`Prepare`）より前に、`signal(SIGPIPE, SIG_IGN)` を呼ぶ。書き込みは、終わる代わりに失敗を返す。戻り値は今もすべて見ていないので、錠の動きは変わらない |
| `bsw/crypto/Crypto.c` の `Crypto_Decrypt` | 結果が `E_NOT_OK` で、出力の場所があるときは、`explicit_bzero(output, in.inputLength)`（最適化で消されない、0 で埋める関数） |
| `docs/standard/02-requirements.md` | SWR-044「出力の読み手がいなくなっても、ECU は動き続け、自動の施錠をする」（SYS-002）を足す。SWR-010 に「認証に失敗した出力は 0 で消す」を足す |
| `docs/standard/07-code-origin.md` | 「一部」の行を直す。今の「消してはいない」は、呼び手が消しているので正しくない |
| `docs/standard/02-requirements.md` の部品の表 | SWR-044 を EcuM の行へ、`test_crypto.c` を Csm・Crypto の行へ足す |
| `docs/standard/06-safety-and-security.md` の「残るリスク」 | 6章の「読まないだけ」の件を足す |
| `config/c_includes.yaml` | `signal.h` から使う名前に、`signal`・`SIG_IGN`・`SIGPIPE` を足す |
| `CMakeLists.txt` | `test_crypto` を登録する |
| `tests/mutation/mutants.py` | 外し方を3つ足す（無視の設定を外す・起動の準備の間だけ設定しない・0 で消す行を外す） |

MISRA C の逸脱は足さない。`bsw/platform` は適用の範囲の外で（03 の「適用の範囲」）、同じ層の `NvM.c` も `signal.h` を使っている。

`signal.h` を使わない方法は、採らない。パイプへの書き込みには、呼び出しごとに合図を止める指定がなく（`MSG_NOSIGNAL` はソケット用）、無視の設定にも `signal.h` が要るため。

## 3. 完了条件とテストの対応

| 完了条件の文（課題から） | 確かめるテスト |
| --- | --- |
| 出力の読み手が閉じても ECU が動き続け、10秒で施錠することを、先に落ちるテストで確かめた | `test_relocks_while_output_has_no_reader` |
| 復号に失敗したあと、出力が全部 0 になっていることを、先に落ちるテストで確かめた | `SWR010_refused_decrypt_clears_output`・`SWR010_missing_key_clears_output` |
| 直しを戻すとテストが落ちることを、tests/mutation で確かめた | `tests/mutation/mutate.py` の、足した3つ |
| docs/standard/07-code-origin.md の「一部」の行を直した | `uv run pytest tests/docs` と、差分の確認 |

## 4. テストの一覧

結合テストは、新しい `tests/integration/test_output.py` に置く。標準出力は名前付きのパイプにする（ふつうのパイプは、閉じた読み口を開き直せないため）。

閉じている間は `done` の行を読めないので、ECU が入力の行を読み終えたことを、入力のパイプに残った量で確かめる（ECU は、読んだ行を片付けてから次を読む）。区切りがないと、ECU が書く前に読み手が戻り、直す前でも通ってしまう。CAN のフレームは、時計を進めている途中で読まれるので、区切りに使えない。

| 確かめること | テスト | 確かめない範囲（理由） |
| --- | --- | --- |
| 解錠したあと標準出力の読み手を閉じる。999 周期では施錠せず、開き直したあとの 1000 周期目に施錠する。`quit` で終了コード 0 | `test_relocks_while_output_has_no_reader` | 読み手がいない間の行が、あとで出るか（失われてよい）。本当の時計での動き（書き出しの処理は同じ） |
| 読み手を閉じている間に届いた正規の解錠の要求を受け入れ、10秒を数え直す（攻撃の入力は断ったまま） | `test_requests_are_judged_without_reader` | なし |
| `ecu_a`・`ecu_b` とも、閉じたあとに出力の出る入力と `quit` を送ると、終了コードが 0（直す前は -13）。途中で生きているかでは見ない | `test_ends_normally_without_reader` | `ecu_a` の施錠（錠を持たない） |
| 起動の前から標準出力の読み手がいなくても、`ready` を書く所で終わらない | `test_starts_without_reader` | 0〜2番が閉じた起動（DTE-69） |
| 標準エラーの読み手を閉じ、鍵を壊して起動すると、終了コードが -13 でなく、起動の失敗の値になる。鍵を戻すと起動する。`Prepare` より前に設定することも、これで守る | `test_start_failure_without_error_reader` | 動作中の標準エラー（書くのは起動の失敗だけ） |

単体テストは、新しい `tests/unit/test_crypto.c` に置く。出力は、先に `0xAA` で埋める。

| 確かめること | テスト | 確かめない範囲（理由） |
| --- | --- | --- |
| 認証タグの場所がなく、wolfSSL が出力に触らずに断ったときも、出力が全部 0 | `SWR010_refused_decrypt_clears_output` | なし |
| 認証タグが違うと `E_NOT_OK` で、暗号文の長さの分が全部 0、その次の1バイトは `0xAA` のまま。長さ 8 と 24 の両方 | `SWR010_failed_decrypt_clears_output` | wolfSSL の中の作業用の場所 |
| 鍵がないときも `E_NOT_OK` で、出力が全部 0 | `SWR010_missing_key_clears_output` | なし |
| 出力の場所がない・長さ 0 で落ちず、長さ 0 では出力が変わらない（直す前から通る） | `SWR010_nothing_to_clear` | なし |
| 正しい認証タグなら平文が出る（直す前から通る） | `SWR010_valid_decrypt_keeps_plaintext` | なし |

直す前に流すと、`SWR010_failed_decrypt_clears_output` は通った。今の版の wolfSSL は、認証に失敗すると自分で出力を 0 にしている。資料には書かれていない動きで、版を変えると変わりうる。そこで、wolfSSL が出力に触らずに断る場合のテストを足した。

## 5. 設計の判断

| 判断 | 採らなかったら何が起きるか |
| --- | --- |
| 合図を無視して、書き込みの失敗は無視する | 診断やログの出口が壊れただけで、施錠の機能が止まる |
| 呼び手が消していても、暗号の層（`Crypto_Decrypt`）でも消す | 呼ぶ側が増えたとき、消し忘れると、認証に通っていない平文が残る |

## 6. この課題で扱わないこと

読み手が閉じずに、読まないだけのときは、パイプがいっぱいになると書き込みで待たされ、その間は施錠も CAN の処理も止まる。「残るリスク」に書き、直しは DTE-72 で行う。

2026-12-29 に、本当の時計で `ecu_b` を解錠して再現した（自作の OS、パイプは 4 KB、各1回）。読み続けると10.0秒で施錠し、15秒読まないと15.0秒だった。読まない間は、CAN の開始の合図にも返事をしなかった。
