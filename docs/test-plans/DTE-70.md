# MISRA C・CERT C の残り（3）：設計と確かめ方

Jira の課題：DTE-70

## 1. 違反と読める所をどうするか

| 場所 | ルール | 決め方 | 変えること・理由 |
| --- | --- | --- | --- |
| `bsw/os_freertos/OsFreeRtos.c` の `sa_flags` | 10.1（符号付きの値をビット演算しない） | 直す | 符号なしの変数で計算してから、OS の決めた `int` の欄に戻す |
| `bsw/secpdu/SecPdu_Parse.c` の `expected` | 10.6（小さい型の計算の結果を、大きい型に入れない） | 直す | 足す前に、32ビットにそろえる。計算の結果は今と同じ |
| `OsFreeRtos.c` の2か所と、`Bsw_Cfg.c` のひな形 | 17.12（関数の名前は `&` を付けて使う） | 直す | `&RunnableLoop` のように書く。動きは同じ |
| いつも同じ結果になる NULL の確かめ | 2.1・14.3 | 逸脱 DEV-006 | C の決まり18（ポインターの引数は必ず確かめる）を優先する。通らない道は `docs/coverage-gaps.md` に1つずつ理由がある |
| `RunnableLoop` の引数に `const` がない | 8.13 | 逸脱 DEV-007 | 関数の形を FreeRTOS が決めている |
| `RunnableLoop` に「戻らない」の宣言がない | 17.11 | 逸脱 DEV-008 | 宣言の書き方（`_Noreturn`）を、今の検査（ルール 1.4）が断る |
| 大文字と小文字だけ違う名前 | Dir 4.5 | 直す | オーナーの指摘（紛らわしい）で、逸脱にせず直す。名前の案と検査は下 |

### 紛らわしい名前（Dir 4.5）

`Counter`（最後に受け入れた値の表）と `counter`（届いた1つの番号）のように、打ち間違えても意味の違う別の名前になる。
MISRA C の範囲（6組）だけでなく、範囲の外の `bsw/platform/`（5組）も直す。

| ファイル | 今の組 | 大文字で始まる方の新しい名前 |
| --- | --- | --- |
| `BswM.c` | `Motion`・`motion` | `CurrentMotion` |
| `Challenge.c` | `Issued`・`issued` | `IssuedChallenges` |
| `OsFreeRtos.c` | `Body`・`body` | `RegisteredBody` |
| `SecPdu.c` | `Payload`・`payload` | `DecryptedPayload` |
| `SecPdu_Held.c` | `Counter`・`counter` | `AcceptedCounters` |
| `SecPdu_Held.c` | `Held`・`held` | `HeldFrames` |
| `EcuM.c`・`EcuM_Input.c` | `Manual`・`manual` | `ManualMode` |
| `NvM.c` | `Stopping`・`stopping` | `StopRequested` |
| `NvM.c` | `Job`（型）・`job` | `SaveJob` |
| `NvM_File.c` | `Sync`（関数）・`sync` | `SyncFolder` |

C の決まりに「1つのファイルの中で、大文字と小文字だけが違う名前を付けない」を足し、`tools/c_rules.py` が毎回見る。
自分で名前を決めたもの（変数・引数・関数・型・構造体の欄）を比べる。wolfSSL の型 `Aes` や、Linux の関数 `close`・`rename` と
同じつづりになる名前（`Aes *aes`・`Close`・`Rename`）は、外の名前なので比べない。

この検査は生成した C も見る。生成した C は手で直せないので、違反になる名前（2つの Runnable が `Step`・`step`、Runnable が関数の引数と同じ `Value` など）は、
生成器が設定の段階で理由を付けて断る。確かめ：`tests/gen/test_reserved_names.py` の6つの例と、`Rte.h`・`Rte.c` が宣言する名前が比べる一覧に全部あること（`tests/gen/test_generated_code.py`）。

直す4つは動きを変えない。今ある単体・結合テストが通ることと、`Bsw_Cfg.c` を作り直しても値が同じことで確かめる。

## 2. 2つの表の基準をそろえる

今は「使っていない機能」を、MISRA C は「満たす」、CERT C は「対象外」としている。次の1つにそろえる。

| 決まりの種類 | 使っていないときの判定 | 例 |
| --- | --- | --- |
| 「使うな」という決まり | 使っていないので、守れている。毎回の検査があれば「満たす」、なければ「一部」 | `goto` を使わない（15.1）、`rand` を使わない（21.24・MSC30-C） |
| 「使うなら、正しく使え」という決まり | 使っていないので、当てはまらない。「対象外」 | ミューテックスは必ず外す（22.16・CON31-C）、`_Generic` の書き方（23.x） |

この形にする理由：「満たす」の数が、使ってもいない機能で増えなくなる。件数の見え方が変わる（MISRA C の「満たす」は減り、「対象外」が増える）。

## 3. `docs/standard/03-coding.md` に書くこと

- DEV-002 の「代わりの守り」の「なし」は誤り。C の決まり2・14を、範囲の外も含めて道具が毎回見ている
- 頼っている処理系の動作：何ビットの型か、符号付きへの変換、構造体のすき間、`sem_wait` などの Linux の関数
- スレッドの作り方：いつ作り、いつ終わり、何を一緒に使うか
- 配列の番号と長さを、どの関数が最初に確かめるか
- メモリーの写しで、元と先が重ならない理由
- 環境変数（3つ）を信用する理由と、信用できないときに起きること

書く前に、1つずつコードで確かめる。確かめられないことは、そう書く。

## 4. 完了条件と確かめ方

| 完了条件の文（課題から） | 確かめ方 |
| --- | --- |
| 違反と読める所が、直しか逸脱のどちらかになった | 1章の全行。紛らわしい名前は、道具のテスト（わざと `Motion`・`motion` を書いた C を断る）を先に書き、今のコードで上の表の組が全部見つかること（赤）を確かめてから直す。`tools/check.sh` の `misra-*`・`c-rules`・単体・結合 |
| 2つの表の基準がそろい、対応表の判定と理由を直した | 足すテスト `test_unused_feature_rule_is_the_same`（`tests/docs/test_standard_mapping.py`）：使っていない機能の「使い方」の決まりが「対象外」でなければ落ち、MISRA C の「対象外」がその一覧と違えば落ちる。機能を禁じる決まり8件（CERT C は ENV33-C・MSC30-C）が「対象外」でも落ちる。CERT C のほかの行は、このテストでは見ない（読んで確かめた）。両方の表に同じ組が並ぶこと、README の件数が合うことは、今あるテストが見る |
