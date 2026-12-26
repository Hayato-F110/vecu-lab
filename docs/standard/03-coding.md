# 書き方の決まり

整形は道具に任せる（C は `.clang-format`、Python は ruff）。ここには、整形の道具では決まらないことを書く。

## C（C11）

| 決まり | 理由 |
| --- | --- |
| SWC は `Rte.h` だけを取り込む | 層の境界を守る。マイコンや通信を替えても SWC が変わらない |
| 状態を変える前に、入力を全部確かめる | 途中で失敗したとき、半端な状態を残さない |
| 戻り値を捨てるときは `(void)` を付け、理由が明らかでなければコメントを書く | 確かめ忘れと見分ける（CERT C ERR33-C） |
| 動的なメモリー確保（`malloc`）と再帰を使わない | 使う量と時間を、前もって言えるようにする |
| 外から来た長さは、使う前に範囲を確かめる | バッファーあふれを防ぐ（CERT C ARR30-C） |
| 認証に失敗したデータは、上の層へ渡さず、理由だけを記録する | 復号の結果を使わせない |
| 秘密の値（鍵・平文）をログに出さない | ログから漏れる |
| `if` には、することがなくても `else` を書き、何もしない理由をコメントに書く | 書き忘れと、わざと何もしないことを見分ける |
| `return` は、関数の最後に1つだけ | 途中で抜けて、後始末や記録を飛ばさない |
| 引数は3つまで。多いときは構造体にまとめる | 同じ型の引数の順番を取り違えない |
| `if` の中の `if` は3段まで。1つの関数の複雑さ（分かれ道の数＋1）は10まで（中身が同じ `case` の並びは、1つと数える） | 読む人とテストが、全部の道を追えるようにする |

最後の4つは、手書きの C（`bsw/`・`ecu_a/`・`ecu_b/`）と生成した C に当てる。テストの C には当てない。`tools/c_rules.py` が確かめ、例外（理由も書く）とまだ直していない数を [config/c_rules.yaml](../../config/c_rules.yaml) に置く。生成した C が破っていたら、生成したファイルではなく生成器を直す。

## 検査

見つけるものが違うので、どれか1つでは足りない。

```mermaid
flowchart LR
    w["書く"] --> gcc["gcc の警告<br/>型・宣言の誤り"]:::main --> sa["cppcheck<br/>MISRA C<br/>危ない書き方"]:::main
    sa --> t["テスト<br/>ASan・UBSan<br/>動きの誤り"]:::main --> m["mutate.py<br/>気づけないテスト"]:::warn --> ok["PR を出せる"]:::ok
    classDef main fill:#d9e8f7,stroke:#1a1a1a,color:#1a1a1a
    classDef warn fill:#fde8d7,stroke:#1a1a1a,color:#1a1a1a
    classDef ok fill:#dcefe0,stroke:#1a1a1a,color:#1a1a1a
```

| 検査 | 見つけるもの | いつ |
| --- | --- | --- |
| gcc の警告（`-Wall -Wextra -Wconversion` など）を誤りとして扱う | 型の変換、宣言の抜け | ビルド |
| ASan・UBSan | メモリーの誤り、未定義の動作 | テストを動かしたとき |
| cppcheck | 誤りになりやすい書き方 | `tools/check.sh` |
| cppcheck の MISRA の追加機能 | MISRA C:2012 の一部 | `tools/check.sh` |
| `tools/c_rules.py`（clang の構文の木を読む） | 上の表の最後の4つの決まりの違反。例外と残りの数が、実際と合わないこと | `tools/check.sh` |
| `tools/fuzz.sh`（libFuzzer。でたらめな入力を大量に入れる） | **人が思いつかなかった入力**での異常終了と、守りの決まりの違反 | 短い版は `tools/check.sh`（種と件数が固定で、毎回同じ結果）。長い版は、受信の処理を変えたとき |
| `audit.yml`（OSV・Trivy・`uv audit`） | 使っている部品に、**あとから公開された脆弱性** | 毎週と PR のとき。マージの条件にはしない |
| `versions.yml` | git から取る部品（wolfSSL・Unity・FreeRTOS）の**新しい版** | 毎週。PR では動かない |
| `tests/mutation/mutate.py` | **テストの抜け**（守りを外しても落ちないテスト） | 守りに関わる変更のとき。CI では毎回流れる |
| `tools/coverage.sh`（gcovr） | **テストが一度も通っていない行と分岐** | テストを足したとき。CI では毎回、実行の画面の「Summary」に出る |

行の割合が高くても、テストが正しいとは言えない（通っただけで、結果を見ていないことがある）。だから `mutate.py` と組で使う。合格の線は、実績を見てから決める。電源を急に切るテストの分は、数に入らない（記録は、正常に終わるときに書かれるため）。

受信のメッセージを足す・変えるときは、ファジングの模型（[fuzz_model.c](../../tests/fuzz/fuzz_model.c)）と照らし合わせ（[fuzz_check.c](../../tests/fuzz/fuzz_check.c)）も直す。模型は長さや鍵を設定（`Bsw_Messages`）から読むが、「SWC に届くのは、問いに答えた解錠の要求と車速だけ」とみなしている。SWC に届く別のメッセージを足すと、正しいコードでも F-4 で止まる。止まった入力は [regressions](../../tests/fuzz/regressions/README.md) に置き、毎回流す。

## MISRA C の扱い

```mermaid
flowchart LR
    subgraph IN["MISRA C の検査をかける"]
        swc["SWC"]:::main
        rte["生成した RTE<br/>と設定"]:::main
        bsw["bsw/secpdu・challenge<br/>keym・bswm・csm<br/>os・os_freertos"]:::main
    end
    subgraph OUT["一般の検査だけ"]
        plat["bsw/platform<br/>Linux の口"]:::base
        cry["bsw/crypto<br/>wolfSSL の口"]:::base
    end
    test["テスト<br/>どちらもかけない"]:::base
    swc --> rte --> bsw --> plat
    bsw --> cry
    classDef main fill:#d9e8f7,stroke:#1a1a1a,color:#1a1a1a
    classDef base fill:#efefed,stroke:#1a1a1a,color:#1a1a1a
```

**適用の範囲**：SWC、生成した RTE と設定、PC に頼らない BSW（`bsw/secpdu`・`bsw/challenge`・`bsw/keym`・`bsw/bswm`・`bsw/csm`・`bsw/os`・`bsw/os_freertos`）。
`bsw/platform`（Linux と標準入出力で、マイコンの周辺を真似る層）と `bsw/crypto`（wolfSSL を呼ぶ薄い層）、ECU の入口（`ecu_a/main.c`・`ecu_b/main.c`。`EcuM_Run` を呼ぶだけ）は範囲の外とし、cppcheck の一般の検査だけをかける。テストには、どちらもかけない（コンパイラーの警告と整形の検査だけ）。
`bsw/os_freertos` は、自分で書いた所だけを見る。FreeRTOS の中身は、直せない外の部品なので見ない（自分の誤りが、大量の指摘に埋もれないように）。

無料の cppcheck が見るのは、ルールの一部だけ。**通っても「MISRA C に適合」とは言えない**。ルールの本文は自由に配れないので、このリポジトリには番号と、自分の言葉の説明だけを書く。

### 逸脱の一覧

| ID | ルール | どこ | 理由 | 代わりの守り |
| --- | --- | --- | --- | --- |
| DEV-001 | 8.11（外から見える配列に長さを書く） | `bsw/include/Bsw.h` の設定の配列 | 長さは ECU ごとに違い、生成した側が決める | 長さの変数（`Bsw_Ecu.messageCount` など）を一緒に生成し、使う側は必ずそれで止まる |
| DEV-002 | 8.7（1つのファイルでしか使わないものを外に見せない） | BSW の口 | 呼ぶ側の `bsw/platform` が検査の範囲の外にあり、使われていないように見える | なし（検査の範囲の都合） |
| DEV-003 | 8.9（1つの関数でしか使わない変数は、関数の中に置く） | `SmartUnlock.c` の `Fault` | 単体テストが、テストごとに状態を戻すため | `static` で、ほかのファイルからは見えない |
| DEV-004 | 11.5（`void *` を、ほかの型のポインターに変えない） | `OsFreeRtos.c` の `RunnableLoop` | タスクに渡す値の型を、FreeRTOS が `void *` と決めている | 渡すのは `Os_Start` だけで、いつも `uint8_t` の配列の要素 |
| DEV-005 | 21.5（`signal.h` を使わない） | `OsFreeRtos.c` | FreeRTOS の Linux 版が、時計にシグナルを使う。中断した読み書きを続ける設定を足すのに要る | 自分では、シグナルの処理を書かない。設定を1つ足すだけ |

逸脱とは別に、FreeRTOS の版の検査だけ、ルール 2.5（使っていないマクロ）を見ない。`Bsw.h` のマクロを使う部品が、この検査に入っていないため（自作の版の検査では見る）。

逸脱を足すときは、[config/misra-suppressions.txt](../../config/misra-suppressions.txt) か、その行のコメントに ID を書き、この表に足す。

## Python

- 型を書き、`mypy` の厳しい設定を通す（生成器）
- 設定の誤りは、最初の1つで止まらず、見つけた全部を出す。ただし、読めない YAML（同じキーの2回書き・小数など）は最初の1つで、形の誤りは項目どうしの確かめの前に止まる
- 試験の側の暗号は、ECU の C のコードを写さず、[02-requirements.md](02-requirements.md) の「フレームの形」から書く（同じ誤りを両方に入れないため）
