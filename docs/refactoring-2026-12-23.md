# リファクタリングのチェックリストと記録（DTE-31）

最終更新：2026-12-27

## 1. この文書は何か

このリポジトリは、2つの仮想の ECU（車のコンピューター）を PC の上で動かす、学習用のプロジェクトです。**公開しているコードと文書を、ほかの人が業務で参考にし、流用できる状態にする**ために、全体を18の観点で見直しています（リファクタリング）。プログラムの動きは変えません。

作業を4つの PR（変更のまとまり）に分け、PR ごとに当てはまる観点を選ぶと、見るものは**58個**です。この文書は、その58個のチェックリストと、直したことの記録です。

| 知りたいこと | 見る所 |
| --- | --- |
| いまどこまで終わったか | [2. チェックリスト](#2-チェックリスト58個) |
| 何をもって「済」とするか | [3. 観点と達成の線](#3-観点と達成の線) |
| どのファイルを見るか | [4. 対象のファイル](#4-対象のファイル) |
| 直したファイルと、直さなかった理由 | [5. ファイルごとの記録](#5-ファイルごとの記録) |
| どう直し、どう確かめるか | [6. 直し方の設計](#6-直し方の設計)、[7. テストの一覧](#7-テストの一覧) |
| なぜこの18観点か | [8. 観点の選び方](#8-観点の選び方) |
| 課題が完了になる条件 | [9. 完了条件との対応](#9-完了条件との対応) |
| オーナーが何を決めたか | [10. 見積もりと決定の履歴](#10-見積もりと決定の履歴) |

文書に出てくる言葉：

| 言葉 | 意味 |
| --- | --- |
| SWC | 機能の部品。解錠の判断などを書く |
| BSW | 通信・暗号・保存など、SWC を支える共通の部品 |
| RTE | SWC と BSW をつなぐ層。ヘッダーは `Rte.h` |
| 生成器 | 設定（`config/system.yaml`）を読み、RTE などの C のコードを作る道具（`tools/vecugen/`） |
| 口 | SWC が外とやり取りする所（AUTOSAR のポート）。`io`（模擬の入出力）か CAN の信号につなぐ |
| 出来事 | 1回読むと消える値（解錠の要求など）。最後の値が残るものは「状態」 |
| 偽物 | 単体テストで、本物の代わりに呼ばせる関数（スタブ） |
| 模型 | ファジング（でたらめな入力の試験）で、正しい答えを別に計算するコード |
| 守りを外す確かめ | 守りの処理をわざと消し、テストが落ちるかを見ること（`tests/mutation/mutate.py`） |
| Hook | Claude Code が操作の前後に自動で流す検査（`.claude/hooks/`） |
| 別の Claude | この作業の会話を知らない、新しく始めた Claude。人ではない |
| オーナー | このプロジェクトの持ち主。観点と決まりを承認する人 |
| SC3-47 | オーナーの前のプロジェクトの課題。観点の元になった |

## 2. チェックリスト（58個）

**済 45／58**

- **☑ を付ける条件**：[3. 観点と達成の線](#3-観点と達成の線) の線を満たしたとき。理由があって残すものは、その行の「結果」に、残すものと理由を書く。残りが 0 でも、その PR の直しが終わるまでは ☐ のまま
- **数える**：`uv run python tools/judge.py` で、58個の残りの数が出る。`uv run python tools/judge.py ② 4` のように PR と観点を渡すと、残っている所がファイルと行で出る（7 と 14 は、ファイルまで）
- **読む**：数だけでは決められない観点は、残りが 0 になったあと、別の Claude（この作業の会話を知らない）がファイルを読み、「達成」「未達」「判断できない」のどれかに決める。「達成」のときだけ ☑ にし、読んだ日と根拠を「結果」に書く
- **読む回数の上限は、PR ごとに3回**（オーナーの決定。根拠は[判定の回数を3回までにした根拠](#判定の回数を3回までにした根拠)）。3回目で「未達」が残ったら、次のようにする
  - 動き・守りに関わる不具合：回数に関係なく直し、落ちるテストで確かめる。動きが変わる直しは、別の課題にする
  - 説明・値の置き場所などの軽いもの：直して、「指摘・直し方・確かめ方」の表をオーナーに見せ、☑ にするかをオーナーが決める。「結果」に、オーナーが決めたことと日を書く
- どの観点が「読む」かは、[3. 観点と達成の線](#3-観点と達成の線) の「確かめ方」
- 「残り」の数は、最終更新の日のもの

### PR ①：検査の道具と、C のコードを作る生成器

| 済 | 観点 | 直したもの | 結果 |
| --- | --- | --- | --- |
| ☑ | 1 先頭の説明 | `config/schema/system.schema.json` の題名を、何の形かが分かる文に直した。ひな形3つ（`*.j2`）に、何を作るひな形かの説明と、生成したファイルの役割を足した | 別の Claude が、19ファイルを読んで「達成」と判定（2026-12-24、3回目の判定）。残り 0。ほかは、すでに説明がある。`tests/docs/test_readable_source.py` が戻りを防ぐ |
| ☑ | 2 流用の妨げ | `tests/gen/test_vecugen.py` の課題番号5か所を消した | 別の Claude が、19ファイルを読んで「達成」と判定（2026-12-24、2回目の判定）。残り 0。同じ検査が戻りを防ぐ |
| ☑ | 3 理解を助けるコメント | `Rte.c.j2`（else の理由）、`generate.py`・`model.py`・`c_rules.py`（なぜそうするか。更新専用の鍵を替えさせない理由、形の誤りで先に止まる理由も）、`Bsw_Cfg.c.j2`（配列ごとの説明）、`test_vecugen.py` の断る設定の表（まとまりごとに、何を防ぐか） | 別の Claude が、19ファイルを読んで「達成」と判定（2026-12-24、3回目の判定）。残り 0。40行以上コメントなしの所は、テストも入れて 0 |
| ☑ | 4 長さ | `generate.py` の `build_context`（76行）と `model.py` の `check`（81行）・`_check_key_updates`（59行）を、役割ごとに分けた。500行を超えそうになった `test_vecugen.py` から、断る設定の表を `broken.py` に分けた | 残り 0。この PR が見る19ファイルでは、関数は40行以内、ファイルは500行以内。ほかの PR が見るファイルには、500行を超えるものが6つ残っている |
| ☑ | 5 重なり | 「ECU が扱うメッセージか」（4か所）と「時間の値か」（2か所）を、`nodes`・`is_time` にまとめた。`variants.py` の部品3つと、設定を読み直す・SWC を取り出す・型を取り出す部品を、`broken.py` の1つに寄せた。口ごとの C の名前の組み立て（`generate.py`・`model.py`）を、`names.py` の `port_id` にまとめた。BSW だけが扱うメッセージの確かめ2つを `_check_bsw_part` に、イメージの中だけで流すテストの見分け方3つを `tests/conftest.py` にまとめた。先頭の説明と番号・日付の見分け方は、`tests/docs/test_readable_source.py` にもあったので、`judge.py` の1つにした。`judge.py` と `c_rules.py` を使うテスト5つは、道具を `import` の1行で読む（`pyproject.toml` の `pythonpath`） | 別の Claude が、19ファイルを読んで「達成」と判定（2026-12-24、8回目の判定）。残り 0。`model.py` と `Bsw.h` の上限は、Python と C の両方に要るので残す。`tests/gen` が突き合わせる（中身の長さの上限には突き合わせがなかったので足した）。`names.py` とひな形の、定数の名前の組み立ても残す。名前の重なりは、C を作る前に断る必要があり、食い違えば `test_macro_list_matches_generated_code` が落ちる。鍵の更新のメッセージ自身の確かめ（`_check_update_message`）は、`_check_bsw_part` と似ているが残す。送り手が ECU ではなく外の道具で、`key_update` を持つのが正しいので、条件が逆になる |
| ☑ | 6 古い記述 | `04-config-and-generator.md`：断る設定と、欄の説明。`03-coding.md`：複雑さの数え方と、ファジングの前提。`pyproject.toml`・`c_rules.py`：複雑さの言い方。2回目：消えた出来事を読んだときの返り値（文書と図）、テストに cppcheck をかけないこと、誤りを全部出す決まりの例外、`names.py`・`model.py` の説明。3回目：`broken.py` の使い手の説明。4回目：`judge.py` の関数の見分け方の説明と、`variants.py` の設定の名前。5回目：`03-coding.md` の MISRA の図に、足りない部品4つを足した。`generate.py` とテスト2つの説明。6回目：`test_c_rules.py` の説明、`mutate.py` が流れる時、ECU の入口が MISRA の範囲の外であること、`Dockerfile` の clang の使い道、`system.yaml` の鍵の説明。7回目：`04-config-and-generator.md` の図と文（テストは、確かめる値を設定から読まない）と、`payload_bytes` の説明。`03-coding.md` のはじめの文。8回目：テストが設定から取る値の説明 | 別の Claude が、19ファイルと標準の文書2つを読んで「達成」と判定（2026-12-24、9回目の判定）。残り 0。突き合わせた記録（2026-12-24）：`04-config-and-generator.md` は、項目の表・手順・図をスキーマと生成器と比べ、書いてあるコマンド2つ（`uv run vecugen check`・`generate`）を流して、どちらも正常に終わった。`03-coding.md` は、決まり・検査の表・逸脱5つ・図を、`tools/check.sh`・`config/c_rules.yaml`・コードと比べた（コマンドは書いていない）。上限の数は、テストが毎回突き合わせる |
| ☑ | 7 複雑さ | `pyproject.toml` に ruff C901（上限10）を足し、超えていた3つの関数を分けた | 残り 0。`uv run ruff check`（C901）の指摘 0。生成した C は、`tests/gen/test_generated_code.py` が16通りの設定で確かめる |
| ☑ | 8 名前 | 定数の名前の書き方を、`Rte.h` の形（`SMARTUNLOCK_…`・`VEHICLESPEED_…`）に1つにした。生成器が使う定数の名前の一覧を `names.py` に作り、重なりを断る。C にもある上限と長さは、Python でも C と同じ名前にした（`OS_MAX_TASKS` など6つ） | 別の Claude が、19ファイルを読んで「達成」と判定（2026-12-24、3回目の判定）。1回目に未達だった、2通りの書き方を直した。`SecPdu`・`Csm` などは、AUTOSAR の呼び方なので変えない。設定の欄 `payload_bytes` と C の `payloadLength` は、設定の書き方と C の書き方が違うので、そのまま残す |
| ☑ | 9 使っていないもの | 設定の `ecus.*.role`（どこも読んでいなかった）を、コメントに変えた | 別の Claude が、19ファイルを読んで「達成」と判定（2026-12-24、2回目の判定）。1回目に未達だった1つを直した。残すもの：`base` と `schema_version`。スキーマが1つの値だけを許し、型の大きさと、設定の形の版を示すため |
| ☑ | 10 環境や流用で変わる値 | 生成した C の先頭から、決めつけていた設定ファイルの場所を消した。1行の長さは `.clang-format` から読む。C の決まりの上限と標準の表、io の入力の上限と複雑さの上限を、テストで突き合わせた。Python の複雑さの上限（`pyproject.toml`）と、`judge.py` が使う決まりの名前も突き合わせた。生成器の上限と `04-config-and-generator.md` の数、clang の名前と wolfSSL の場所（`docker/Dockerfile`）、3章の線と `judge.py` の数、名前の長さの上限とスキーマ、型の値の上限（254）・中身の長さと標準の表も、テストで突き合わせた。`judge.py` から課題のキーをなくした。説明の文に書いていた上限の数と clang の版も、数を書かない文か、定数に替えた | 別の Claude が、19ファイルを読んで「達成」と判定（2026-12-24、9回目の判定）。残り 0。clang の名前と wolfSSL の場所は、イメージを作る Dockerfile と、使う側の両方に要るので残す（食い違うと `test_image_has_what_the_tests_look_for` が落ちる）。設定とスキーマの場所は、生成器の入口（`cli.py`）とテスト（`broken.py`）に、`c_rules.yaml` の場所は、それを使う道具2つに残す（食い違うと、ビルドかテストがすぐ止まる）。`judge.py` は、開く場所と担当の PR を1つの表にし、`c_rules.py` から ECU の名前をなくした。残すもの：`vehicle_motion`（車の状態）。生成器と BSW の約束の名前で、テストが `Bsw.h` と突き合わせている。ECU・SWC の名前は、生成器に入っていない |
| ☑ | 11 エラーの扱い | `model.py`：悪い C になる設定（メッセージなし・io なし・名前の重なり・io の入力が10個以上）を、理由を付けて断る。小数・並びのキー・UTF-8 でない設定も、理由を付けて断る（小数は、前は通ってしまい、コンパイルできない C になった） | 別の Claude が、19ファイルを読んで「達成」と判定（2026-12-24、2回目の判定）。小数などを断る直しは、そのあとに足した。残り 0。設定の誤りは、形の誤りか、つじつまの誤りを、まとめて出し、終了コード 1 で終わる（形の誤りがあると、つじつまは見ない。同じキーの2回書きは、最初の1つで止まる） |
| ☑ | 14 C の決まり4つ | `Rte.c.j2`：else の理由と、信号ごとの関数 | 残り 0。`tests/gen/test_generated_code.py` が、16通りの設定で作った C を、例外なしで確かめる。`tools/judge.py` の 0 は、手書きの C の数だけを見ている |
| ☑ | 15 MISRA C・CERT C | `system.schema.json`：周期の上限（60000 ミリ秒）。`model.py`：io の数の上限（255） | 別の Claude が、CERT C の表と逸脱の理由を読んで「達成」と判定（2026-12-24、6回目の判定。1回目に未達だった INT31-C を直した）。MISRA C の指摘 0（`tools/check.sh` の `misra-*` の3つ。[CI の実行](https://github.com/Hayato-F110/vecu-lab/actions/runs/51567645618)）。CERT C の結果は、5章の表 |
| ☑ | 16 数字に名前がある | `Rte.c.j2`：番号・位置・期限に名前を付けた。型の値は、番号ではなく `Rte.h` の名前で確かめる。範囲には「設定の range」と書き添えた。`tests/gen` の数字5か所にも付けた。`generate.py` の指紋の長さと、`judge.py` の観点の番号・出す長さにも付けた | 別の Claude が、19ファイルを読んで「達成」と判定（2026-12-24、4回目の判定）。残り 0。`Bsw_Cfg.c` の数字は、欄の名前が意味を示すので残す。範囲の上下の数は、1つの型に1か所だけで、すぐ上のコメントが意味を示すので残す |
| ☑ | 17 層の境界 | `Rte.c.j2`：CAN と io の番号を、`Rte.c` の中だけに置いた | 残り 0。`Rte.h` に CAN と io の番号を出していない（`Rte.c` の中だけ）。SWC の3ファイルが読むのは `Rte.h` だけ |

### PR ②：手書きの C

| 済 | 観点 | 直したもの | 結果 |
| --- | --- | --- | --- |
| ☑ | 1 先頭の説明 | `Std_Types.h` の題に、1バイトを扱う定数があることを足した。分けて作ったファイル3つ（`SecPdu_Tx.*`・`SecPdu_Bind.*`）に、役割を書いた | 別の Claude が、27ファイルを読んで「達成」と判定（2026-12-25、1回目の判定）。残り 0 |
| ☑ | 2 流用の妨げ | 直す所はなかった | 別の Claude が、27ファイルを読んで「達成」と判定（2026-12-25、1回目の判定）。残り 0 |
| ☑ | 3 理解を助けるコメント | 守りと順番の理由（保存が先で送信があと、など）と、コメントだけの `else` の理由 | 別の Claude が、27ファイルを読んで「達成」と判定（2026-12-25、1回目の判定）。残り 0 |
| ☑ | 4 長さ | `SecPdu.c`（608行）から、送る側（`SecPdu_Tx.c`）と、認証の計算へ渡す値（`SecPdu_Bind.c`）を分けた。長い関数（`NvM_ReadCounter`・`EcuM_Run`・`SmartUnlock_Step` など）を、役割ごとに分けた | 残り 0 |
| ☑ | 5 重なり | 似た処理を寄せた。コメントだけの `else` で同じ並びに届く所は、数えないことにした（`else` を必ず書く決まりなので、まとめられない）。見逃しがないことは `tests/ci/test_judge.py` が確かめる | 別の Claude が、28ファイルを読んで「達成」と判定（2026-12-25、2回目の判定）。残り 0。残す組と理由：値を大きい桁から並べる処理（`KeyM.c` と `SecPdu_Bind.c`。中身の約束が別）、車速から車の状態を決める処理（`ecu_a` と `ecu_b`。別の ECU の SWC）。どちらも、コードにも理由を書いた |
| ☑ | 6 古い記述 | 保存に失敗したときに残る値（`NvM.c`）、乱数を取る回数（`Crypto.c`）、時計が一周するときの説明（`Os.c`・`Challenge.c`）。2回目：`Challenge_MainFunction` を受け手でも必ず呼ぶこと・`Challenge_OnLost` が呼ばれる場合（`Bsw.h`）、2つのスレッドが触る値（`NvM.c`）、周期の数を書いた説明（`Crypto.c`・`SpeedSender.c`）、待った時間の例外と、渡した周期の覚え方（`SecPdu.c`） | 別の Claude が、28ファイルを読んで「達成」と判定（2026-12-25、3回目の判定）。残り 0 |
| ☑ | 7 複雑さ | 分かれ道の多い関数を、役割ごとに分けた | 残り 0。`tools/c_rules.py` が、複雑さ10までを確かめる |
| ☑ | 8 名前 | 引数をまとめた構造体に、入力と出力が分かる名前を付けた（`Csm_AeadInput`・`Csm_AeadOutput` など） | 別の Claude が、27ファイルを読んで「達成」と判定（2026-12-25、1回目の判定）。残り 0 |
| ☑ | 9 使っていないもの | 直す所はなかった | 別の Claude が、27ファイルを読んで「達成」と判定（2026-12-25、1回目の判定）。残り 0 |
| ☑ | 10 環境や流用で変わる値 | 環境変数の名前2つを、`bsw/platform/NvM_Folder.h` の `NVM_FOLDER`・`NVM_KEY_FOLDER` にまとめた（前は、読む所とエラーの文に別々に書いてあった）。2回目：保存するファイルの名前の部品を、`NvM.c` の `CounterFile`・`KeyFile`・`STORED` にまとめた。io の名前の長さの上限は、スキーマと `EcuM.c` の両方に要るので残し、`tests/gen` の `test_io_name_limit_matches_c_code` で突き合わせた | 別の Claude が、28ファイルを読んで「達成」と判定（2026-12-25、3回目の判定）。残り 0 |
| ☑ | 11 エラーの扱い | 戻り値を捨てる所に、捨ててよい理由を書いた。失敗を返さない関数（`memcpy` など。CERT C の ERR33-C の例外 EX1）は、数えないことにした | 別の Claude が、27ファイルを読んで「達成」と判定（2026-12-25、1回目の判定）。残り 0 |
| ☑ | 14 C の決まり4つ | すべての `if` に `else` を付け、何もしない理由を書いた。引数を3つまでにした。C の決まりを33個に増やし（[03-coding.md](standard/03-coding.md)）、違反を全部直した | 残り 0。33個のうち27個は `tools/c_rules.py` が確かめ、`config/c_rules.yaml` の「まだ直していない数」は空。残りの6個は、`tools/judge.py`・ビルド・ASan・cppcheck が見る |
| ☑ | 15 MISRA C・CERT C | 試験用の命令 `tick` の数の読み取りで、変換の失敗を見つけるようにした（ERR34-C）。時計の一周の扱いを、表に書いた（INT30-C）。2回目：INT30-C の SWC の根拠を、許される設定の全部で成り立つ文に直した | 別の Claude が、28ファイルを読んで「達成」と判定（2026-12-25、3回目の判定）。残り 0。CERT C の結果は、5章の表 |
| ☑ | 16 数字に名前がある | 1バイトのビット数・CAN ID の長さなどに、名前を付けた | 別の Claude が、27ファイルを読んで「達成」と判定（2026-12-25、1回目の判定）。残り 0 |
| ☑ | 17 層の境界 | 直す所はなかった | 残り 0。SWC の3ファイルが読むのは `Rte.h` だけ |

### PR ③：テスト・ほかの道具・設定・CI

| 済 | 観点 | 直したもの | 結果 |
| --- | --- | --- | --- |
| ☑ | 1 先頭の説明 | 説明のないファイル8個に、役割を書いた。中身と合わなくなった説明（`hooks.test.mjs`・`test_check_script.py` など）と、確かめている要求の番号の抜けを直した | 残り 0。別の Claude が、担当を2つに分けて読んで「達成」と判定（2026-12-26、2回目の判定） |
| ☑ | 2 流用の妨げ | テスト・道具の説明と、Hook のテストの名前から、番号と経緯を消した。「月/日」の形の日付も数えるようにした | 別の Claude が、担当を2つに分けて読んで「達成」と判定（2026-12-26、2回目の判定）。残すもの：22（`dependabot.yml` の課題キーは、PR の題名に付ける決まり。`audit_ignore.toml` とそのテストの日付は、期限そのもの。検査のテストの文は、見つけるべき番号の見本） |
| ☑ | 3 理解を助けるコメント | 分けたファイルに、役割と、分け方の理由を書いた。モデルのテストに、先に流すものと、落ちない壊し方の理由を書いた | 残り 0。別の Claude が、担当を2つに分けて読んで「達成」と判定（2026-12-26、2回目の判定） |
| ☑ | 4 長さ | `fuzz_rx.c`（2298行）を役割ごとに6つと `fuzz.h` に、`mutate.py` を仕組みと一覧に、`hooks.test.mjs` を Hook ごとに分けた。135行・90行の関数を、役割ごとに分けた | 数で決まる観点。残すもの：12。ファイルは、壊し方の一覧（`mutants.py`）、模型（`fuzz_model.c`）、1つの対象の試験（`review-before-pr.test.mjs`・`test_held.c`・`test_nvm.c`）で、役割が1つ。関数は、判定の種類や起動の順番を上から並べた一続きの処理で、分けると順番を追いにくい（いちばん長いもので50行） |
| ☑ | 5 重なり | 単体テストのフレームを作る・読む部品を `frame.c`・`frame.h` に、やりとりの設定を `exchange.h` に、C と Rust の比べ方を `rust_parse.c` に、結合テストの準備を `conftest.py` に寄せた | 別の Claude が、直した所を読んで「達成」と判定（2026-12-26、3回目の判定）。残すもの：22（①単体テストの代役の関数と、設定の表。名前は同じでも、記録する中身と失敗の起こし方がテストごとに違う。中身まで同じ数行の代役も、テストを1つのファイルだけで読めるように残す ②`ci.yml` の2つは、別々の機械で動く仕事の準備 ③`review-before-pr.test.mjs` の2つは、どの場所で呼んだレビューかの条件。テストごとに全部の値を並べると、違いが分かる）。数えていないが残すもの：イメージの中の置き場所 `/opt/freertos`（`CMakeLists.txt`・`tools/check.sh`・`tools/os_compare.sh`）と `/opt/venv`（ビルドを始める道具ごと）。CMake・sh・Python で言葉が違い、どの道具も単独で流せるようにするため。場所を決めているのは `docker/Dockerfile` だけで、変えて直し忘れれば、ファイルが見つからずに落ちる |
| ☑ | 6 古い記述 | 使い方のコマンド、文書の場所、番号の範囲（F-1〜F-8 など）、調べる部品の名前（FreeRTOS・uv）を、今の動きに合わせた | 残り 0。3回目の判定（2026-12-26）で見つかった軽い指摘を直し、オーナーが指摘・直し方・確かめ方の表を見て「済」と決めた（2026-12-26） |
| ☑ | 7 複雑さ | `fuzz_check.c`・`fuzz_model.c` の、いくつも役割がある関数を分けた。Python は `uv run ruff check`（C901）で 0 | 別の Claude が、担当を2つに分けて読んで「達成」と判定（2026-12-26、2回目の判定）。道具（`tools/judge.py`）の残りは 0。C で10を超えたまま残す関数は8個で、ファジングだけ（`tools/c_rules.py` と同じ数え方。11〜12が7個、16が1個）：`fuzz_check.c` の `CheckSentCounters`・`Fuzz_WasStoppedBefore`・`Fuzz_CheckBefore`・`Fuzz_CheckAfter`（決まりを1つずつ順に見る）、`fuzz_fakes.c` の `Fuzz_Read` と `fuzz_frame.c` の `Fuzz_MakeFrame`（代役が起こす失敗と、フレームの種類の選び分け）、`fuzz_rx.c` の `Start`（起動の順番）と `RunOperation`（16。操作の種類ごとの1段の選び分け）。どれも深い入れ子ではなく、分けると、どの決まり・操作を見たかを1か所で追えなくなる |
| ☑ | 8 名前 | モデルの DRIVING を、C と同じ MOVING にそろえた。中身と違うテストの名前を直した | 別の Claude が、直した所を読んで「達成」と判定（2026-12-26、3回目の判定）。残すものの理由：`build_smart_unlock_model.m` の `st`（状態を描く）・`tr`（矢印を描く）は、そのファイルの中だけで使う。状態と矢印の表のように並ぶ16行を、1行ずつで読めるようにする。`tr` の引数の意味は、並びのすぐ上に書いてある。`st` は、位置のほかは状態の名前と番号なので、値で分かる |
| ☑ | 9 使っていないもの | 使っていない道具（イメージの `can-utils`）、取り込み、いつも同じ値の引数を消した | 別の Claude が、担当を2つに分けて読んで「達成」と判定（2026-12-26、2回目の判定） |
| ☑ | 10 環境や流用で変わる値 | Hook のテストの課題キーと、完了の遷移の番号・欄の ID を、`.claude/hooks/project.json` から読むようにした | 3回目の判定（2026-12-26）で見つかった軽い指摘を直し、オーナーが指摘・直し方・確かめ方の表を見て「済」と決めた（2026-12-26） |
| ☑ | 11 エラーの扱い | 戻り値を捨てる所に、捨ててよい理由を書いた。準備の失敗（`setenv` など）は、テストを落とす。`slow_fsync.c` は、設定がない・開けない・読めないときに止まる（遅くならないまま合格になるのを防ぐ）。`memmove`・`strncat` は、失敗を返さない関数として数えない | 残り 0。別の Claude が、直した所を読んで「達成」と判定（2026-12-26、3回目の判定） |
| ☑ | 13 流用の条件 | 外の部品の一覧に、ライセンスのなかった5行の条件と、配るときの確かめ方を書いた（`docs/standard/07-code-origin.md`） | 別の Claude が、担当を2つに分けて読んで「達成」と判定（2026-12-26、2回目の判定） |
| ☑ | 16 数字に名前がある | 鍵の中身の印・欄の値・保存の段・CAN ID・フレームの中の位置・優先度・車の状態などに、名前を付けた | 別の Claude が、直した所を読んで「達成」と判定（2026-12-26、3回目の判定）。残すもの：317（①時刻・車速・期限などの期待の値は、設定や C から読むと同じ誤りを両方に持つので、仕様から直に書く ②境目の値の並びは、テストの名前が意味を示す ③設定の表は、欄の名前が意味を示す ④ファジングの、入力の1バイトを割り振る境目は、起こす割合だけを決める値 ⑤バイトの大きさ・百分率など、見て分かる数） |

### PR ④：文書・図・Claude Code の設定

| 済 | 観点 | 直したもの | 結果 |
| --- | --- | --- | --- |
| ☑ | 1 先頭の説明 | 直す所はなかった | 別の Claude が、担当を2つに分けて読んで「達成」と判定（2026-12-27、1回目の判定）。残り 0 |
| ☐ | 2 流用の妨げ | Hook・スキル・文書から、課題の番号・コミットの番号・経緯・前のプロジェクトの名前を消した。README の経緯を、進み具合の表に寄せた | 1回目の判定（2026-12-27）で未達。直したので、もう一度読む。残すのは、測った日、期限の日付、書き方の見本（「DTE-12」など）、記録の文書の番号 |
| ☑ | 3 理解を助けるコメント | 直す所はなかった | 別の Claude が、担当を2つに分けて読んで「達成」と判定（2026-12-27、1回目の判定）。残り 0 |
| ☐ | 4 長さ | まだ | 残るのは `review-before-pr.mjs`（1つの判定の処理）と、この記録 |
| ☐ | 5 重なり | `answer-in-final.mjs` の2重の数え方と、`no-idle-stop.mjs`・`answer-first.mjs` の同じ文を、1つにした | 1回目の判定（2026-12-27）で未達。直したので、もう一度読む。コマンドの区切り方の重なりは、DTE-53 で `shell-commands.mjs` の1つにした |
| ☐ | 6 古い記述 | Hook の先頭の説明（見る道具・止める条件）、文書の抜粋と数、要求の番号の範囲、図2枚の文、表の抜けた行を、今のコードに合わせた。測った数には、測った版を書いた | 1回目の判定（2026-12-27）で未達。直したので、もう一度読む |
| ☐ | 7 複雑さ | 追いにくい関数13個を、DTE-53 で役割ごとに分けた（下の「長い関数の分け方」） | 1回目の判定（2026-12-27）で未達。直したので、もう一度読む |
| ☐ | 8 名前 | SWC の呼び方を「機能の部品」にそろえた | 1回目の判定（2026-12-27）で未達。直したので、もう一度読む。Hook の `splitCommands`・`stripQuoted` は、DTE-53 でなくなったか、する事に合う名前にした |
| ☐ | 9 使っていないもの | Hook の、テストだけが使う関数4つと、外で使わない公開の印15個を消した | 1回目の判定（2026-12-27）で未達。直したので、もう一度読む |
| ☐ | 10 環境や流用で変わる値 | 課題キー・欄の番号・見出しの文字を1か所から読むようにした。外の部品の版は、`tests/docs/test_code_origin.py` が Dockerfile と突き合わせる | 1回目の判定（2026-12-27）で未達。直したので、もう一度読む |
| ☐ | 11 エラーの扱い | 失敗を無視する所2つに、理由を書いた | 1回目の判定（2026-12-27）で未達。直したので、もう一度読む。`guard-no-verify` と時間切れの扱いは、守りの動きが変わるので DTE-53 で直す |
| ☐ | 12 文書の分け方 | スキルと 05 の重なりを、CLAUDE.md を指す形にした。README と SECURITY に、正とする文書を書いた | 1回目の判定（2026-12-27）で未達。直したので、もう一度読む。CLAUDE.md の中の重なりは、オーナーの承認を待つ |
| ☐ | 13 流用の条件 | 外の部品の一覧に、hatchling・Node.js・Simulink が生成した C を足し、Python の部品の例外を2つ足した | 1回目の判定（2026-12-27）で未達。直したので、もう一度読む |
| ☐ | 16 数字に名前がある | Hook の時間の上限・欄の位置・出す行の数に、名前を付けた | 1回目の判定（2026-12-27）で未達。直したので、もう一度読む |
| ☐ | 18 リンク・図と文の食い違い | 図2枚の古い文（SWC の数、鍵を持つ相手）と、日程の図を直した | 1回目の判定（2026-12-27）で未達。直したので、もう一度読む |

#### 長い関数の分け方

1回目の判定で挙がった13個。動きが変わらないことは、Hook のテストと、これまでに流したコマンドを直す前と後の Hook に渡して判断を比べることで確かめた（DTE-53）。

| ファイル | 元の関数 | 分けたあと |
| --- | --- | --- |
| `guard-commit.mjs` | `splitCommands` | なくした。`shell-commands.mjs` の `readCommands` を使う |
| `guard-inline-backslash.mjs` | `splitCommands` | 同上 |
| `guard-merge-head.mjs` | `segments`・`scan`・`mergeIn` | 同上。`gh pr merge` の読み方だけを残した |
| `guard-commit.mjs` | `isCheck` | 前に付く道具を外す `withoutRunner` と、道具ごとの表 `CHECKS` |
| `guard-done-evidence.mjs` | `evidenceTableOf` | 表に分ける `tablesOf`、列を選ぶ `evidenceColsOf`、行を見る `isUnmet` |
| `leftover-changes.mjs` | `sortChanges` | 中身を読む `hashesOf`、比べる `isSameAsMain`、名前を並べる `labelsOf` |
| `review-before-pr.mjs` | `reviewDecision` | 前の会話のレビューを集める `pastReviewsAt` と、文 `blockReason` を外へ出した |
| `review-before-pr.mjs` | `main` | 分けない。入力を読み、git に聞き、判断の関数に渡すだけで、上から順に読める。分けると、受け渡す値が増える |
| `inert-text.mjs` | `readShell` | `ShellReader` の小さな関数（区切り・つなぎ先・1語・heredoc） |
| `protect-secrets.mjs` | `copySources` | 引数の役割を決める `flagRole` と、写す元を集める `readCopyArgs` |
| `protect-secrets.mjs` | `listedRiskySource` | 一覧にする場所を取り出す `listedPaths` |

### 表にない組み合わせ

18観点 × 4つの PR ＝ 72 のうち、次の14個は、見るものがないので58個に入れていない。

| 観点 | 入れていない PR | 理由 |
| --- | --- | --- |
| 12 文書の分け方 | ①・②・③ | 文書だけの観点 |
| 13 流用の条件 | ①・② | 外の部品を取り入れる所がない |
| 14 C の決まり4つ | ③・④ | テストの C には当てない（決定）。④に C はない |
| 15 MISRA C・CERT C | ③・④ | テストの C は範囲の外（標準の決まり）。④に C はない |
| 17 層の境界 | ③・④ | SWC・BSW の層がない |
| 18 リンク・図と文の食い違い | ①・②・③ | 図とリンクがない。コメントの中の食い違いは、観点6で見る |

ファイルが増えても、58個は変わらない（観点と PR で数えるため）。

## 3. 観点と達成の線

「直すもの」「直さないもの」は、オーナーが 2026-12-23 に承認した。「達成の線」は、だれが見ても同じ判定になるように、それを数や条件で書いたもの（オーナーが 2026-12-24 に承認した）。

迷ったら「初めて見た人が、業務で使うときに困るか」で決める。

| # | 観点 | 直すもの | 直さないもの | 達成の線 | 確かめ方 | 出典 |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | 先頭の説明 | 説明がない、または役割・使い方・ほかとの関係が分からない | 設定だけの短いファイルは1行でよい | 説明がないか、役割・使い方・ほかとの関係が分からないコードが 0 | 数える・読む | [1] |
| 2 | 流用の妨げ | 流用した先で意味が通じない番号・経緯 | 要求の ID、期限・出典の日付、テストの一覧へのリンク | 課題・PR・指摘の番号、日付、経緯が 0（左の「直さないもの」は数えない） | 数える・読む | [2][3] |
| 3 | 理解を助けるコメント | コメントなしで40行以上続く。守り・順番の理由がない | 1行ごとの言いかえは足さない | テストのほかで、コメントなしで40行以上続く所が 0。守り・順番の理由がない所が 0。並べただけの表は、理由を書いて残してよい | 数える・読む | [2][3] |
| 4 | 長さ | 関数 約40行、ファイル 約500行を超え、**役割が2つ以上ある** | 役割が1つなら、長くても分けない | 500行を超えるファイルと、40行を超える関数が 0。役割が1つで分けないものは、理由を書いて残してよい | 数える | [4] |
| 5 | 重なり | 片方だけ直すと不具合になるもの | たまたま似ているもの。別の実装で突き合わせるための重なり（C と Python の暗号、ファジングの模型） | 同じ種類のファイルの中で、8行以上同じ並びが 0。書き方だけが違う似た処理は、読んで探す。残すときは、見つけた組ごとに理由を書く | 数える・読む | [5] |
| 6 | 古い記述 | 見つけたら全部 | なし | 見つけた古い記述が 0。書いてあるコマンドを流し、文書ごとにコードと突き合わせた記録がある | 数える・読む | [2] |
| 7 | 複雑さ | McCabe の複雑さが10を超える | 分けると流れを追いにくいもの（理由を書く） | 複雑さが10を超える関数が 0、または理由がある | ①② は検査（Python は `uv run ruff check`、C は `tools/c_rules.py`）、③④ は読む | [5][6] |
| 8 | 名前 | 略しすぎ。同じものを、要求・設定・C・試験で違う名前で呼ぶ | AUTOSAR で決まっている名前（`SecPdu`・`Csm` など） | 略しすぎの名前と、同じものを違う名前で呼ぶ所が 0 | 読む | [5] |
| 9 | 使っていないもの | 呼ばれない関数・使わない設定・部品・ファイル | 手で流す道具 | どこからも使われない関数・設定・部品・ファイルが 0（手で流す道具を除く） | 読む | [5] |
| 10 | 環境や流用で変わる値 | 場所・名前・上限が2か所以上にある。生成器・BSW に、この題材だけの名前が入っている | 意味が変わらない定数 | 場所・名前・上限が2か所以上にある所が 0。食い違いを見つける検査があるものは、理由を書いて残してよい。生成器と BSW に、この題材だけの名前が 0 | 読む | [7] |
| 11 | エラーの扱い | 戻り値を理由なく捨てる（`(void)`）。断った理由が、記録や終了コードに出ない | 動きを変える直しは、別の課題にする | 理由を書かずに、戻り値か例外を捨てる所が 0。断った理由が、記録か終了コードに出る | 数える・読む | [8][11] |
| 12 | 文書の分け方 | 同じ決まりが2か所以上。使い方・仕様・理由が混ざる | 守りの決まりは、Hook の文と重なってもよい | 同じ決まりを書いた所が、正とする1か所のほかに 0。使い方・仕様・理由が混ざる所が 0（守りの決まりと Hook の文の重なりは数えない） | 読む | [9] |
| 13 | 流用の条件 | 外の部品の条件（wolfSSL の GPLv3、FreeRTOS の MIT など）が、書かれていないか、今と違う | — | 使っている外の部品のうち、条件が書かれていないか、今と違うものが 0 | 読む | [10] |
| 14 | C の決まり4つ | 1つでも破っている | テストの C には当てない（決定） | 違反が 0。生成した C は、生成器のテストの設定の全部で 0 | 検査（手書きは `tools/c_rules.py`、生成した C は `tests/gen/test_generated_code.py`。どちらも開発用のイメージの中で流す） | — |
| 15 | MISRA C・CERT C | 今の検査の指摘。外した理由が、今は正しくない | 理由のある逸脱 | MISRA C の検査の指摘が 0。逸脱の理由が、全部、今も正しい。CERT C の16個の表に、空の欄と「守らない」が 0 で、書いた根拠が、許される設定の全部で正しい | 検査（cppcheck）・読む | [11] |
| 16 | 数字に名前がある | 意味の読めない数字 | 0・1 など、見て分かるもの | 意味の読めない数字が 0。見て分かるものは、理由を書いて残してよい | 数える・読む | [5] |
| 17 | 層の境界 | SWC が `Rte.h` 以外を読む。wolfSSL を `bsw/crypto/` 以外で呼ぶ | — | SWC が `Rte.h` のほかを読む所と、`bsw/crypto/` の外で wolfSSL を読む所が 0 | 数える | — |
| 18 | リンク・図と文の食い違い | 見つけたら全部 | — | 切れたリンクが 0、図と文の食い違いが 0 | 数える・読む | — |

数え方の決まり：

- 行数は、空の行を除く。複雑さ（McCabe）は「分かれ道の数＋1」のこと。C では、`if`・`for`・`while`・`case`・`&&`・`||`・`?` の数に1を足す。中身が同じ `case` の並びは、1つと数える
- 数える観点でも、機械では分からないことがある。コメントが分かりやすいか、書き方だけが違う似た処理、テンプレート（`.j2`）の関数の長さと数字、JavaScript・シェルの名前のない数字、画像の中身は、数に入らない。だから「読む」を合わせる

### 出典

1. PEP 257（先頭の説明）：<https://peps.python.org/pep-0257/>
2. PEP 8「Comments」：<https://peps.python.org/pep-0008/>
3. Google Engineering Practices（何をするかより、なぜあるかを書く）：<https://google.github.io/eng-practices/review/reviewer/looking-for.html>
4. Google Python Style Guide（約40行を超えたら、分けられないか考える）：<https://google.github.io/styleguide/pyguide.html>。C にも同じ目安を使う。約500行は、このプロジェクトの目安で、出典はない
5. Refactoring Catalog：<https://refactoring.com/catalog/>
6. ruff C901：<https://docs.astral.sh/ruff/rules/complex-structure/>
7. The Twelve-Factor App「Config」：<https://12factor.net/config>
8. PEP 20（エラーを黙って見逃さない）：<https://peps.python.org/pep-0020/>
9. Diátaxis（文書を、学習・手順・参照・説明に分ける）：<https://diataxis.fr/>
10. Choose a License：<https://choosealicense.com/no-permission/>
11. SEI CERT C Coding Standard：<https://cmu-sei.github.io/secure-coding-standards/sei-cert-c-coding-standard/rules/>（前の wiki から移った）

出典 1〜10 は、SC3-47 で確かめたもの。11 は、2026-12-23 に一覧を開いて、使う番号と題名を確かめた。

### 観点14：C の決まり4つ

オーナーが決めた。手書きの C と、生成器が作る C に当てる。テストの C には当てない。検査は `tools/c_rules.py`、決まりの説明は [03-coding.md](standard/03-coding.md)。

| 決まり | 手書きの C（18ファイル、関数 109個） | 生成した C（4ファイル、関数 26個） |
| --- | --- | --- |
| if には、コメントだけの else も書く | 87個にない | 18個にない |
| return は関数の最後だけ | 違反 0個 | 違反 0個 |
| 引数は3つまで | 8個（`Crypto_Encrypt`・`Crypto_Decrypt`・`Csm_AeadEncrypt`・`Csm_AeadDecrypt`・`MakePath`・`Replace`・`BuildNonceAndAad`・`SecPdu_Parse`） | 違反 0個 |
| if のネストは3段まで | 違反 0個 | 違反 0個 |
| 整形（clang-format） | 崩れなし（検査ずみ） | `Bsw_Cfg.c` と `Rte.h` が崩れている。main では検査していない |

（数は、直す前の main を 2026-12-24 に数えたもの）

### 観点15：見る CERT C の決まり

オーナーの承認（2026-12-23）で足した。6つの分野に絞る。**自動の検査があるのは一部だけ**なので、残りは手書きの C と生成した C を、人の代わりに Claude が読んで確かめる。結果は、決まり × ファイルの表にして残す。

| 分野 | 決まり | 何を確かめるか |
| --- | --- | --- |
| 入力の長さ | ARR30-C、ARR38-C | 配列の外を読み書きしない。`memcpy` などに、入れ物より大きい長さを渡さない |
| 整数 | INT30-C、INT31-C、INT32-C、INT34-C | 足し算・引き算で折り返さない。型を変えるときに値が欠けない。ずらす量が、型の幅より小さい |
| 戻り値 | ERR33-C、ERR34-C、POS54-C | 失敗を見落とさない。文字から数への変換の失敗が分かる |
| メモリー | EXP33-C、EXP34-C、MSC06-C | 値を入れる前に読まない。NULL の先を読まない。鍵を消す処理が、最適化でなくならない |
| 文字列 | STR31-C、STR32-C、FIO47-C | 終わりの文字の分まで場所がある。`printf` の書式と値の型が合う |
| ファイル | FIO42-C | 開いたファイルを、失敗の道でも必ず閉じる |

- 確保と解放の決まり（MEM30-C など）は対象外。C のコードは `malloc` を使っていない（使っていないことを検索で確かめる）
- MSC06-C だけは「推奨」、ほかは「必須」の決まり
- 番号と題名は公式の一覧で確かめた（2026-12-23）。決まりごとのページは、②の PR で確かめるときに読む
- 見つかったものが動きを変える直しなら、別の課題にする

### PR ② の CERT C の16個（手書きの C）

`bsw/`・`ecu_a/`・`ecu_b/` の C を全部読んで確かめた。決まりの条件と例外は、公式のページで確かめた（2026-12-24）。16個を確かめただけで、CERT C に準拠したという意味ではない。
列は、SWC＝`ecu_a/swc`・`ecu_b/swc`、通信＝`bsw/secpdu`、守り＝`bsw/challenge`・`keym`・`bswm`・`csm`・`crypto`、OS＝`bsw/os`・`os_freertos`、PC＝`bsw/platform`（`main.c` は `EcuM_Run` を呼ぶだけ）。

| 決まり | SWC | 通信 | 守り | OS | PC |
| --- | --- | --- | --- | --- | --- |
| ARR30-C | 該当なし | 守る：番号は `Bsw_Ecu.messageCount` より小さく、起動のときに表の大きさ（8）と比べる。待ちの列に、同じメッセージは1つだけ入る | 守る：同左。鍵の置き場は、メッセージの数より多く使わない | 守る：タスクの数を、始める前に上限（8）と比べる | 守る：行は、終わりの文字の分を残して止める |
| ARR38-C | 該当なし | 守る：写す長さは、写す先の大きさか、設定で40バイトまでに限った長さ | 守る：同左 | 該当なし | 守る：`CanIf` は、写す前に長さを比べる |
| INT30-C | 守る：設定した時間の分（`uint32_t` に収まる）に届いたら、数えるのをやめる | 守る：カウンターは、上限の 1024 個手前で送るのをやめる。時刻の引き算の折り返しは、わざと使う（例外 EX1。保存が一周の時間より長く止まる場合は、06 の「残るリスク」） | 守る：時刻の引き算は同左。期限の切れた問いは、時計が一周して時間内に見える前に、毎周期の処理で片付ける | 守る：時計は、わざと一周させる（例外 EX1）。Runnable の間隔は、時計とは別に数えるので変わらない | 守る：足す前に、上限と比べる |
| INT31-C | 守る：1バイトの型どうし | 守る：フレームの長さは 64 まで。1バイトずつ取り出すときは、下の8ビットだけを残す | 守る：同左 | 守る：Runnable の番号は、1バイトの型のまま渡す | 守る：io の値は、255 より小さいことを確かめてから1バイトにする。待つ時間は、周期の長さまで |
| INT32-C | 該当なし | 該当なし | 該当なし | 該当なし | 守る：時刻の差は 64 ビットで計算する。周期は、設定で決まる小さい値 |
| INT34-C | 該当なし | 守る：64 ビットの値を、いつも 8 だけずらす | 守る：同左 | 該当なし | 該当なし |
| ERR33-C | 該当なし | 守る：使うのは `memcpy`・`memset` だけ。戻り値を見なくてよい関数（例外 EX1） | 守る：同左 | 該当なし | 守る：`snprintf`・`sscanf`・`rename` は結果を見る。標準出力・標準エラーへの書き出しは見ない（例外 EX1）。`fflush` を見ない理由は、コードに書いた |
| ERR34-C | 該当なし | 該当なし | 該当なし | 該当なし | 守る：`strtoul` のあとに、終わりの文字と範囲を見る。`tick` の回数も同じにした（前は `sscanf` で、大きすぎる数の動きが決まっていなかった） |
| POS54-C | 該当なし | 該当なし | 該当なし | 守る：`sigaction` の結果を見る | 守る：開く・読む・書く・`fsync`・スレッドの開始は、結果を見る。閉じるときなど見ない所は、理由をコードに書いた |
| EXP33-C | 守る：読む前に、値を入れる | 守る：0 で埋めてから使うか、値を入れた長さまでだけを読む | 守る：問いと鍵は、値を入れられたときだけ使う | 守る：`sigaction` で読めたときだけ、その設定を使う | 守る：`sscanf` で読めた数を確かめてから、読めた分だけを使う |
| EXP34-C | 守る：変数の場所だけを渡す | 守る：問いは、NULL でないときだけ写す | 守る：鍵が見つからない（NULL）ときは、使わずに失敗を返す | 守る：タスクを作れた（NULL でない）ときだけ始める | 守る：環境変数と頼みごとの NULL を確かめる |
| MSC06-C | 該当なし | 守る：`volatile` を通して消す | 守る：wolfSSL の `wc_AesFree` が消し、そのあと `explicit_bzero` でも消す。`Csm` の鍵は、動いている間ずっと使うので消さない | 該当なし | 守る：`explicit_bzero` で消す |
| STR31-C | 該当なし | 該当なし | 該当なし | 該当なし | 守る：`%32s` に 33 バイトの場所を渡す。口の名前は、写す前に長さを比べる |
| STR32-C | 該当なし | 該当なし | 該当なし | 該当なし | 守る：行と口の名前には、いつも終わりの文字がある |
| FIO47-C | 該当なし | 該当なし | 該当なし | 該当なし | 守る：型を書式に合わせて渡す。コンパイラーの警告（`-Wall` など）でも見ている |
| FIO42-C | 該当なし | 該当なし | 該当なし | 該当なし | 守る：開いたファイルは、失敗したときも閉じる。CAN の口は、開けなかったときと、口が消えたときに閉じる。使っている口は、終わるときに OS が閉じる |

**この表で全部を通っても「CERT C に準拠した」とは書かない**。選んだ16の決まりを確かめた、とだけ書く。

## 4. 対象のファイル

GitHub に公開されていて、参照・流用される可能性があるもの。直す前の main（cabcf8a、2026-12-24）の302ファイルのうち、**232**が対象。PR ごとの数は、① 8、② 23、③ 101、④ 100。「該当の PR」は、そのファイルを全部の観点で見る PR のこと。

| 分け方 | 数 | 該当の PR | ファイル | 理由 |
| --- | --- | --- | --- | --- |
| 対象：生成器 | 8 | ① | `tools/vecugen/`（テンプレートを含む） | そのまま流用される |
| 対象：手書きの C | 23 | ② | `bsw/`・`ecu_a/`・`ecu_b/` | そのまま流用される |
| 対象：テスト・ほかの道具・ビルド | 88 | ③ | `tests/`・`tools/`（生成器を除く）・`CMakeLists.txt`・`docker/`。RTOS・MATLAB・Rust の、自分で書いたものも含む | そのまま流用される |
| 対象：設定と CI | 13 | ③ | `config/`・`.github/`・`docker-compose.yml`・`pyproject.toml`・`.clang-format`・`.dockerignore`・`.gitattributes`・`.gitignore` | 同じ環境を作るときに写される |
| 対象：Claude Code の設定 | 37 | ④ | `.claude/`・`CLAUDE.md` | Hook・スキル・決まりが流用される |
| 対象：文書と図 | 63 | ④ | `README.md`・`SECURITY.md`・`LICENSE` と、`docs/` のうち下の対象外を除いたもの | 業務の参考にされる |
| 対象外：学習マニュアル | 2 | — | `docs/manual/`（PDF・PowerPoint） | DTE-39 で直した（完了） |
| 対象外：その時の記録 | 20 | — | `docs/devlog/`・`docs/retro/`・`docs/test-plans/`・`docs/handoff.md`・`docs/backlog.md` | 書き直すと、当時の証拠でなくなる（SC3-47 の D1 と同じ） |
| 対象外：モデルの実行結果 | 42 | — | `tests/model/recorded/` | Simulink が出した記録。書き直すと、C と比べる証拠でなくなる |
| 対象外：モデルから生成した C | 7 | — | `tests/model/generated/` | Simulink Coder が作る。手で直すと、モデルと合わなくなる。あとで足したので、上の302ファイルに入っていない |
| 対象外：自分で書いていないもの | 6 | — | `docs/reference/`（外の資料の写し）、`uv.lock`（道具が作る） | 直すと、元と違うものになる |

- ① の 8 は、直す前からある生成器のファイルの数。① では、生成器のテストと、新しく作った検査の道具も見るので、[5. ファイルごとの記録](#5-ファイルごとの記録) には19ファイルある
- ② の 23 も、直す前の数。`SecPdu.c` から6つ、`NvM.c` から2つのファイルを分け、`NvM_Folder.h` を足したので、記録には32ファイルある
- 標準の文書は ④ に数えるが、[03-coding.md](standard/03-coding.md) と [04-config-and-generator.md](standard/04-config-and-generator.md) は、① の説明が今の動きと合うかを ① の観点6でも見る
- 生成した C（`build/`）は、検査するが、手では直さない。ビルドのたびに作り直されるため。悪い所があれば、生成器を直す
- 自分で書いたコードと、外の部品の見分け方は、[07 コードの出どころ](standard/07-code-origin.md) に従う
- PR を出すたびに、増えたファイルを足して数え直す

## 5. ファイルごとの記録

PR が終わるたびに、見たファイルを全部書く。

### PR ① のファイル

2章の観点ごとの行と、同じ番号を書く。番号のない観点は、線を超えた所がなかったか、2章の行に未達と書いてある。

| ファイル | 直した観点 | 直さなかった理由など |
| --- | --- | --- |
| `tools/vecugen/__init__.py` | なし | 1行の説明だけ |
| `tools/vecugen/__main__.py` | なし | 入口を呼ぶだけ |
| `tools/vecugen/cli.py` | なし | 線を超えた所がない |
| `tools/vecugen/generate.py` | 3・4・5・6・7・16 | — |
| `tools/vecugen/model.py` | 3・4・5・6・7・8・10・11・15 | `BSWM_MOTION` は BSW との約束の値。`Bsw.h` と突き合わせるので残す |
| `tools/vecugen/names.py` | 5・6・8・10・11 | この PR で新しく作った |
| `tools/vecugen/reserved.py` | — | DTE-50 で足した。数で決まる観点は、検査で 0。読んで決める観点の判定は、まだ受けていない |
| `tools/vecugen/templates/Bsw_Cfg.c.j2` | 1・3・10 | 数字は、欄の名前が意味を示すので残す |
| `tools/vecugen/templates/Rte.c.j2` | 1・3・10・14・15・16・17 | — |
| `tools/vecugen/templates/Rte.h.j2` | 1・10・14 | — |
| `tools/c_rules.py` | 3・6・10・14 | この PR で新しく作った |
| `tools/judge.py` | 6・10・16 | この PR で新しく作った。残りを数える |
| `config/c_rules.yaml` | 14 | この PR で新しく作った |
| `tests/gen/test_vecugen.py` | 2・3・4・5・10・16 | 断る設定の表を `broken.py` に分けた。残りなし |
| `tests/gen/broken.py` | 3・4・5・6・8 | この PR で、`test_vecugen.py` から分けた |
| `tests/gen/test_generated_code.py` | 5・6・10・14・16 | この PR で新しく作った |
| `tests/gen/variants.py` | 5・6・10 | この PR で新しく作った |
| `tests/gen/test_reserved_names.py` | — | DTE-50 で足した。数で決まる観点は、検査で 0。読んで決める観点の判定は、まだ受けていない |
| `tests/gen/test_ide_setup.py` | 5・6 | — |
| `tests/ci/test_c_rules.py` | 5・6・10・14 | この PR で新しく作った |
| `tests/ci/test_judge.py` | — | この PR で新しく作った |

### PR ① で直した、ほかの PR のファイル

受け持つ PR が、あとで全部の観点を見る。ここには、① で直したことだけを書く。

| ファイル | 受け持つ PR | 直した観点 | 直したこと |
| --- | --- | --- | --- |
| `config/schema/system.schema.json` | ③ | 1・9・15 | 題名、使わない欄 `role`、周期の上限 |
| `config/system.yaml` | ③ | 6・9 | `role` の欄を、コメントに変えた。鍵の値をどこから読むかの説明を、今の動きに合わせた |
| `docker/Dockerfile` | ③ | 6 | clang を何に使うかの説明を、今の動きに合わせた |
| `tests/conftest.py` | ③ | 5 | 新しく作った。イメージの中だけで流すテストの見分け方 |
| `pyproject.toml` | ③ | 5・6・7 | 複雑さの検査（C901、上限10）と、`only_in_image` の印 |
| `tools/check.sh` | ③ | 14 | 決まり4つの検査と、生成した C の整形の検査を足した |
| `tests/unit/test_rte.c`・`tests/unit/test_rte_a.c` | ③ | — | 番号・値・中身を取り違えると落ちるようにした（6章の順3） |
| `tests/mutation/mutate.py` | ③ | — | 生成器を壊す確かめを足した（7章の #14） |
| `tests/ci/test_check_script.py`・`tests/ci/test_mutation_parts.py` | ③ | 14 | 検査や、生成器を壊す確かめの呼び出しを消すと落ちるようにした |
| `tests/docs/test_readable_source.py` | ③ | 1・2 | 新しく作った。説明がないこと、番号が残ることを見つける |
| `tests/docs/test_refactoring_results.py` | ③ | — | 新しく作った。このチェックリストの抜けを見つける |
| `tests/fuzz/regressions/` の入力1つと `README.md` | ③ | — | ファジングで見つかった入力を残した |
| `docs/standard/03-coding.md` | ④ | 6・14 | 決まり4つと、今の動きに合わせた説明 |
| `docs/standard/04-config-and-generator.md` | ④ | 6 | 断る設定と、欄の説明 |

### PR ② のファイル

列の意味は、① の表と同じ。

| ファイル | 直した観点 | 直さなかった理由など |
| --- | --- | --- |
| `bsw/bswm/BswM.c` | なし | 線を超えた所がない |
| `bsw/challenge/Challenge.c` | 6・11・14 | — |
| `bsw/crypto/Crypto.c` | 5・6・11・14 | — |
| `bsw/csm/Csm.c` | 14 | — |
| `bsw/include/Bsw.h` | 6・14 | — |
| `bsw/include/Std_Types.h` | 1・16 | 1バイトのビット数と、下の1バイトを残す値に、名前を付けた |
| `bsw/keym/KeyM.c` | 5・14・16 | — |
| `bsw/os/Os.c` | 3・6・14 | — |
| `bsw/os/OsOwn.c` | 14 | — |
| `bsw/os/Os_Port.h` | なし | 線を超えた所がない |
| `bsw/os_freertos/FreeRTOSConfig.h` | なし | 線を超えた所がない |
| `bsw/os_freertos/OsFreeRtos.c` | 11・14 | — |
| `bsw/platform/CanIf.c` | 11・14 | — |
| `bsw/platform/EcuM.c` | 4・10・11・14・15・16 | — |
| `bsw/platform/NvM.c` | 4・6・7・10・11・14・16 | — |
| `bsw/platform/NvM_File.c` | — | この PR で、`NvM.c` から分けた。ファイルの読み書きだけ |
| `bsw/platform/NvM_File.h` | — | この PR で、`NvM.c` から分けた |
| `bsw/platform/NvM_Folder.h` | — | この PR で作った。環境変数の名前を、`NvM.c` と `EcuM.c` で共用する |
| `bsw/secpdu/SecPdu.c` | 4・6・11・14・16 | 送る側と、認証の計算へ渡す値と、保存を待つフレームの列を、別のファイルに分けた |
| `bsw/secpdu/SecPdu_Bind.c` | — | この PR で、`SecPdu.c` から分けた |
| `bsw/secpdu/SecPdu_Bind.h` | — | この PR で、`SecPdu.c` から分けた |
| `bsw/secpdu/SecPdu_Held.c` | — | この PR で、`SecPdu.c` から分けた。保存を待つフレームの列 |
| `bsw/secpdu/SecPdu_Held.h` | — | この PR で、`SecPdu.c` から分けた |
| `bsw/secpdu/SecPdu_Parse.c` | 14・16 | — |
| `bsw/secpdu/SecPdu_Parse.h` | 14 | — |
| `bsw/secpdu/SecPdu_Tx.c` | — | この PR で、`SecPdu.c` から分けた |
| `bsw/secpdu/SecPdu_Tx.h` | — | この PR で、`SecPdu.c` から分けた |
| `ecu_a/main.c` | なし | 入口を呼ぶだけ |
| `ecu_a/swc/KeyReceiver.c` | 14 | — |
| `ecu_a/swc/SpeedSender.c` | 5・6・11・14 | — |
| `ecu_b/main.c` | なし | 入口を呼ぶだけ |
| `ecu_b/swc/SmartUnlock.c` | 4・5・11・14 | — |

### PR ③ のファイル

列の意味は、① の表と同じ。数は、`tools/judge.py` が残りと数えたもの。残す理由は、2章の観点ごとの行にある。

| ファイル | 直した観点 | 直さなかった理由など |
| --- | --- | --- |
| `.clang-format` | なし | 線を超えた所がない |
| `.dockerignore` | なし | 線を超えた所がない |
| `.gitattributes` | なし | 線を超えた所がない |
| `.github/dependabot.yml` | なし | 残すもの：番号・日付（試すもの・決まり） 3 |
| `.github/workflows/audit.yml` | 6 | — |
| `.github/workflows/ci.yml` | なし | 残すもの：似た並び（代役・準備） 2 |
| `.github/workflows/versions.yml` | なし | 線を超えた所がない |
| `.gitignore` | なし | 線を超えた所がない |
| `CMakeLists.txt` | 1・5・6 | — |
| `config/misra-suppressions.txt` | なし | 線を超えた所がない |
| `config/schema/system.schema.json` | なし | 線を超えた所がない |
| `config/system.yaml` | なし | 線を超えた所がない |
| `docker-compose.yml` | 6 | — |
| `docker/Dockerfile` | 9 | — |
| `pyproject.toml` | 1 | — |
| `tests/ci/test_audit_native.py` | 5 | 残すもの：番号・日付（試すもの・決まり） 5 |
| `tests/ci/test_audit_workflow.py` | なし | 残すもの：期待の値・入力の列 1 |
| `tests/ci/test_c_rules_samples.py` | — | C の決まり33個の検査で足した。数で決まる観点は、検査で 0。読んで決める観点の判定は、まだ受けていない |
| `tests/ci/test_c_rules_samples_files.py` | — | C の決まり33個の検査で足した。数で決まる観点は、検査で 0。読んで決める観点の判定は、まだ受けていない |
| `tests/ci/test_c_rules_samples_flow.py` | — | C の決まり33個の検査で足した。数で決まる観点は、検査で 0。読んで決める観点の判定は、まだ受けていない |
| `tests/ci/test_check_script.py` | 1・8 | 残すもの：期待の値・入力の列 1 |
| `tests/ci/test_coverage_gaps.py` | なし | 線を超えた所がない |
| `tests/ci/test_dockerfile.py` | なし | 線を超えた所がない |
| `tests/ci/test_mutation_parts.py` | 4 | `mutate.py` を分けたので、読む先を合わせた |
| `tests/ci/test_mutation_texts.py` | 4・9 | `mutate.py` を分けたので、読む先を合わせた |
| `tests/ci/test_new_versions.py` | 2・16 | — |
| `tests/conftest.py` | なし | 線を超えた所がない |
| `tests/docs/test_code_origin.py` | 10 | ④ で足した。外の部品の版を Dockerfile と突き合わせる |
| `tests/docs/test_diagrams.py` | 2 | — |
| `tests/docs/test_no_keys.py` | なし | 線を超えた所がない |
| `tests/docs/test_readable_source.py` | なし | 残すもの：番号・日付（試すもの・決まり） 8 |
| `tests/docs/test_refactoring_results.py` | なし | 残すもの：期待の値・入力の列 1 |
| `tests/fuzz/fuzz.h` | 4・16 | `fuzz_rx.c` から分けた。共有する宣言・型・定数だけを置く。残すもの：期待の値・入力の列 1 |
| `tests/fuzz/fuzz_check.c` | 4・7 | `fuzz_rx.c` から分けた。残すもの：長さ（一続きの処理・1つの対象） 1 |
| `tests/fuzz/fuzz_common.c` | 4・5・16 | `fuzz_rx.c` から分けた。残すもの：期待の値・入力の列 9 |
| `tests/fuzz/fuzz_fakes.c` | 4・5 | `fuzz_rx.c` から分けた。残すもの：長さ（一続きの処理・1つの対象） 1 |
| `tests/fuzz/fuzz_frame.c` | 4・16 | `fuzz_rx.c` から分けた。残すもの：長さ（一続きの処理・1つの対象） 1・期待の値・入力の列 44 |
| `tests/fuzz/fuzz_model.c` | 4・7 | `fuzz_rx.c` から分けた。1つの役割（模型）なので、500行を超えても分けない。残すもの：長さ（一続きの処理・1つの対象） 2・期待の値・入力の列 1 |
| `tests/fuzz/fuzz_parse.c` | 2・5・11 | 残すもの：期待の値・入力の列 11 |
| `tests/fuzz/fuzz_rx.c` | 2・4・11・16 | 残すもの：長さ（一続きの処理・1つの対象） 3・期待の値・入力の列 15 |
| `tests/fuzz/fuzz_swc.h` | 2・5 | — |
| `tests/fuzz/regressions/README.md` | 6 | 足した入力の説明 |
| `tests/fuzz/regressions/ecu_b-dropped-counter-save-failed` | なし | ファジングが、毎回先に流す入力（文字ではない） |
| `tests/fuzz/regressions/ecu_b-key-update-after-speed-forgotten` | なし | ファジングが、毎回先に流す入力（文字ではない） |
| `tests/fuzz/regressions/ecu_b-key-update-in-the-cycle-of-speed` | なし | ファジングが、毎回先に流す入力（文字ではない） |
| `tests/fuzz/regressions/ecu_b-speed-dropped-while-saving` | なし | ファジングが、毎回先に流す入力（文字ではない） |
| `tests/fuzz/regressions/ecu_b-speed-uses-unlock-challenge` | なし | ファジングが、毎回先に流す入力（文字ではない） |
| `tests/fuzz/rust_parse.c` | 5 | `fuzz_fakes.c`・`fuzz_parse.c` に重なっていた、C と Rust の結果の比べ方 |
| `tests/fuzz/rust_parse.h` | 5 | 同上の宣言 |
| `tests/fuzz/swc_ecu_a.c` | なし | 線を超えた所がない |
| `tests/fuzz/swc_ecu_b.c` | 5・11 | — |
| `tests/hooks/answer-first.test.mjs` | 2 | — |
| `tests/hooks/answer-in-final.test.mjs` | 2・4 | `hooks.test.mjs` から分けた |
| `tests/hooks/endless-wait.test.mjs` | 2 | — |
| `tests/hooks/fix-only-and-sleep-loop.test.mjs` | 2 | — |
| `tests/hooks/guard-commit.test.mjs` | 2 | — |
| `tests/hooks/guard-delete.test.mjs` | 4 | `hooks.test.mjs` から分けた |
| `tests/hooks/guard-done-evidence.test.mjs` | 4・10 | `hooks.test.mjs` から分けた。残すもの：番号・日付（試すもの・決まり） 2 |
| `tests/hooks/guard-drive-path.test.mjs` | 2 | — |
| `tests/hooks/guard-inline-backslash.test.mjs` | 4 | `hooks.test.mjs` から分けた |
| `tests/hooks/guard-jira-execute.test.mjs` | 2・4 | — |
| `tests/hooks/guard-jira-fields.test.mjs` | 4・10 | `hooks.test.mjs` から分けた |
| `tests/hooks/guard-jira-new-shapes.test.mjs` | 10 | — |
| `tests/hooks/guard-long-foreground.test.mjs` | 4・8 | `hooks.test.mjs` から分けた |
| `tests/hooks/guard-merge-head.test.mjs` | 2 | — |
| `tests/hooks/guard-no-verify.test.mjs` | 4 | `hooks.test.mjs` から分けた |
| `tests/hooks/guard-project-checks.test.mjs` | 2 | — |
| `tests/hooks/guard-settings-stash.test.mjs` | 2・4 | `hooks.test.mjs` から分けた |
| `tests/hooks/hook-io.test.mjs` | 5 | Hook の共通の部品（`hook-io.mjs`）のテスト |
| `tests/hooks/hooks.test.mjs` | 1・2・4・9 | — |
| `tests/hooks/ide-context.test.mjs` | 2 | — |
| `tests/hooks/leftover-changes.test.mjs` | 2 | — |
| `tests/hooks/link-paths.test.mjs` | 2 | — |
| `tests/hooks/long-to-background.test.mjs` | 2 | — |
| `tests/hooks/main-checkout-stale.test.mjs` | 4 | `guard-jira-execute.test.mjs` から分けた（別の Hook のテストのため） |
| `tests/hooks/no-idle-stop.test.mjs` | 4 | `hooks.test.mjs` から分けた |
| `tests/hooks/project-settings.mjs` | 10 | Hook のテストが使う Jira の番号を、1か所で読む |
| `tests/hooks/protect-secrets-words.test.mjs` | なし | 線を超えた所がない |
| `tests/hooks/protect-secrets.test.mjs` | 2・4 | `hooks.test.mjs` から分けた |
| `tests/hooks/review-before-pr-jira-key.test.mjs` | 4 | `hooks.test.mjs` から分けた。残すもの：番号・日付（試すもの・決まり） 1 |
| `tests/hooks/review-before-pr.test.mjs` | 2・4 | `hooks.test.mjs` から分けた。残すもの：番号・日付（試すもの・決まり） 1・長さ（一続きの処理・1つの対象） 1・似た並び（代役・準備） 2 |
| `tests/integration/conftest.py` | 2・5 | — |
| `tests/integration/key_tool.py` | なし | 線を超えた所がない |
| `tests/integration/maintenance.py` | なし | 線を超えた所がない |
| `tests/integration/slow_fsync.c` | 11・16 | — |
| `tests/integration/test_attacks.py` | 5・9・16 | — |
| `tests/integration/test_bad_input.py` | 2・5 | — |
| `tests/integration/test_bench.py` | 2 | — |
| `tests/integration/test_challenge.py` | 5・16 | — |
| `tests/integration/test_key_update.py` | 5・16 | 残すもの：期待の値・入力の列 3 |
| `tests/integration/test_os_version.py` | なし | 線を超えた所がない |
| `tests/integration/test_same_key.py` | 5 | — |
| `tests/integration/test_slow_save.py` | なし | 線を超えた所がない |
| `tests/integration/test_smart_unlock_e2e.py` | 2・5・16 | — |
| `tests/integration/test_update_motion.py` | 5 | 残すもの：期待の値・入力の列 2 |
| `tests/integration/test_vehicle_speed.py` | 5・16 | 残すもの：期待の値・入力の列 1 |
| `tests/model/build_smart_unlock_model.m` | 8 | — |
| `tests/model/cases.py` | 2・16 | 残すもの：期待の値・入力の列 1 |
| `tests/model/codegen.py` | — | モデルから C を生成する課題で足した。数で決まる観点は、検査で 0。読んで決める観点の判定は、まだ受けていない |
| `tests/model/codegen_csv.c` | — | モデルから C を生成する課題で足した。数で決まる観点は、検査で 0。読んで決める観点の判定は、まだ受けていない |
| `tests/model/generate_smart_unlock_c.m` | — | モデルから C を生成する課題で足した。数で決まる観点は、検査で 0。読んで決める観点の判定は、まだ受けていない |
| `tests/model/matlab_types/rtw_continuous.h` | — | モデルから C を生成する課題で足した。数で決まる観点は、検査で 0。読んで決める観点の判定は、まだ受けていない |
| `tests/model/matlab_types/rtw_solver.h` | — | モデルから C を生成する課題で足した。数で決まる観点は、検査で 0。読んで決める観点の判定は、まだ受けていない |
| `tests/model/matlab_types/tmwtypes.h` | — | モデルから C を生成する課題で足した。数で決まる観点は、検査で 0。読んで決める観点の判定は、まだ受けていない |
| `tests/model/test_codegen.py` | — | モデルから C を生成する課題で足した。数で決まる観点は、検査で 0。読んで決める観点の判定は、まだ受けていない |
| `tests/model/export_smart_unlock_image.m` | なし | 線を超えた所がない |
| `tests/model/mutate_smart_unlock_model.m` | 3 | — |
| `tests/model/records.py` | 2・11 | — |
| `tests/model/run_all_records.m` | なし | 線を超えた所がない |
| `tests/model/run_smart_unlock_model.m` | なし | 線を超えた所がない |
| `tests/model/smart_unlock_csv.c` | 2・11・16 | 残すもの：似た並び（代役・準備） 1 |
| `tests/model/test_model.py` | 2 | — |
| `tests/model/test_smart_unlock_model.m` | 3 | — |
| `tests/mutation/mutants.py` | 4・5・6 | `mutate.py` から分けた。壊し方の一覧だけなので、500行を超えても分けない。残すもの：長さ（一続きの処理・1つの対象） 1 |
| `tests/mutation/mutate.py` | 2・4・6 | — |
| `tests/os_compare/compare.c` | 11・16 | 残すもの：期待の値・入力の列 9 |
| `tests/rust/parse.rs` | なし | 線を超えた所がない |
| `tests/unit/exchange.h` | 5 | `test_challenge.c`・`test_held.c`・`test_keym.c` で重なっていた、やりとりの設定の1行。残すもの：期待の値・入力の列 1 |
| `tests/unit/frame.c` | 5 | `test_challenge.c`・`test_held.c`・`test_keym.c` に重なっていた、フレームを作る・読む部品 |
| `tests/unit/frame.h` | 5・16 | 同上の宣言 |
| `tests/unit/nvm_inline.c` | 8 | `nvm_inline.h` の名前を変えた。中身は関数の実体なので、`.c` にした |
| `tests/unit/test_bswm.c` | なし | 残すもの：期待の値・入力の列 2 |
| `tests/unit/test_challenge.c` | 4・5・16 | 残すもの：似た並び（代役・準備） 4・期待の値・入力の列 19 |
| `tests/unit/test_held.c` | 5・16 | 残すもの：長さ（一続きの処理・1つの対象） 1・期待の値・入力の列 29 |
| `tests/unit/test_key_receiver.c` | なし | 線を超えた所がない |
| `tests/unit/test_keym.c` | 5・16 | 残すもの：似た並び（代役・準備） 5・期待の値・入力の列 14 |
| `tests/unit/test_keym_init.c` | 16 | 残すもの：似た並び（代役・準備） 2・期待の値・入力の列 10 |
| `tests/unit/test_message_limit.c` | 11 | 残すもの：似た並び（代役・準備） 2・期待の値・入力の列 3 |
| `tests/unit/test_nvm.c` | 1・11・16 | 残すもの：長さ（一続きの処理・1つの対象） 1・期待の値・入力の列 31 |
| `tests/unit/test_os.c` | なし | 残すもの：期待の値・入力の列 8 |
| `tests/unit/test_os_limit.c` | なし | 線を超えた所がない |
| `tests/unit/test_parse.c` | 6・16 | 残すもの：期待の値・入力の列 7 |
| `tests/unit/test_rte.c` | 6・16 | 残すもの：似た並び（代役・準備） 1・期待の値・入力の列 39 |
| `tests/unit/test_rte_a.c` | 1・6 | 残すもの：似た並び（代役・準備） 1・期待の値・入力の列 9 |
| `tests/unit/test_secpdu.c` | 6・16 | 残すもの：似た並び（代役・準備） 1・期待の値・入力の列 16 |
| `tests/unit/test_smart_unlock.c` | 16 | 残すもの：似た並び（代役・準備） 1・期待の値・入力の列 22 |
| `tests/unit/test_speed_sender.c` | 1 | 残すもの：期待の値・入力の列 7 |
| `tools/audit_ignore.toml` | なし | 残すもの：番号・日付（試すもの・決まり） 2 |
| `tools/audit_image.sh` | なし | 線を超えた所がない |
| `tools/audit_native.py` | 2 | — |
| `tools/c_rules_files.py` | — | C の決まり33個の検査で足した。数で決まる観点は、検査で 0。読んで決める観点の判定は、まだ受けていない |
| `tools/c_rules_flow.py` | — | C の決まり33個の検査で足した。数で決まる観点は、検査で 0。読んで決める観点の判定は、まだ受けていない |
| `tools/c_rules_syntax.py` | — | C の決まり33個の検査で足した。数で決まる観点は、検査で 0。読んで決める観点の判定は、まだ受けていない |
| `tools/c_tree.py` | — | C の決まり33個の検査で足した。数で決まる観点は、検査で 0。読んで決める観点の判定は、まだ受けていない |
| `tools/check.sh` | 6 | — |
| `tools/coverage.sh` | なし | 線を超えた所がない |
| `tools/coverage_gaps.py` | 2 | — |
| `tools/fuzz.sh` | 2・6 | — |
| `tools/ide_setup.py` | 6 | — |
| `tools/new_versions.py` | なし | 線を超えた所がない |
| `tools/os_compare.sh` | なし | 線を超えた所がない |

③ で直した、ほかの PR のファイル：

- `tools/judge.py`・`tests/ci/test_judge.py`（①）：「11月13日」を「月/日」で書いた日付も、番号と経緯（観点2）に数える。④ の残りが7増えた
- `tests/gen/test_vecugen.py`（①）：いちばん長い周期が、`CMakeLists.txt` の単体テストの周期と同じことを確かめる
- `README.md`・`docs/standard/07-code-origin.md`（④）：外の部品のライセンスの条件を足した（観点13）

### PR ④ のファイル

列の意味は、① の表と同じ。

| ファイル | 直した観点 | 直さなかった理由など |
| --- | --- | --- |
| `.claude/agents/security-reviewer.md` | なし | 線を超えた所がない |
| `.claude/agents/test-plan-reviewer.md` | なし | 線を超えた所がない |
| `.claude/hooks/answer-first.mjs` | 2・9・10 | — |
| `.claude/hooks/answer-in-final.mjs` | 2・5・6・10 | — |
| `.claude/hooks/format-and-lint.mjs` | 6 | — |
| `.claude/hooks/guard-commit.mjs` | 2 | DTE-53 で、区切り方を `shell-commands.mjs` に替え、長い関数を分けた |
| `.claude/hooks/guard-delete.mjs` | 6 | DTE-53 で、区切り方を `shell-commands.mjs` に替え、時間切れのときに止める |
| `.claude/hooks/guard-done-evidence.mjs` | 2・6・9 | DTE-53 で、表の読み方を `markdown-table.mjs` にし、長い関数を分けた |
| `.claude/hooks/guard-inline-backslash.mjs` | 6 | DTE-53 で、区切り方を `shell-commands.mjs` に替えた |
| `.claude/hooks/guard-jira-fields.mjs` | 2・6・9 | — |
| `.claude/hooks/guard-long-foreground.mjs` | 6・9 | — |
| `.claude/hooks/guard-merge-head.mjs` | 2・9・16 | DTE-53 で、区切り方を `shell-commands.mjs` に替え、時間切れのときに止める |
| `.claude/hooks/guard-no-verify.mjs` | 6 | DTE-53 で、区切り方を `shell-commands.mjs` に替え、時間切れのときに止める |
| `.claude/hooks/guard-settings-stash.mjs` | 2・9 | DTE-53 で、区切り方を `shell-commands.mjs` に替えた |
| `.claude/hooks/hook-io.mjs` | 5 | ④ で作った。入力と会話の記録の読み取りを、ここに寄せた |
| `.claude/hooks/inert-text.mjs` | 9 | DTE-53 で、長い関数を分けた |
| `.claude/hooks/japanese-reply.mjs` | 2・6・9・16 | — |
| `.claude/hooks/leftover-changes.mjs` | 6・11・16 | DTE-53 で、長い関数を分けた |
| `.claude/hooks/link-paths.mjs` | 5 | — |
| `.claude/hooks/main-checkout-stale.mjs` | 2・6・9・16 | — |
| `.claude/hooks/markdown-table.mjs` | 5 | DTE-53 で作った。表の1行の読み方を、ここに寄せた |
| `.claude/hooks/no-idle-stop.mjs` | 5 | — |
| `.claude/hooks/plain-terms.json` | 2 | — |
| `.claude/hooks/plain-terms.mjs` | 9 | — |
| `.claude/hooks/pr-command.mjs` | 4・5 | ④ で `review-before-pr.mjs` から分けた。コマンドの区切り方は DTE-53 で `shell-commands.mjs` にまとめた |
| `.claude/hooks/project.json` | なし | 線を超えた所がない |
| `.claude/hooks/protect-secrets.mjs` | 6 | DTE-53 で、長い関数を分けた |
| `.claude/hooks/review-before-pr.mjs` | 2・9 | DTE-53 で、長い関数を分けた |
| `.claude/hooks/save-agent-report.mjs` | 2・9 | — |
| `.claude/hooks/shell-commands.mjs` | 5・7 | DTE-53 で作った。コマンドの読み方を、ここに寄せた |
| `.claude/hooks/wait-needs-next.mjs` | 10 | — |
| `.claude/settings.json` | なし | 線を超えた所がない |
| `.claude/skills/away/SKILL.md` | 10 | — |
| `.claude/skills/design-decisions/SKILL.md` | なし | 線を超えた所がない |
| `.claude/skills/end-day/SKILL.md` | なし | 線を超えた所がない |
| `.claude/skills/retro/SKILL.md` | 6 | — |
| `.claude/skills/sec-check/SKILL.md` | なし | 線を超えた所がない |
| `.claude/skills/start-day/SKILL.md` | 10・12 | — |
| `.claude/skills/story/SKILL.md` | 12 | — |
| `.claude/skills/whats-new/SKILL.md` | なし | 線を超えた所がない |
| `CLAUDE.md` | なし | 線を超えた所がない |
| `LICENSE` | なし | 線を超えた所がない |
| `README.md` | 2・6・8・12・18 | — |
| `SECURITY.md` | 8・12 | — |
| `docs/c-and-rust.md` | 2・6 | — |
| `docs/c-rust-qcd.md` | 6 | — |
| `docs/claude-setup.md` | 2・6・12 | — |
| `docs/coverage-gaps.md` | 2 | — |
| `docs/design-decisions.md` | なし | 線を超えた所がない |
| `docs/design/build-and-test.md` | 6 | — |
| `docs/design/safety-and-faults.md` | 6 | 手書きの C を直したときに、抜粋を合わせた |
| `docs/design/secure-communication.md` | 6 | — |
| `docs/diagrams/README.md` | なし | 線を超えた所がない |
| `docs/diagrams/add-swc-steps.mmd` | なし | 線を超えた所がない |
| `docs/diagrams/architecture-context.mmd` | なし | 線を超えた所がない |
| `docs/diagrams/architecture-layers.mmd` | なし | 線を超えた所がない |
| `docs/diagrams/background-save.mmd` | なし | 線を超えた所がない |
| `docs/diagrams/checks.mmd` | なし | 線を超えた所がない |
| `docs/diagrams/counter-order.mmd` | なし | 線を超えた所がない |
| `docs/diagrams/defect-flow.mmd` | なし | 線を超えた所がない |
| `docs/diagrams/event-and-state.mmd` | なし | 線を超えた所がない |
| `docs/diagrams/first-hour.mmd` | なし | 線を超えた所がない |
| `docs/diagrams/five-gates.mmd` | なし | 線を超えた所がない |
| `docs/diagrams/generator-pipeline.mmd` | なし | 線を超えた所がない |
| `docs/diagrams/hooks.mmd` | なし | 線を超えた所がない |
| `docs/diagrams/issue-flow.mmd` | なし | 線を超えた所がない |
| `docs/diagrams/key-update-motion.mmd` | なし | 線を超えた所がない |
| `docs/diagrams/key-update.mmd` | なし | 線を超えた所がない |
| `docs/diagrams/lock-states.mmd` | なし | 線を超えた所がない |
| `docs/diagrams/manual-tick.mmd` | なし | 線を超えた所がない |
| `docs/diagrams/misra-scope.mmd` | なし | 線を超えた所がない |
| `docs/diagrams/one-value-flow.mmd` | 6 | 同上 |
| `docs/diagrams/os-selection.mmd` | なし | 線を超えた所がない |
| `docs/diagrams/regulation-to-evidence.mmd` | なし | 線を超えた所がない |
| `docs/diagrams/relock-guard.mmd` | なし | 線を超えた所がない |
| `docs/diagrams/replay-attack.mmd` | なし | 線を超えた所がない |
| `docs/diagrams/repository-structure.mmd` | なし | 線を超えた所がない |
| `docs/diagrams/requirement-links.mmd` | なし | 線を超えた所がない |
| `docs/diagrams/safety-or-security.mmd` | なし | 線を超えた所がない |
| `docs/diagrams/same-key-check.mmd` | なし | 線を超えた所がない |
| `docs/diagrams/security-policy.mmd` | 8 | — |
| `docs/diagrams/sprint-schedule.mmd` | 18 | — |
| `docs/diagrams/standard-reading-order.mmd` | なし | 線を超えた所がない |
| `docs/diagrams/system-overview.mmd` | なし | 線を超えた所がない |
| `docs/diagrams/traceability.mmd` | なし | 線を超えた所がない |
| `docs/diagrams/unlock-sequence.mmd` | なし | 線を超えた所がない |
| `docs/diagrams/vehicle-speed.mmd` | なし | 線を超えた所がない |
| `docs/images/autosar-stack.png` | 18 | — |
| `docs/images/relock-timing.png` | なし | 線を超えた所がない |
| `docs/images/secured-frame.png` | 18 | — |
| `docs/images/smart-unlock-model.png` | なし | 線を超えた所がない |
| `docs/matlab-trial.md` | 2・6 | — |
| `docs/model-comparison.md` | 2・6 | — |
| `docs/os-comparison.md` | 2・6 | — |
| `docs/os-exclusion.md` | なし | 線を超えた所がない |
| `docs/os-selection.md` | 6 | — |
| `docs/refactoring-2026-12-23.md` | 2・6・8 | — |
| `docs/standard/01-architecture.md` | なし | 線を超えた所がない |
| `docs/standard/02-requirements.md` | 2 | — |
| `docs/standard/03-coding.md` | 6 | C の決まりを増やしたときに直した |
| `docs/standard/04-config-and-generator.md` | 2 | — |
| `docs/standard/05-process.md` | 6・12 | — |
| `docs/standard/06-safety-and-security.md` | なし | 線を超えた所がない |
| `docs/standard/07-code-origin.md` | 6・13 | — |
| `docs/standard/README.md` | なし | 線を超えた所がない |

### PR ① の CERT C の16個（生成した C）

生成した C とテンプレートを読んで確かめた。INT30-C の例外の条件は、公式のページで確かめた（2026-12-24）。16個を確かめただけで、CERT C に準拠したという意味ではない。

| 決まり | `Rte.c` | `Rte.h` | `Bsw_Cfg.c` |
| --- | --- | --- | --- |
| ARR30-C | 守る：信号の位置は、設定の確かめで中身の長さより小さい | 該当なし | 守る：要素の数を、同じ設定から作る |
| ARR38-C | 該当なし（`memcpy` などを使わない） | 該当なし | 該当なし |
| INT30-C | 守る：時刻の引き算の折り返しは、わざと使う（例外 EX1。時計が一周しても差が正しい） | 該当なし | 該当なし |
| INT31-C | 守る：値は 0〜255 の1バイトだけ。メッセージと io の番号の定数を `uint8_t` に渡すが、数は `model.py` が8個・255個までに限るので、欠けない | 守る：定数は、スキーマが型に入る範囲だけを許す（周期は 60000 ミリ秒まで） | 守る：周期は同左。メッセージ・Runnable・io の数は、`model.py` が型に入る数までに限る |
| INT32-C | 該当なし（符号ありの計算がない） | 該当なし | 該当なし |
| INT34-C | 該当なし（ビットをずらさない） | 該当なし | 該当なし |
| ERR33-C | 該当なし（標準ライブラリを呼ばない。BSW の戻り値は、そのまま返す） | 該当なし | 該当なし |
| ERR34-C | 該当なし | 該当なし | 該当なし |
| POS54-C | 該当なし | 該当なし | 該当なし |
| EXP33-C | 守る：しまう場所は `static` で、はじめの値がある。送る中身は 0 で埋める | 該当なし | 守る：書かない欄は 0 になる |
| EXP34-C | 守る：受け取るポインターは、呼ぶ側（SWC・SecPdu）がいつも変数の場所を渡す約束。RTE では確かめない | 該当なし | 該当なし |
| MSC06-C | 該当なし（鍵を持たない） | 該当なし | 該当なし |
| STR31-C | 該当なし | 該当なし | 守る：文字列は定数だけで、書きこまない |
| STR32-C | 該当なし | 該当なし | 守る：定数の文字列なので、終わりの文字がある |
| FIO47-C | 該当なし | 該当なし | 該当なし |
| FIO42-C | 該当なし | 該当なし | 該当なし |

## 6. 直し方の設計

### いちばん大事な考え方

**生成したコードを、あとから直さない。生成器とテンプレートを直し、はじめから直す必要のないコードを出す。**

そのために、生成したコードにも手書きのコードと同じ検査をかける。破っていたら「生成器の誤り」として CI を落とす。今の設定だけでなく、生成器のテストが使ういろいろな設定から作ったコードにもかける。設定を変えたときだけ悪いコードが出る、ということを防ぐため。

### 決めたこと

| # | 決めたこと | 内容 | 理由 | 別の案 |
| --- | --- | --- | --- | --- |
| D1 | C の決まり4つの検査の作り方 | `tools/c_rules.py`。イメージにある clang-19 が出す構文の木を読む | 新しい部品を入れずに、改行や else if に惑わされず数えられる（試作で確かめた） | 文字の並びで探す：else if やコメントの中の if を数え間違える |
| D2 | 検査する範囲 | 手書きの C、今の設定から生成した C、生成器のテストの設定（はじめの案は10通りほど。今は `tests/gen/variants.py` の16通り）から生成した C | どの設定でも、はじめからきれいなコードが出ることを示す | 今の設定だけ：設定を変えた人が、悪いコードに初めて出会う |
| D3 | 引数が多い関数の直し方 | 入力と出力を、それぞれ構造体1つにまとめる | 4つの暗号の関数は、同じ形にそろう | 例外にする：決まりが守られない所が残る |
| D4 | 例外の書き方 | 例外は作らない。どうしても要るときは、理由を付けて `03-coding.md` の表に足し、検査はその表と突き合わせる | 理由のない例外が増えない | コードの中に印を書く |
| D5 | PR の分け方 | ① 検査と生成器 → ② 手書きの C → ③ テスト・道具 → ④ 文書・Hook・スキル。①で、手書きの C の今の違反は数で止める（増えたら落ちる）。②で 0 にする | 生成器を先に直すので、あとから足す信号がはじめからきれいになる | 1つの PR：差分が大きく、動きが変わったことに気づきにくい |
| D6 | ファジングのコードの分け方 | 入口・フレームを作る・共通・代役・模型・照らし合わせの6つに分け、共有する宣言は `fuzz.h` に置く。前後の版に同じ入力を流し、出来事の回数と要約が同じことを確かめた | 代役・模型・照らし合わせを、別々に読める | 1つのまま残す（前の課題の判断）。引き換えに、ほかのファイルから見える変数が増えた |
| D7 | ファジングで、スタックの深さを記録しない | `CMakeLists.txt` の `FUZZ_COVERAGE` で外す | 深さはアドレスから数えるので、起動のたびに変わることがあり、同じ種でも選ぶ入力が変わる。分けたあとの `ecu_b` を同じ種で30回流すと、結果が2種類に分かれ、外すと1種類になった | 入れたままにする：CI の NG を、手元で再現できないことがある。引き換えに、深い再帰を見つける手がかりが減る（ECU のコードは再帰を使わない） |
| D8 | 見つかるまでの件数に余裕がない壊し方 | 4つの種で、5万件を超えることがあった壊し方は、見つける入力を短くして `tests/fuzz/regressions/` に残す | コードの形が変わると選ばれる入力の順番も変わり、10万件で届かないことがある | 件数を増やす：CI が長くなり、それでも見つかる保証はない |

### 生成した C で直すところ

どれも PR ① で直した。

| # | 直す前 | 直したあと（生成器が出す形） |
| --- | --- | --- |
| G-1 | if に else がない | 何もしない側にも、理由のコメントを付けた else を出す（例：「決まりにない値。送らない」） |
| G-2 | `Rte_OnMessage` に、受信する信号ごとの処理が全部入る。信号が増えるほど長くなる | 信号ごとに `Store_<SWC の名前>_<口の名前>` という小さな関数を出し、`Rte_OnMessage`・`Rte_OnIo` は番号で振り分けるだけにする |
| G-3 | `IoHwAb_Write(0U, …)`・`messageIndex == 5U`・`>= 50U` と、数字の意味が読めない | 名前の付いた定数（例：`IO_LOCK_COMMAND`・`MESSAGE_VEHICLESPEED`。信号の位置と期限にも付ける）を、`Rte.c` の中にだけ出す。`Rte.h` に出すと、SWC から CAN のメッセージが見えてしまう。使わない定数は出さない。大文字にしたときに名前が重なる設定は、生成器が断る |
| G-4 | `Bsw_Cfg.c` の1行が200文字を超え、整形の決まりを守れていない | 欄ごとに改行した形で出す。生成したファイルにも clang-format の検査をかける |
| G-5 | テンプレートの中に条件が多く（`Rte.c.j2`）、どの設定でどの形が出るかを追いにくい | 条件の判断は Python の側（`generate.py`）へ移し、テンプレートは並べるだけにする |
| G-6 | `build_context`（76行）が、メッセージ・口・型・周期の全部を作る。`model.py` にも81行の関数がある | 役割ごとの関数に分ける |
| G-7 | 入出力やメッセージが1つもない ECU では、長さ0の配列を出す（C11 の決まりにない書き方） | その設定を、生成器が理由を付けて断る |

### C の決まりの検査の数え方

- else の中が空のときは、元の文字を読み、空白でないコメントがあるかを見る。`else {}` と `else ;` は違反
- 自分で書いたマクロの中身は対象。システムと wolfSSL のヘッダーのマクロは対象外。ヘッダーに書いた関数（inline）と、マクロで作った関数も対象
- ファイルごとに見つけた関数の数を出す。関数があるはずのファイルで 0個なら落とす（見落としを「違反 0」にしないため）。3章の観点14の表の 109個・26個を、はじめの確かめに使う
- 手書きの C の今の違反は、「ファイル × 決まり」ごとの数で止める。合計で止めると、1件直して1件足したことに気づけない
- 例外と、まだ直していない数の表は `config/c_rules.yaml` に置き、`03-coding.md` から示す（守りを外す確かめの写しには `docs/` が入らないため）

### 動きが変わらないことの確かめ方（生成器）

先に、テンプレートの分かれ道を全部通る設定の組を作り、直す前の生成結果を保存する。そのうえで、次の順に直す。

| 順 | 直すこと | 確かめ方 |
| --- | --- | --- |
| 1 | G-5・G-6（Python の側の整理） | 生成したファイルが、1バイトも変わらない |
| 2 | G-3・G-4（定数の名前・改行） | C の前処理（マクロを展開する段階）のあとの、文字の並びが同じ |
| 3 | 単体テストを先に強くする。今の偽物は、渡された番号と値を捨てている | 番号・値・中身を1つずつ取り違えると、落ちる |
| 4 | G-1・G-2（else・関数の分け方） | 3 のテストと、今ある全部のテスト |

**結果（PR ①）**：順1は、そのときの生成器のテストの設定14通りで、直す前と1バイトも同じだった。順2は、前処理のあとの56ファイルで、違いが 0 だった。順3・4は、テストがすべて合格した。

動きを変える直しが見つかったら、この課題では直さず、別の課題にする。

### 直す前の状態と、直し方（観点1〜7）

直す前の main を 2026-12-24 に数えた記録。**今の残りは2章、済の基準は3章が正**。課題番号・日付は、対象外のファイルを除いて数えた。そのあと数え方を広げた（MATLAB の `.m` の説明、日本語のすぐ隣の番号、組でなく場所の数）ので、2章の数とは合わない。

| # | オーナーの観点 | 直す前の状態 | 検討の結果（直すこと） | 終わりの条件（承認したときの文。3章の線に入れた） |
| --- | --- | --- | --- | --- |
| 1 | 各プログラムの先頭に、初見の人でも分かる説明があるか | ないのは2つだけ（`CMakeLists.txt`・`pyproject.toml`） | 2つに足す。すでにあるものは「何をするか・いつ使われるか・ほかとの関係」が分かるかを読んで直す | 説明のないプログラムが 0。検査を足して、戻らないようにする |
| 2 | コメントや文書に、作業項目・指摘・日時が残り、流用後に困らないか | 番号があるのは200行、日付があるのは73行。番号の多くは Hook のテスト（`hooks.test.mjs` だけで105行） | 番号と経緯を消し、**今もそうしている理由**だけを残す。要求の ID（SWR-xxx）は、標準の中でたどれるので残す。出典の日付・期限も残す | 残すと決めたもののほかは 0。検査を足して、戻らないようにする |
| 3 | 理解を助けるコメントが多用されているか | コメントのある行の割合：手書きの C 12%、**生成器 8%、テストの C 6%**、Hook 22%。コメントなしで40行以上続く所は、テスト以外で11か所（手書きの C 7、生成器 3、Hook 1） | 処理のまとまりごとに「何のためか」を1行足す。守り・順番・失敗したときの扱いは「なぜか」も書く。生成器は、**生成した C にもコメントが出る**ようにする | テスト以外で、40行以上コメントなしの所が 0。並べただけの表は、理由を書いて外す |
| 4 | 長過ぎるプログラムやドキュメントは無いか | 500行を超えるファイルは6つで、テストとその道具が5つ（`fuzz_rx.c` 2295行、`hooks.test.mjs` 1805行、`mutate.py` 1287行、`test_held.c` 773行、`test_nvm.c` 649行）、Hook が1つ（`review-before-pr.mjs` 537行）。40行を超える関数は、手書きの C 4、生成器 3、ファジング 10、単体テスト 1、道具 1。**文書で500行を超えるものはない** | 役割が2つ以上あるものを分ける。手書きの C は `SecPdu_Send`（51行）・`Finish`（52行）から。生成器の `check`（81行）・`build_context`（76行）・`_check_key_updates`（59行）は、PR ① で分けた。`fuzz_rx.c` は、PR ③ で分ける案を考える | 目安を超えて残すものに、理由がある |
| 5 | 類似したロジックが複数のプログラムに存在しないか | 8行以上同じ並びは10組。Hook の入力の読み方と返し方が8組、単体テストの偽物が2組（`test_keym.c` と、`test_held.c`・`test_challenge.c`） | Hook は、共通の部品に寄せる。暗号化と復号、メッセージごとの処理など、書き方が違うだけの似た処理は読んで探す | 見つけた組ごとに、寄せた・残した理由がある |
| 6 | 古くて無効なドキュメントの記載は無いか | まだ読んでいない（言葉で探すだけでは見つからないため、数は出していない） | 対象の文書を、今のコードと1つずつ突き合わせる。書いてあるコマンドは実際に流す | 文書ごとに、突き合わせた記録がある |
| 7 | 複雑性が高いプログラムになっていないか | 分かれ道の数（McCabe の複雑さ）が10を超える関数：手書きの C は1つ（`NvM_ReadCounter` 11）、生成した C は 0、生成器は3つ（`check` 20、`_check_key_updates` 18、`_check_challenges` 11）、ファジングは13（最大は `CheckBefore` の37）。Hook は、まだ測っていない | 生成器の3つは、PR ① で、確かめることごとの関数に分けた。`NvM_ReadCounter` は PR ② で直す。ファジングは、模型の読みやすさを見て、分けるか理由を残す | 10を超えるものが 0、または理由がある。ruff（C901）と C の検査に足して、戻らないようにする |

## 7. テストの一覧

「完了条件」の番号は、Jira の DTE-31 の完了条件の番号。

| # | 種類 | 入力・条件 | 期待する結果 | 完了条件 |
| --- | --- | --- | --- | --- |
| 1 | 検査のテスト | 決まりを1つずつ破った小さな C（else なし・`else {}`・`else ;`・途中の return・引数4つ・if 4段）。同じ誤りを、`#include` のあとの関数・マクロで作った関数・ヘッダーの関数にも入れる | それぞれ、決まりの名前・関数・行を出して落ちる | 3 |
| 2 | 検査のテスト | 守った C（else if の並び・引数3つ・if 3段・戻り値なしの関数・システムのヘッダーのマクロ） | 通る | 3 |
| 3 | 検査のテスト | clang が読めない C・対象のファイルが0件・関数があるはずのファイルで0個 | 落ちる | 3 |
| 4 | 検査のテスト | 例外：理由がある／理由が空／当てはまる所がもうない | 順に、通る／落ちる／落ちる | 3 |
| 5 | 検査のテスト | 今の違反の数の表：同じ合計のまま、別のファイルで1件増やす | 落ちる。② の PR のあとは、表そのものを消す | 3 |
| 6 | CI の設定 | `tools/check.sh` に、手書き・生成した C の検査がある。コンテナの中では、clang がなくて飛ばすことを許さない | 呼び出しを消すと落ちる | 3 |
| 7 | 生成器 | 分かれ道を全部通る設定の組：今の設定、CAN から受け取らない ECU、NONE のある・ない出来事、範囲なし・0から・0以外から、期限あり・なし、「分からない」のある・ない型、問いを使わないメッセージ、31文字の名前 | 全部の生成したコードが、4つの決まり・整形・コンパイラーの警告を通る。どの分かれ道も1回は通った。1行の長さ（110文字）は、今の設定だけで見る（名前の長さで変わり、設定を書く人には直せないため） | 3 |
| 8 | 生成器 | 入出力がない・メッセージがない・大文字にすると名前が重なる設定 | 理由を出して断る | 4 |
| 9 | 生成器 | 今の設定から生成した C | MISRA C の今の検査（SWC・BSW と一緒に渡す）を通る。ほかの設定は対応する SWC がなく、使っていない関数の指摘が出るので、対象にしない | 3 |
| 10 | 生成器 | 上の「動きが変わらないことの確かめ方」の 1・2 | 差が 0 | 4 |
| 11 | 単体 | RTE の偽物が、番号・値・中身を確かめる | 直す前のコードで通り、番号か値を取り違えると落ちる | 4 |
| 12 | 単体・結合・攻撃・ファジング | 今ある全部 | 直す前のテストの名前が全部残り、すべて合格 | 4・7 |
| 13 | 守りを外す確かめ | `mutate.py` の全部。else と引数の直しで文が変わる壊し方は、書き直す | 壊し方の名前が全部残り、すべて落ちる。書き直したものは、前と後の対照表を PR に載せる | 4 |
| 14 | 守りを外す確かめ | テンプレートの else を1つ消す／理由のコメントを消す／整形を崩す。`mutate.py` に、生成器のテストを流す区分を足す（今は単体と結合だけを流すので、そのままでは気づけない） | #7 が、その決まりの名前を出して落ちる | 3 |
| 15 | 文書 | 「ファイルごとの記録」に、その PR の対象のファイルが全部ある（道具が中を読まない、図の画像とファジングの入力も書く） | 抜け 0件。各 PR で、その PR の分を埋める | 2 |
| 16 | 検査のテスト | 先頭の説明がないファイル、課題番号・経緯のあるコメント、分かれ道が11の C の関数を、1つずつ入れる | それぞれ、ファイルと行を出して落ちる。要求の ID・期限・出典の日付では落ちない | 2 |
| 17 | 静的解析 | ruff に C901（上限10）を足す | 生成器の3つを直す前は落ち、直したあとは通る | 2 |
| 18 | 文書 | チェックリスト | 58個すべての行が1つずつあり、空の欄がない。☑ の行は、数える観点の残りが 0。1行消すと落ちる | 5 |
| 19 | 文書 | 「見る CERT C の決まり」の16個 × 手書き・生成した C のファイルの結果の表 | 抜け 0件。1行消すと落ちる | 3・6 |

今あるテストのうち、生成したコードの文字を直接見ているもの（`test_vecugen.py` の数か所）は、形が変わると落ちる。見ている値（50・30 など）はそのまま残し、探し方だけを直す。

## 8. 観点の選び方

- 1〜7：オーナーが SC3-47 で挙げた、中心の観点
- 8〜13：SC3-47 で承認された観点を、C と車載に合わせたもの
- 14〜18：この課題で足したもの

抜けがないかを、ソフトウェアの品質の国際規格（ISO/IEC 25010:2023）の9特性・40副特性と突き合わせて確かめた。

扱いの意味：**直す**＝この課題で見つけて直す（番号は上の観点）。**守る**＝動きに関わるので変えず、直す前と後のテストで同じことを確かめる。**対象外**＝当てはまるものがない。不足が見つかったら、別の課題にする。

意味は要約で、規格の文ではない。特性の名前と訳は、SC3-47 の一覧を使った（規格の本文は有料なので、読んでいない）。

| 品質特性 | 副特性 | 意味 | このプロジェクトで見ること | 扱い |
| --- | --- | --- | --- | --- |
| 1 機能適合性 | 機能完全性 | 必要な機能がそろっている | `02-requirements.md` の要求に、すべてテストがある | 守る |
| | 機能正確性 | 結果が正しい | 10秒ちょうどの再ロック、車速の境目、カウンターの値 | 守る |
| | 機能適切性 | 目的の達成に役立つ | 標準の手順だけで、新しい信号を足せる | 守る |
| 2 性能効率性 | 時間効率性 | 応答・処理の速さ | 10 ms の周期の中で終わる。実物の ECU の速さは測れない | 守る |
| | 資源効率性 | 使う資源の量 | 動かしている間に、メモリーを新しく取らない | 守る |
| | 容量満足性 | 扱える量の上限 | メッセージ8個、中身40バイト、1周期64フレームの上限で断る | 守る |
| 3 互換性 | 共存性 | 同じ環境のほかに悪影響がない | 試験ごとに、別の仮想 CAN の口を使う | 守る |
| | 相互運用性 | ほかと情報をやり取りできる | フレームの形。C（wolfSSL）と Python（OpenSSL）で読み合える | 守る |
| 4 インタラクション能力 | 適切度認識性 | 自分の目的に合うと分かる | README で、何のためのものかが分かる | 直す：6・12 |
| | 習得性 | 使い方を学べる | 初めての人が、最初の1時間の手順をたどれる | 直す：1・12 |
| | 運用操作性 | 操作しやすい | 検査が1つのコマンドで流れる | 守る |
| | ユーザーエラー防止性 | 間違った操作を防ぐ | 設定の誤りを、生成器が理由を付けて断る | 直す：11（G-7 も） |
| | ユーザーエンゲージメント | 使い続けたくなる見せ方 | 画面がない | 対象外 |
| | 包摂性 | さまざまな人が使える | 図に、代わりの文がある。色だけで区別しない | 直す：18 |
| | 利用者支援性 | さまざまな人への手助け | 専門の言葉に、一言の意味がある | 直す：8・12 |
| | 自己記述性 | 説明書がなくても分かる | 先頭の説明、設定の YAML のコメント、エラーの文 | 直す：1・3・6 |
| 5 信頼性 | 無欠陥性 | ふつうの使い方で欠陥なく動く | 全部のテストの名前と結果が、直す前と同じ | 守る |
| | 可用性 | 必要なときに使える | CAN の口が切れて戻ったあとも、動き続ける | 守る |
| | 障害許容性 | 一部が壊れても動く | 送信・保存の失敗を、黙って見逃していないか | 直す：11 |
| | 回復性 | 壊れたあとに元へ戻せる | 急に電源が切れても、カウンターと鍵が壊れない。整備の手順 | 守る |
| 6 セキュリティ | 機密性 | 見てよい人だけが見られる | 鍵をログに出さない。使い終わった中身を消す | 守る |
| | 完全性 | 許可なく変えられない | 改ざんしたフレームを断る | 守る |
| | 否認防止性 | したことを後から否定できない | 送り手と受け手が同じ鍵を持つので、どちらが作ったかを第三者に示せない | 対象外 |
| | 責任追跡性 | だれがしたかをたどれる | 断った理由と、対象のメッセージの記録 | 守る |
| | 真正性 | 本物だと確かめられる | 認証と、毎回変わる問い | 守る |
| | 抵抗性 | 攻撃を受けても動き続ける | 攻撃のテストとファジングのあとも、正規の要求が通る | 守る |
| 7 保守性 | モジュール性 | 1か所の変更が、ほかに響きにくい | 層の境界、長いファイル、重なり | 直す：4・5・17 |
| | 再利用性 | ほかでも使える | 課題番号、題材だけの名前、ライセンス | 直す：2・10・12・13 |
| | 解析性 | 影響・原因・直す場所が分かる | 説明、コメント、名前、複雑さ、数字の意味 | 直す：1・3・6・7・8・16 |
| | 修正性 | 欠陥を入れずに直せる | 重なり、使っていないもの、C の決まり、MISRA C | 直す：5・9・14・15 |
| | 試験性 | 確かめやすい | 複雑な関数。時間を手で進められる作り | 直す：4・7 |
| 8 柔軟性 | 適応性 | 違う環境に合わせられる | マイコンに頼る所が `bsw/platform` に集まっている | 直す：10・17 |
| | 拡張性 | 量の増減に合わせられる | 信号・メッセージが増えても、生成した C が読みにくくならない（G-2） | 直す：4・7 |
| | 設置性 | 入れる・外すが簡単 | イメージを作るコマンドと手順の文書 | 直す：6・12 |
| | 置換性 | ほかの製品と置き換えられる | 暗号は `bsw/crypto`、OS は `bsw/os` だけを替えればよい | 直す：17 |
| 9 安全性 | 運用制約性 | 危険な状態にならない範囲で動く | 走行中は解錠と鍵の更新を断る | 守る |
| | リスク識別性 | 危険につながる事象を見つける | ドアの状態・車速が「分からない」ことを見分ける | 守る |
| | フェールセーフ性 | 失敗したとき安全な側に倒れる | 開いているドアを自動で施錠しない。鍵が壊れていれば起動しない | 守る |
| | 危険警告性 | 危険を知らせる | ドアの異常（`door_fault`）を出す | 守る |
| | 安全統合性 | ほかと組み合わせても安全 | 2つの ECU をつないだ結合テスト。安全とセキュリティがぶつかる所の表 | 守る |

数：直す 16、守る 22、対象外 2。

**検討して分かったこと**

- SC3-47 で対象外だった**安全性の5つは、ここでは「守る」に変える**。自動再ロックと走行中の制限があるため。実際の人や車を動かすわけではないので、機能安全の証明にはならない
- 40の副特性のうち「直す」ものは、すべて 1〜18 の観点で見られる。**新しい観点は要らなかった**
- 「守る」ものは、直しの前と後で、テストの名前と結果が同じことで確かめる

## 9. 完了条件との対応

| Jira の完了条件 | 確かめる所 | 7章のテスト |
| --- | --- | --- |
| 1 観点の一覧の承認 | 3章。2026-12-23 にオーナーが承認 | — |
| 2 直したファイルと、直さなかったファイル（理由） | 5章 | #15〜#17 |
| 3 C の決まり4つ | 3章の観点14、`tools/c_rules.py` | #1〜#7・#9・#14・#19 |
| 4 PR のマージと CI | GitHub の PR と CI の実行 | #8・#10〜#13 |
| 5 58個すべてが「済」 | 2章。全部が ☑ になること | #18 |
| 6 済かどうかを、18の観点のすべてで「達成の線」だけで決める。残したものには、理由がチェックリストのその行にある | 2章と、3章の達成の線。品質特性で「直す」とした16の副特性（8章）も、対応する観点の結果で見る | #19 |
| 7 「守る」22の副特性 | 8章。直す前のテストの名前が全部残り、すべて合格 | #12 |

## 10. 見積もりと決定の履歴

| 時点 | ポイント | 理由 |
| --- | --- | --- |
| はじめ | 5 | |
| 2026-12-23 | 8 | PR が4つに分かれ、守りのコード（暗号の関数の引数）にも手が入るため |
| 2026-12-24 | 13 | 対象が176から232ファイルに、else の説明がない if（手書きの C）が60から87に増え、`fuzz_rx.c` を分ける検討も加わったため |

文書とコードの突き合わせ（観点6）で大きく増えたら、オーナーに相談する。

| 日 | オーナーの決定 |
| --- | --- |
| 2026-12-23 | 目的・対象・18観点・副特性の扱いを承認（58個を、完了条件で全部受け止めることが条件）。生成した C は直さず、生成器を直す。C の決まり4つは、テストの C に当てない |
| 2026-12-24 | 見積もりを13ポイントにする。③④ は別の課題に分けず、58個すべてをこの課題で終わらせる。管理は、チェックリスト1枚にする |
| 2026-12-24 | 達成の線を承認。完了条件5を「58個すべてが済」、6を「18の観点のすべてを、達成の線だけで判定する」に書き直す |
| 2026-12-25 | 別の Claude が読む回数の上限を、PR ごとに3回にする（② から）。残った軽い指摘は、直しの表を見てオーナーが「済」かを決める。理由は、費用対効果 |

### 判定の回数を3回までにした根拠

① は、上限がなかったので9回まで続いた。回ごとに見つけたものは次のとおり。「有益さ」は、作業をした Claude の評価。

| 回 | 見つけたもの | 有益さ |
| --- | --- | --- |
| ① 1回目 | 型の変換の決まり（INT31-C）の未達、どこも読んでいない設定の欄、2通りの名前 | 高い |
| ① 2〜4回目 | 消えた出来事の古い説明、関数の説明、数字の名前 | 中 |
| ① 5回目 | 標準の MISRA C の図に、部品が4つ足りない | 中。適用の範囲を読み違える |
| ① 6〜9回目 | 説明の言い回し、値の置き場所、似た処理 | 低い |
| ② 1回目 | 期限の切れた問いが有効に戻る（DTE-51）、周期が長すぎる設定を通す（DTE-52） | いちばん高い。守りと動きの不具合 |
| ② 2回目 | `Challenge_MainFunction` を受け手でも呼ぶことが、説明にない。ほか5件 | 中 |

① で、読んで決める11個のうち「達成」になった数（合計）は、2回目 3、3回目 6、4回目 7、6回目 8、8回目 9、9回目 11。

- **3回にした理由**：動きと守りの問題は、① も ② も1回目で見つかった。4回目からあとは、1回ごとに「達成」が増える数が0〜2個で、見つかるものも説明と置き場所だけだった。毎回、全部のファイルを読み直す費用に見合わない
- **見逃すおそれ**：① の5回目（図の部品の抜け）のような指摘は、3回では見つからないことがある。5回にすれば届くが、費用対効果で採らなかった
- **残るもの**：① の実績では、3回で11個のうち5個が「達成」にならない。その分は、オーナーが直しの表で決める
- **確かめられなかったこと**：① の回ごとの報告の全文は残っていない。上の表は、2章の「結果」とコミットの題から作った。2〜4回目の細かい内訳は分からない
