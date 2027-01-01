# C の書き方の決まり（OK の例と NG の例）

C の書き方の決まり64件を、決まり・理由・NG の例・OK の例の順に書く。C の書き方の決まりは、このファイルが全部。頼っている前提・MISRA C の扱い・Python は [03-coding.md](03-coding.md)。

- 見出しの「旧」は、前の番号。前の PR・Jira の記録は、この番号で引く。「なし」は、番号を付けずに書いていたもの
- 例は、説明する決まりだけに絞った。途中を省いた例もある
- 「弱い所」は、その決まりと引き換えに受け入れたこと
- 「近い CERT C」は、ねらいが近い決まりの番号（[手元の写し](../reference/cert-c/README.md)）で、準拠を意味しない

## 当てる範囲

手書きの C（`bsw/`・`ecu_a/`・`ecu_b/`・`tests/`）と生成した C に当てる。Simulink が生成した C（`tests/model/generated/`）は、手で直さないので当てない。テストの C も同じ扱いで、ファジング（`tests/fuzz/`）と、2つの OS の比較（`tests/os_compare/`）も含む。

どの決まりにするかは、オーナーが決めた。「理由」は、C の一般的な誤りとこのコードに照らして書いた。

## インクルードの補足（C09）

- `uint8_t` などの型と、`TRUE`・`FALSE` は、`Std_Types.h` が渡す（AUTOSAR と同じ形）。型だけのために `<stdint.h>` を取り込まない
- 自分のヘッダーが取り込んだものは、C でもう一度取り込まなくてよい
- ほかの取り込みがすでに渡すヘッダーは、重ねて取り込まない（`Rte.h` を取り込むなら、`Std_Types.h` は要らない）
- テストの C（`tests/`）に当てるのは、C09-03 のうち「使わないものは取り込まない」と、上の「重ねて取り込まない」だけ。代役を作るために、層をまたいで取り込むため
- `tools/c_includes.py` が確かめる。表に書いていない標準・外の名前を、取り込まずに使ったことは見つけられない

## 例外

例外は4つだけ。

- C03-05 は `const` の表を対象にしない（作る所で値を並べるしかない）
- C02-01 は表を定義する所の値を対象にしない
- C03-01 は `char` と、外の API が決めた型（`main` の `int`、`read` の戻り値など）を対象にしない
- C03-03・C07-05・C07-08 は、外の部品（FreeRTOS・pthread・libFuzzer など）が決めた形を対象にしない

## 条件・引数・return に書ける値

| 書くもの | 条件（C05-01・C05-06） | 引数（C04-04） | return（C04-06） |
| --- | --- | --- | --- |
| 変数、構造体の欄、配列の要素 | 書ける | 書ける | 書ける |
| 名前付きの定数（`E_OK` など） | 書ける | 書ける | 書けない。変数に入れて返す |
| アドレス（`&a[INDEX]`） | 書ける | 書ける | 書けない。変数に入れて返す |
| 数や文字列をそのまま | 書けない。名前を付ける | 書けない。名前を付ける | 書けない。変数に入れて返す |
| 計算、`!`、関数の呼び出し、`sizeof` | 書けない | 書けない | 書けない |

`if (ready)` のように、比べずに値だけを書くこともできない。`if (ready == TRUE)` と書く。`sizeof` は、`#define FRAME_LENGTH (72U)` のように数で名前を付け、数が合っていることを、単体テストの関数の中で確かめる（`TEST_ASSERT_EQUAL_size_t(sizeof(struct canfd_frame), FRAME_LENGTH);`）。

## 間違えやすい書き方

| 場面 | 書き方 |
| --- | --- |
| 1周期の中のくり返し | 回数に上限のある `for`。`for (; 条件;)` は `while` と同じなので使わない |
| ECU の主ループ・OS のタスク・保存のプロセスの本体 | `for (;;)`。わざと無限にするのは、この3か所だけ |
| 相手の応答を待つくり返し | 回数に上限のある `for` で、1回ごとに短く休む。応答は来ないことがあるので、必ず上限を付け、過ぎたら失敗にする（`NvM.c` の `NvM_Stop`、`NvM_Lock.c`） |
| アドレスを渡す作業用の値 | 関数の中の `static`。使うたびに値を入れ直す。鍵が入るものは、使い終わったらすぐ消す |
| 関数の結果で分ける | 先に呼んで変数に受け、比べる：`result = Open();` `if (result == E_OK)` |
| 2つ以上の条件で分ける | `if` の条件に、1つずつ `( )` で囲んで書く：`if ((path != NULL) && (data != NULL))`。`&&` の左が成り立たなければ、右は読まれない |
| 配列の番号・指す先に使う関数の結果 | `t[Get()]`・`Find()->x` も、式の中の呼び出し。先に変数に受ける |
| 構造体を作る所 | 関数の外で、名前を付けて作る。関数の中や、名前のない構造体は、道具が大きさを確かめられないので NG になる |
| 途中でやめるくり返し | `for` の条件は回数だけにし、中の `if` で、残りの回は何もしない |
| 起動のときの値 | ファイルの変数は 0 から始まる。0 でない値は、初期化の関数で入れる |

C06-03 が見るのは、成否や長さを返す関数。`memcpy`・`memset`・`strcpy` は、渡したポインターをそのまま返すだけで、失敗を知らせないので、`(void)` だけを付ける。

## 確かめる道具

CI は、どの PR でも流す。1つでも破っていれば赤になる。

| 確かめるもの | 件数 | 決まり |
| --- | --- | --- |
| `tools/c_rules.py` | 48 | 下の行にないもの全部 |
| `tools/c_includes.py` | 6 | C09-01〜C09-05、C10-01（SWC は `Rte.h` だけ） |
| `tools/judge.py`（結果を `tests/docs/test_refactoring_results.py` が見る） | 4 | C01-01（先頭の説明）、C01-07（40行以上コメントなし）、C02-01（数字の名前）、C06-03（戻り値を捨てる理由）。書いてあるかだけを見るので、分かりやすいかは人か AI が読む |
| コンパイラー | 1 | C08-01（警告を誤りとして扱う） |
| テスト・ASan・cppcheck と、人か AI のレビュー | 5 | C07-06（配列の範囲）、C10-02〜C10-05。テストは、試した入力の分だけ |

例外を足すときは、理由も書いて [config/c_rules.yaml](../../config/c_rules.yaml) に置く。決まりを足して、すぐに全部を直せないときは、まだ直していない数を `remaining` に書く（今は空。増えると検査が落ちる）。生成した C が破っていたら、生成したファイルではなく生成器を直す。

1つのファイルは500行まで。手書きの C と、`config/system.yaml` から生成した C に当てる。生成した C の行数は口（SWC の出入り口）の数で増えるが、500行を超える設定を、生成器は断らない。この決まりは、人が読んで直すファイルを短く保つためのもので、生成した C は手で直さないため。

## 目次

| 章 | 中身 | 件数 |
| --- | --- | --- |
| [C01](#c01-ファイルの構成) | ファイルの構成 | 8 |
| [C02](#c02-名前と定数) | 名前と定数 | 4 |
| [C03](#c03-型と変数) | 型と変数 | 9 |
| [C04](#c04-関数) | 関数 | 7 |
| [C05](#c05-条件とくり返し) | 条件とくり返し | 8 |
| [C06](#c06-式と計算) | 式と計算 | 7 |
| [C07](#c07-ポインターとメモリー) | ポインターとメモリー | 8 |
| [C08](#c08-ビルド) | ビルド | 3 |
| [C09](#c09-インクルード) | インクルード | 5 |
| [C10](#c10-層と守り) | 層と守り | 5 |

## C01 ファイルの構成

### C01-01（旧24）

**決まり**：ファイルの先頭に、役割の説明を書く

**理由**：開いた人が、そのファイルの役割をすぐ分かる。

**NG の例**

```c
#include "Csm.h"
```

**OK の例**

```c
/* 暗号サービス：鍵を選び、暗号ドライバーに渡す */
#include "Csm.h"
```

### C01-02（旧46）

**決まり**：上から、`#include`・`#define`・型・プロトタイプ宣言・ファイルの変数・関数の順に書く

**理由**：どのファイルでも、同じものが同じ場所にある。

**弱い所**：使う所の近くに置けない。

**NG の例**

```c
static uint8_t Count;
#define LIMIT (4U)
#include "Dem.h"
```

**OK の例**

```c
#include "Dem.h"

#define LIMIT (4U)

static void Add(void);

static uint8_t Count;
```

### C01-03（旧3）

**決まり**：ヘッダーに書くのは、ほかのファイルに見せる関数の宣言・定数・型と、`extern const` の変数の宣言だけ

**理由**：ヘッダーに変数の本体を書くと、取り込んだファイルごとに別の変数ができるか、名前がぶつかる。書き換えられる変数を見せると、だれが変えたか追えない。

**近い CERT C**：DCL40-C・DCL19-C

**NG の例**

```c
/* Os.h */
extern uint32_t Tick; /* だれでも書き換えられる */
```

**OK の例**

```c
/* Os.h */
uint32_t Os_GetTick(void);
extern const Os_TaskConfig Os_Tasks[];
```

### C01-04（旧4）

**決まり**：ヘッダーの全体を `#ifndef`・`#define`・`#endif` で囲む（`#pragma once` は使わない）

**理由**：2回取り込んだとき、構造体や列挙を2回定義して、コンパイルが止まることを防ぐ。

**近い CERT C**：PRE06-C

**NG の例**

```c
/* Os.h */
#pragma once
uint32_t Os_GetTick(void);
```

**OK の例**

```c
/* Os.h */
#ifndef OS_H
#define OS_H

uint32_t Os_GetTick(void);

#endif
```

### C01-05（旧23）

**決まり**：関数は40行、ファイルは500行まで（空の行とコメントも数える）

**理由**：関数が1画面に入る。役割が2つになったことに気づける。

**弱い所**：ファイルと関数の数が増える。

**NG の例**

```c
static void Work(void)
{
    /* 読む・確かめる・書く が、100行続く */
}
```

**OK の例**

```c
static void Work(void)
{
    ReadInput();
    CheckInput();
    WriteOutput();
}
```

### C01-06（旧7）

**決まり**：コメントは `/* */` だけ

**理由**：書き方が1つにそろう。`//` は、行の終わりが `\` だと、次の行までコメントになる。

**近い CERT C**：MSC04-C

**NG の例**

```c
// 前の周期の値
```

**OK の例**

```c
/* 前の周期の値 */
```

### C01-07（旧25）

**決まり**：40行以上、コメントなしで続けない

**理由**：なぜそうするかを、読む人に残す。

**NG の例**

```c
/* コメントのない行が、40行以上続く */
```

**OK の例**

```c
/* 受信のあとに進めると、SWC から数えた時間が1周期長くなる */
Os_AdvanceTick();
```

### C01-08（旧なし）

**決まり**：1つの関数の複雑さ（分かれ道の数＋1）は10まで。中身が同じ `case` の並びは、1つと数える

**理由**：読む人とテストが、全部の道を追えるようにする。

**NG の例**

```c
static void Run(uint8_t event)
{
    /* if と case が、合わせて10個以上ある */
}
```

**OK の例**

```c
static void Run(uint8_t event)
{
    if (event == EVENT_UNLOCK)
    {
        HandleUnlock(); /* 中の分かれ道は、それぞれの関数で数える */
    }
    else
    {
        HandleOther(event);
    }
}
```

## C02 名前と定数

### C02-01（旧5）

**決まり**：数字を直に書かず、名前を付ける（計算の中の 0 と 1 は書いてよい）

**理由**：数字の意味が分かる。同じ値を直すときに、1か所で済む。

**近い CERT C**：DCL06-C

**NG の例**

```c
limit = 1000U;
```

**OK の例**

```c
#define RELOCK_TICKS (1000U) /* 10秒 */

limit = RELOCK_TICKS;
```

### C02-02（旧48）

**決まり**：`#define` の値は、定数か文字列1つだけにする（計算・`sizeof`・ほかの `#define` の名前を書かない）

**理由**：展開したあとの値が、見たとおりになる。計算の順番の誤りが起きない。

**弱い所**：計算の結果を数で書くので、元の値とずれないように、単体テストで確かめる。ビルドでは止まらない。

**近い CERT C**：PRE00-C

**NG の例**

```c
#define LINE_LENGTH (128U)
#define LINE_END (LINE_LENGTH - 1U)
```

**OK の例**

```c
#define LINE_LENGTH (128U)
#define LINE_END (127U)

/* 単体テストの中で */
TEST_ASSERT_EQUAL_UINT32(LINE_LENGTH - 1U, LINE_END);
```

### C02-03（旧34）

**決まり**：`#define` の値を `( )` で囲む

**理由**：`-1` や型の付いた値でも、使う場所によって意味が変わらない。囲むかどうかを、毎回考えなくてよい。

**近い CERT C**：PRE02-C

**NG の例**

```c
#define POSIX_FAILED -1
```

**OK の例**

```c
#define POSIX_FAILED (-1)
```

### C02-04（旧49）

**決まり**：1つのファイルの中で、大文字と小文字だけが違う名前を付けない

**理由**：打ち間違えても、意味の違う別の変数としてコンパイルが通ってしまう。

**弱い所**：名前が長くなる。列挙の値とマクロ、別のファイルの名前とは比べない。

**近い CERT C**：DCL02-C

**NG の例**

```c
static uint32_t Counter[MAX_MESSAGES]; /* 表 */
uint32_t counter;                     /* 届いた番号 */
```

**OK の例**

```c
static uint32_t LastCounters[MAX_MESSAGES];
uint32_t counter;
```

## C03 型と変数

### C03-01（旧27）

**決まり**：整数は符号なしだけ。例外は、外の関数が決めた型の値（Linux の `open` が返す `int` など）だけで、受けたらすぐ確かめる

**理由**：符号ありの計算は、あふれたときの結果が C の規格で決まっていない。符号ありと符号なしを混ぜて比べる誤りも減る。

**弱い所**：負の値を扱えない。引き算は、先に大小を確かめる。

**近い CERT C**：INT32-C

**NG の例**

```c
int32_t count;

count = -1; /* 「まだない」の印 */
```

**OK の例**

```c
uint32_t count;
uint8_t isCounted;
int file;

isCounted = FALSE;
file = open(path, O_RDONLY); /* 型は Linux が決めている */
if (file >= FIRST_FILE)
```

### C03-02（旧44）

**決まり**：`bool` を使わず、`uint8_t` と `TRUE`・`FALSE` を使う

**理由**：大きさが、どのコンパイラーでも1バイトに決まる。構造体の並びと、ほかの言語（Rust）との受け渡しが、見たとおりになる。

**弱い所**：`TRUE` でも `FALSE` でもない値を持てる。外から来た値を、そのまま入れない。

**NG の例**

```c
bool ready;

ready = true;
```

**OK の例**

```c
uint8_t ready;

ready = TRUE;
```

### C03-03（旧36）

**決まり**：構造体の大きさを4の倍数バイトにする。足りない分は、パディングを入れる

**理由**：コンパイラーが足す、見えないすき間が終わりに残らない。どの構造体も、大きさがそろう。

**弱い所**：小さい値でも `uint32_t` を使うことがあり、少しメモリーが増える。

**NG の例**

```c
typedef struct
{
    uint16_t id;
    uint8_t value;
    uint8_t valid;
    uint8_t used; /* 中身は5バイト。コンパイラーが足して6バイトになる */
} Item;
```

**OK の例**

```c
typedef struct
{
    uint16_t id;
    uint8_t value;
    uint8_t valid;
    uint8_t used;
    uint8_t padding[3]; /* 4の倍数（8バイト）にそろえる */
} Item;
```

### C03-04（旧45）

**決まり**：ローカル変数は、関数の先頭でまとめて宣言する

**理由**：その関数が使う変数が、先頭を見れば全部分かる。

**弱い所**：使う範囲が広がる。関数を40行までに抑えて補う。

**近い CERT C**：DCL19-C とは逆

**NG の例**

```c
static void Step(void)
{
    ReadInput();
    uint8_t i;
}
```

**OK の例**

```c
static void Step(void)
{
    uint8_t i;

    ReadInput();
}
```

### C03-05（旧1）

**決まり**：宣言に `= 値` を付けず、あとの行で代入する。例外は、値を `{ }` で並べる `const` の表と構造体

**理由**：宣言には型と名前だけが並び、値を入れる所が1行になる。差分とデバッガーで追いやすい。ローカル変数の入れ忘れは、コンパイラーの警告で見つける。

**弱い所**：行が増える。入れ忘れる機会も増えるので、警告を誤りとして扱うこととセットで使う。

**近い CERT C**：EXP33-C（入れ忘れ）

**NG の例**

```c
uint8_t count = 0U;
```

**OK の例**

```c
uint8_t count;

count = 0U;
```

### C03-06（旧6）

**決まり**：書き換えない表に `const` を付ける

**理由**：誤って書き換えるコードが、コンパイルで止まる。マイコンでは、書き換えられないメモリー（ROM）に置ける。

**近い CERT C**：DCL00-C

**NG の例**

```c
static uint8_t Periods[] = {FAST_TICKS, SLOW_TICKS};
```

**OK の例**

```c
static const uint8_t Periods[] = {FAST_TICKS, SLOW_TICKS};
```

### C03-07（旧14）

**決まり**：1つのファイルでしか使わない変数に `static` を付ける

**理由**：ほかのファイルから、知らないうちに書き換えられない。名前もぶつからない。

**近い CERT C**：DCL15-C

**NG の例**

```c
uint32_t Tick;
```

**OK の例**

```c
static uint32_t Tick;
```

### C03-08（旧47）

**決まり**：`static` のローカル変数は、最後の `return` の前で 0 に戻す。ポインターは NULL、配列は `for` で全部の要素、構造体は全部 0 の `const` の値を代入する。次の呼び出しまで覚える値は、ファイルの変数にする

**理由**：前の呼び出しの鍵や値が残らない。0 が意味を持つ値のこともあるので、次に使う前に、必ず値を入れ直す。

**弱い所**：戻す手間と行が増える。鍵は、コンパイラーが省かない関数（`Crypto_Wipe`・`explicit_bzero`）で消す。

**NG の例**

```c
static void Step(void)
{
    static uint8_t speed;

    ReadSpeed(&speed);
    SendSpeed(speed);
}
```

**OK の例**

```c
static void Step(void)
{
    static uint8_t speed;

    ReadSpeed(&speed);
    SendSpeed(speed);
    speed = 0U;
}
```

### C03-09（旧なし）

**決まり**：浮動小数点数の型（`float`・`double`）と、小数の値（`0.5` など）を使わない。例外はない。小さい単位の整数で持つ（秒ではなく ms、km/h ではなく 0.01 km/h）

**理由**：`0.1` のような値は、ちょうどの値で持てない。丸めた分だけずれるので、しきい値との大小や、等しいかの結果が変わりうる。整数なら、どの環境でも同じ結果になる。

**弱い所**：単位を、名前かコメントに書かないと読み違える。掛ける前に、あふれないかを確かめる。`_Float16` などの別の名前の型も、検査が断る。検査で見つけられないのは、配列の大きさに書いた小数と、使っていないマクロや `#if` で外れた所の小数の値。

**近い CERT C**：FLP02-C

**NG の例**

```c
most = (uint32_t)((double)count * 0.99);
```

**OK の例**

```c
/* 99% の位置。2^37 / 100 を切り上げた数を掛けて、37 桁ずらす */
most = (uint32_t)(((uint64_t)count * PERCENT_99 * HUNDREDTH_MULTIPLIER) >> HUNDREDTH_SHIFT);
```

## C04 関数

### C04-01（旧9）

**決まり**：`main` のほかの、全部の関数にプロトタイプ宣言を書く

**理由**：引数の数と型の誤りを、コンパイラーが見つける。`.c` の先頭とヘッダーを見れば、関数の一覧が分かる。

**弱い所**：宣言と本体の2か所を直す。

**近い CERT C**：DCL31-C・DCL40-C

**NG の例**

```c
static void Close(void)
{
    Reset();
}
```

**OK の例**

```c
static void Close(void);

static void Close(void)
{
    Reset();
}
```

### C04-02（旧2）

**決まり**：1つのファイルでしか使わない関数に `static` を付ける

**理由**：ほかのファイルから、確かめを飛ばして呼ばれない。使っていない関数を、コンパイラーが知らせる。

**近い CERT C**：DCL15-C

**NG の例**

```c
void Close(void);
```

**OK の例**

```c
static void Close(void);
```

### C04-03（旧21）

**決まり**：引数は3つまで。多いときは構造体にまとめる

**理由**：同じ型の引数の順番を取り違えない。欄の名前で、何の値かが分かる。

**NG の例**

```c
uint8_t Encrypt(const uint8_t *key, const uint8_t *nonce, const uint8_t *data, uint32_t length);
```

**OK の例**

```c
uint8_t Encrypt(const uint8_t *key, Csm_AeadInput in, Csm_AeadOutput out);
```

### C04-04（旧39）

**決まり**：引数には、変数か名前を付けた定数だけを書く（アドレス・型の変換は付けてよい）

**理由**：渡した値に名前が付き、デバッガーで止めて見られる。引数の中の計算の誤りに気づきやすい。

**弱い所**：行と変数が増える。

**近い CERT C**：EXP10-C

**NG の例**

```c
Send(id, count + 1U);
Use(&data[1]);
```

**OK の例**

```c
next = count + 1U;
Send(id, next);
Use(&data[VALUE_AT]);
```

### C04-05（旧20）

**決まり**：`return` は最後に1つだけ

**理由**：途中で抜けて、後始末（鍵を消す・ファイルを閉じる）や記録を飛ばさない。

**弱い所**：条件の中が深くなりやすい。3段までの決まりで抑える。

**NG の例**

```c
if (error != POSIX_OK)
{
    return E_NOT_OK; /* 下の後始末を飛ばす */
}
Wipe(key);
return E_OK;
```

**OK の例**

```c
result = E_NOT_OK;
if (error == POSIX_OK)
{
    result = E_OK;
}
else
{
    /* 失敗のまま返す */
}
Wipe(key);
return result;
```

### C04-06（旧41）

**決まり**：`return` には、変数だけを書く（`E_OK` のような名前付きの定数も、変数に入れてから返す）

**理由**：返す値を、返す直前に見られる。計算の誤りと、返す所の誤りを分けられる。

**弱い所**：行と変数が増える。

**NG の例**

```c
return E_OK;
return GetSpeed();
return count + 1U;
```

**OK の例**

```c
result = E_OK;
return result;
```

### C04-07（旧11）

**決まり**：自分を呼ばない（ほかの関数を通して、自分に戻る形も同じ）

**理由**：使うスタック（関数の作業用のメモリー）の量と、かかる時間を、前もって言える。

**近い CERT C**：MEM05-C

**NG の例**

```c
static void Clear(uint8_t index)
{
    next = index + 1U;
    Clear(next);
}
```

**OK の例**

```c
static void ClearAll(void)
{
    for (i = 0U; i < ITEM_COUNT; i++)
    {
        Clear(i);
    }
}
```

## C05 条件とくり返し

### C05-01（旧38）

**決まり**：`if` の条件には、変数どうしか、変数と名前を付けた定数の比較だけを書く。つなぐときは、1つずつ `( )` で囲む

**理由**：`if` の行で、何を見て分かれるかが決まる。`=` と `==` の書き間違いや、`!` の見落としも見つけやすい。

**弱い所**：計算や関数の結果を変数に受けるので、行が増える。

**近い CERT C**：EXP45-C・EXP00-C

**NG の例**

```c
if (ready)
if (count == 0U)
if (GetSpeed() > LIMIT)
```

**OK の例**

```c
speed = GetSpeed();
if ((ready == TRUE) && (speed > LIMIT))
```

### C05-02（旧19）

**決まり**：`if` に `else` を書く。することがなければ、理由をコメントに書く

**理由**：書き忘れと、わざと何もしないことを見分ける。

**弱い所**：行が増える。

**近い CERT C**：MSC01-C

**NG の例**

```c
if (door == DOOR_CLOSED)
{
    Lock();
}
```

**OK の例**

```c
if (door == DOOR_CLOSED)
{
    Lock();
}
else
{
    /* 開いているか、分からない。施錠しない */
}
```

### C05-03（旧22）

**決まり**：`if` を重ねるのは、いちばん外の `if` も数えて3段まで（`else if` は、深くなったと数えない）

**理由**：読む人とテストが、全部の道を追える。

**NG の例**

```c
if (a == ON)
{
    if (b == ON)
    {
        if (c == ON)
        {
            if (d == ON) /* 4段目 */
```

**OK の例**

```c
if ((a == ON) && (b == ON))
{
    if ((c == ON) && (d == ON)) /* 2段目 */
```

### C05-04（旧12）

**決まり**：`switch` に `default` と、全部の `break` を書く

**理由**：`break` を忘れると、次の `case` まで動く。知らない値が来たときの動きも決まる。

**近い CERT C**：MSC17-C・MSC01-C

**NG の例**

```c
switch (state)
{
case STATE_LOCKED:
    Open();
case STATE_OPEN:
    Lock();
    break;
}
```

**OK の例**

```c
switch (state)
{
case STATE_LOCKED:
    Open();
    break;
case STATE_OPEN:
    Lock();
    break;
default:
    /* 知らない状態。何もしない */
    break;
}
```

### C05-05（旧16）

**決まり**：`goto`・`while`・`do` を使わず、`for` にそろえる

**理由**：回数の上限を1行で見られる。終わらないくり返しを作りにくい。

**弱い所**：途中でやめるときも、残りの回を何もせずに回る。

**近い CERT C**：MSC21-C

**NG の例**

```c
while (more == TRUE)
{
    more = ReadFrame();
}
```

**OK の例**

```c
for (i = 0U; i < MAX_FRAMES; i++)
{
    if (more == TRUE)
    {
        more = ReadFrame();
    }
    else
    {
        /* 読み終えた */
    }
}
```

### C05-06（旧42）

**決まり**：`for` の条件は `変数 < 上限` の1つだけにする（上限は、変数か名前を付けた定数）。`for (;;)` はよい

**理由**：回る数が、1行で分かる。`!=` のように、行き過ぎると止まらない書き方がなくなる。

**弱い所**：途中でやめるときも、残りの回を何もせずに回る。

**近い CERT C**：MSC21-C

**NG の例**

```c
for (i = 0U; i != ITEM_COUNT; i++)
for (i = 0U; (i < ITEM_COUNT) && (found == FALSE); i++)
```

**OK の例**

```c
for (i = 0U; i < ITEM_COUNT; i++)
```

### C05-07（旧8）

**決まり**：数えた値の上限は `==` でなく `>=` で見る

**理由**：数を飛び越えたとき（刻みの変更、メモリーの誤り）も、必ず止まる。

**近い CERT C**：MSC21-C

**NG の例**

```c
if (elapsed == RELOCK_TICKS)
```

**OK の例**

```c
if (elapsed >= RELOCK_TICKS)
```

### C05-08（旧15）

**決まり**：`{ }` を省かない

**理由**：あとで1行足したときに、条件の外に出ない。

**近い CERT C**：EXP19-C

**NG の例**

```c
if (door == DOOR_CLOSED)
    Lock();
    Record(); /* いつも動く */
```

**OK の例**

```c
if (door == DOOR_CLOSED)
{
    Lock();
    Record();
}
```

## C06 式と計算

### C06-01（旧43）

**決まり**：比較と論理（`==`・`<`・`&&`・`!` など）の式は、`if` と `for` の条件にだけ書く

**理由**：分かれ道が全部 `if` の行に出るので、どちらを通ったかをテストの記録で見られる。

**弱い所**：`if` に分けるので、行が増える。

**NG の例**

```c
isFast = (speed > LIMIT);
```

**OK の例**

```c
if (speed > LIMIT)
{
    isFast = TRUE;
}
else
{
    isFast = FALSE;
}
```

### C06-02（旧40）

**決まり**：関数は、1行に1つだけ呼ぶ。書いてよい形は `変数 = 関数(…);`・`(void)関数(…);`・`関数(…);` の3つだけ

**理由**：1つの計算で2つの関数を呼ぶと、どちらが先に動くかは決まっていない。1行に1つなら、順番が見たとおりになり、失敗の確かめも抜けない。

**弱い所**：行と変数が増える。

**近い CERT C**：EXP10-C・EXP30-C

**NG の例**

```c
total = GetA() + GetB();
Send(GetA());
```

**OK の例**

```c
a = GetA();
b = GetB();
total = a + b;
Send(a);
```

### C06-03（旧26）

**決まり**：戻り値を捨てるときは `(void)` を付け、理由を書く

**理由**：確かめ忘れと、わざと捨てたことを見分ける。

**近い CERT C**：ERR33-C

**NG の例**

```c
close(file);
```

**OK の例**

```c
(void)close(file); /* 読むために開いただけ。失敗しても、読めた値は正しい */
```

### C06-04（旧35）

**決まり**：三項演算子（`a ? b : c`）を使わない

**理由**：分かれ道が式の中に隠れない。片方だけ止めて見られる。

**弱い所**：行が増える。

**NG の例**

```c
larger = (a > b) ? a : b;
```

**OK の例**

```c
if (a > b)
{
    larger = a;
}
else
{
    larger = b;
}
```

### C06-05（旧31）

**決まり**：足す前に、上限を確かめる

**理由**：いちばん大きい値に1を足すと、0 に戻る。0 に戻ると、カウンターなら再送が通り、時刻なら待ちが終わらない。

**近い CERT C**：INT30-C

**NG の例**

```c
counter++;
```

**OK の例**

```c
if (counter < COUNTER_LIMIT)
{
    counter++;
}
else
{
    /* 使い切った。送らない */
}
```

### C06-06（旧30）

**決まり**：変数を減らさない（`--`・`-=`・`x = x - 1U` を使わない）。数は、0 から増やして数える。引いた結果を、別の変数に入れるのはよい（数や長さは、先に大小を確かめる。時刻は確かめない）

**理由**：符号なしの 0 から1を引くと、いちばん大きい値に変わる（`uint8_t` なら 255）。増やして数えれば、起きない。

**弱い所**：時刻の引き算は、経過が時計の一周より短い間だけ正しい。それより長く待たせない。

**近い CERT C**：INT30-C

**NG の例**

```c
left--;
left -= 1U;
```

**OK の例**

```c
if (used < ITEM_COUNT)
{
    used++;
}
else
{
    /* 全部使った */
}

/* 数や長さ：引いた結果は、別の変数に入れる。先に大小を確かめる */
if (used <= capacity)
{
    rest = capacity - used;
}
else
{
    /* 使いすぎ。断る */
}

/* 時刻：時計が一周して now が start より小さくなっても、経過は正しい。大小を確かめると、一周したときに誤る */
elapsed = now - start;
```

### C06-07（旧28）

**決まり**：割り算と余り（`/`・`%`）を使わない

**理由**：0 で割る誤りが起きない。割り算の命令が遅い・ないマイコンでも、時間が読める。

**弱い所**：割る計算は、生成器が前もって行い、結果だけを C に書く。

**近い CERT C**：INT33-C

**NG の例**

```c
ticks = timeoutMs / tickMs;
```

**OK の例**

```c
#define TIMEOUT_TICKS (20U) /* 200 ms を 10 ms で割った値。生成器が計算する */

ticks = TIMEOUT_TICKS;
```

## C07 ポインターとメモリー

### C07-01（旧18）

**決まり**：ポインターの引数は、使う前に NULL を確かめる（`static` の関数も）

**理由**：NULL の先を読んだときの動きは決まっていない。止まることも、誤った値で動き続けることもある。止まると、自動の再施錠もできない。

**弱い所**：いつも値を渡す所では、通らない道が残る（[coverage-gaps.md](../coverage-gaps.md) に理由を書く）。

**近い CERT C**：EXP34-C・API00-C

**NG の例**

```c
static void Copy(uint8_t *output)
{
    output[0] = Value;
}
```

**OK の例**

```c
static void Copy(uint8_t *output)
{
    if (output != NULL)
    {
        output[0] = Value;
    }
    else
    {
        /* 書く所がない */
    }
}
```

### C07-02（旧33）

**決まり**：`static` でないローカル変数のアドレスを、引数に渡さない（配列は、名前だけでもアドレスになる）

**理由**：関数が終わると、その場所は別の用途に使われる。渡した先が覚えていると、あとで壊れた値を読む。

**弱い所**：作業用の値を `static` にするので、同時に動く処理では分けて持つ。

**近い CERT C**：DCL30-C

**NG の例**

```c
uint8_t speed;

ReadSpeed(&speed);
```

**OK の例**

```c
static uint8_t speed;

ReadSpeed(&speed);
```

### C07-03（旧17）

**決まり**：読むだけの引数は、ポインターにせず値で渡す（配列は除く）

**理由**：NULL の確かめが要らない。呼ばれた側が、元の値を書き換えられない。

**弱い所**：大きい構造体は、写す手間が増える。

**NG の例**

```c
static uint8_t IsFast(const uint8_t *speed);
```

**OK の例**

```c
static uint8_t IsFast(uint8_t speed);
```

### C07-04（旧10）

**決まり**：ポインターや配列に数を足さず、`&a[INDEX]` と書く

**理由**：何番目を指すかが、見て分かる。型の大きさを二重に掛ける誤りが起きにくい。

**近い CERT C**：EXP08-C

**NG の例**

```c
Use(frame + DATA_AT);
```

**OK の例**

```c
Use(&frame[DATA_AT]);
```

### C07-05（旧37）

**決まり**：`void *` を使わない（FreeRTOS・pthread など、外の部品が決めた形は除く）

**理由**：型の違うポインターを渡しても、コンパイラーが見つけられない。

**近い CERT C**：API07-C

**NG の例**

```c
static void Save(const void *data);
```

**OK の例**

```c
static void Save(const uint8_t *data);
```

### C07-06（旧29）

**決まり**：配列の範囲の外を読み書きしない

**理由**：長さの違うフレームを送るだけで、となりの値（鍵・カウンター）を読む・壊すことを防ぐ。

**近い CERT C**：ARR30-C

**NG の例**

```c
(void)memcpy(buffer, data, length); /* length は、届いたフレームの値 */
```

**OK の例**

```c
if (length <= BUFFER_LENGTH)
{
    (void)memcpy(buffer, data, length);
}
else
{
    /* 長すぎる。断る */
}
```

### C07-07（旧13）

**決まり**：動的なメモリー確保（`malloc` など）を使わない

**理由**：動いている途中でメモリーが足りなくなることがない。返し忘れ・2回返す誤りも起きない。

**弱い所**：使う量の上限を、先に決める。

**NG の例**

```c
buffer = malloc(length);
```

**OK の例**

```c
static uint8_t Buffer[BUFFER_LENGTH];
```

### C07-08（旧50）

**決まり**：関数の番地を、変数・配列・構造体・引数に入れない（FreeRTOS に渡すタスクの本体など、外の部品が決めた形は除く）

**理由**：どの関数が動くかが、コードを読んだだけで分かる。番地が書き換わって、意図しない所へ飛ぶこともない。

**弱い所**：呼ぶ相手を、あとから入れ替えられない。相手が増えたら、`switch` に1つ足す。

**NG の例**

```c
const Os_TaskConfig Os_Tasks[] = {{.entry = &SmartUnlock_Step, .periodTicks = 1U}};

Os_Tasks[index].entry();
```

**OK の例**

```c
void Os_CallTask(uint8_t index)
{
    switch (index)
    {
        case 0U:
            SmartUnlock_Step();
            break;
        default:
            /* 表にない番号。何も動かさない */
            break;
    }
}
```

## C08 ビルド

### C08-01（旧32）

**決まり**：コンパイラーの警告を0にする

**理由**：警告が残っていると、新しい警告が埋もれる。

**弱い所**：コンパイラーの版を上げたときに、直すことがある。

**近い CERT C**：MSC00-C

**NG の例**

```c
uint8_t unused; /* 使っていない変数の警告が出る */
```

**OK の例**

```c
/* 使わない変数を消す。ビルドは、警告を誤りとして止まる（-Werror） */
```

### C08-02（旧なし）

**決まり**：`_Static_assert`（`assert.h` の `static_assert` も）を使わない。定数どうしの関係は、単体テストの関数の中で確かめる

**理由**：確かめる文を、製品のコードから分けて、テストにまとめる。

**弱い所**：関係が破れても、ビルドは通る。単体テストを流すまで気づけない。

**NG の例**

```c
_Static_assert(KEY_OFFSET == (UPDATE_LENGTH - KEY_LENGTH), "the key is at the end");
```

**OK の例**

```c
static void key_is_at_the_end_of_update(void)
{
    TEST_ASSERT_EQUAL_UINT32(UPDATE_LENGTH - KEY_LENGTH, KEY_OFFSET);
}
```

### C08-03（旧なし）

**決まり**：使えるかが環境で変わる、並行処理の機能（`<threads.h>`・`<stdatomic.h>`・`_Atomic`・`_Thread_local`・pthread・`semaphore.h`）を使わない。FreeRTOS の中は除く

**理由**：コンパイラーや OS を替えたときに、動かなくなることがない。同じ変数を同時に触る誤りも起きない。

**弱い所**：時間のかかる処理は、別のプロセスに分けて、返事を周期ごとに見る（`NvM.c`）。頼みごとと返事の形を、自分で決めて確かめる必要がある。

**近い CERT C**：CON43-C

**NG の例**

```c
static _Atomic uint8_t Done; /* 保存のスレッドと、周期の処理の両方が触る */
```

**OK の例**

```c
count = read(port, reply, REPLY_LENGTH); /* 待たない設定。来ていなければ、次の周期でまた見る */
```

## C09 インクルード

### C09-01（旧A）

**決まり**：C の最初の `#include` は、自分のヘッダーにする（`Csm.c` なら `Csm.h`）

**理由**：そのヘッダーに足りないものがあると、すぐコンパイルが止まる。2番目以降だと、前のヘッダーが補ってしまい気づけない。

**NG の例**

```c
/* Csm.c */
#include <string.h>

#include "Csm.h"
```

**OK の例**

```c
/* Csm.c */
#include "Csm.h"

#include <string.h>
```

### C09-02（旧B）

**決まり**：並びは「自分 → C の標準 → OS・外の部品 → プロジェクト」

**理由**：何に頼っている部品かが、上から順に分かる。

**NG の例**

```c
#include "CanIf.h"

#include "Dem.h"
#include <unistd.h>
#include <string.h>
```

**OK の例**

```c
#include "CanIf.h"

#include <string.h>

#include <unistd.h>

#include "Dem.h"
```

### C09-03（旧C）

**決まり**：使うものは自分で取り込み、使わないものは取り込まない。例外は、[config/c_includes.yaml](../../config/c_includes.yaml) に「渡す」と書いたヘッダー（`Rte.h` が `Std_Types.h` を渡すなど）と、自分のヘッダーが取り込んだものだけ

**理由**：たまたま別のヘッダーから見えているものに頼ると、そのヘッダーを直したときに、関係のない C が壊れる。

**NG の例**

```c
/* memcpy を使うのに、<string.h> がない。Csm.h の中の取り込みに頼っている */
#include "Csm.h"
```

**OK の例**

```c
#include "Csm.h"

#include <string.h> /* memcpy */
```

### C09-04（旧D）

**決まり**：BSW の部品ごとに、ほかの部品へ見せるヘッダーを1つ持つ（部品の中だけで使うヘッダーは、別に作ってよい）

**理由**：全部の部品の関数が1つのヘッダーにあると、どの部品がどれを使うかを決められない。

**NG の例**

```c
#include "Bsw.h" /* 全部の部品の関数が入っている */
```

**OK の例**

```c
#include "Csm.h"
#include "NvM.h"
```

### C09-05（旧E）

**決まり**：部品ごとに、使ってよいヘッダーを [config/c_includes.yaml](../../config/c_includes.yaml) に書く

**理由**：層の境界を、人の注意ではなく検査で守る。

**NG の例**

```c
/* bsw/csm/Csm.c：暗号の窓口が、CAN を直接使っている */
#include "CanIf.h"
```

**OK の例**

```c
/* bsw/csm/Csm.c：表に書いたものだけ */
#include "Csm.h"

#include "Crypto.h"
```

## C10 層と守り

### C10-01（旧なし）

**決まり**：SWC は `Rte.h` だけを取り込む

**理由**：層の境界を守る。マイコンや通信を替えても、SWC が変わらない。

**NG の例**

```c
/* ecu_b/swc/SmartUnlock.c：SWC が、暗号を直接使っている */
#include "Csm.h"
```

**OK の例**

```c
/* ecu_b/swc/SmartUnlock.c：SWC が知ってよいのは、これだけ */
#include "Rte.h"
```

### C10-02（旧なし）

**決まり**：状態を変える前に、入力を全部確かめる

**理由**：途中で失敗したとき、半端な状態を残さない。

**NG の例**

```c
State = STATE_UNLOCKED; /* 確かめる前に、変えている */
allowed = IsUnlockAllowed(motion);
```

**OK の例**

```c
allowed = IsUnlockAllowed(motion);
if (allowed == TRUE)
{
    State = STATE_UNLOCKED;
}
else
{
    /* 断る。状態は変えない */
}
```

### C10-03（旧なし）

**決まり**：外から来た長さは、使う前に範囲を確かめる

**理由**：長さを偽ったフレームで、配列の外を読む・書くことを防ぐ。

**近い CERT C**：ARR30-C

**NG の例**

```c
(void)memcpy(payload, data, length); /* length は、CAN で届いた値 */
```

**OK の例**

```c
if (length == EXPECTED_LENGTH)
{
    (void)memcpy(payload, data, EXPECTED_LENGTH);
}
else
{
    Dem_Report(DEM_LENGTH_INVALID, name); /* 断って、理由を記録する */
}
```

### C10-04（旧なし）

**決まり**：認証に失敗したデータは、上の層へ渡さず、理由だけを記録する

**理由**：攻撃者が作った中身で、錠やタイマーが動くことを防ぐ。

**NG の例**

```c
(void)Csm_AeadDecrypt(keyId, in, payload); /* 結果を見ていない */
Deliver(payload);
```

**OK の例**

```c
result = Csm_AeadDecrypt(keyId, in, payload);
if (result == E_OK)
{
    Deliver(payload);
}
else
{
    Dem_Report(DEM_AUTH_FAILED, name);
}
```

### C10-05（旧なし）

**決まり**：秘密の値（鍵・平文）をログに出さない

**理由**：ログを読める人に、鍵や中身が漏れる。

**近い CERT C**：MSC41-C

**NG の例**

```c
(void)printf("key %02x\n", key[0]);
```

**OK の例**

```c
(void)printf("key id %u\n", (unsigned int)keyId); /* 番号だけを出す */
```
