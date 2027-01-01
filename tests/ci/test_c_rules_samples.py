"""C の書き方の決まりごとに、破った見本を見つけ、守った見本を通すことを確かめる。

見本は、そのままコンパイルできる形で書く。検査は clang の構文の木を読むので、宣言のない名前があると読めない。
clang が要るので、開発用のイメージの中で流す。
"""

from pathlib import Path

import c_rules
import pytest
from c_rules_syntax import (
    ADDRESS,
    BRACES,
    DECREMENT,
    DIVIDE,
    HEAP,
    INIT,
    LOOP,
    POINTER,
    PROTOTYPE,
    SWITCH,
    TABLE,
)

# 見本が使う名前。独自の型を返す関数・独自の型の変数を見逃さないことも確かめる
HEADER = """#ifndef PART_H
#define PART_H
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#define OK ((Status)0U)
#define LIMIT (4U)
typedef uint8_t Status;
typedef struct
{
    uint8_t x;
} Item;
void Use(const uint8_t *p);
void UseItem(const Item *p);
Status Get(void);
void F(uint8_t a, uint8_t b);
Status K(uint8_t a);
#endif
"""


def body(text: str) -> str:
    return f"void F(uint8_t a, uint8_t b)\n{{\n{text}\n}}\n"


def typed(text: str) -> str:
    """独自の型を返す関数。"""
    return f"Status K(uint8_t a)\n{{\n{text}\nreturn OK;\n}}\n"


BROKEN = {
    "基本の型の初期化": (INIT, body("uint8_t x = 1U;\n(void)x;")),
    "独自の型の初期化": (INIT, body("Status r = OK;\n(void)r;")),
    "for の中の宣言": (INIT, body("for (uint8_t i = 0U; i < LIMIT; i++)\n{\n(void)Get();\n}")),
    "ポインターの初期化": (INIT, body('const char *p = "x";\n(void)p;')),
    "関数の中の static の初期化": (INIT, body("static uint8_t x = 1U;\nx = a;")),
    "ファイルの変数の初期化": (INIT, "static uint8_t X = 1U;\n" + body("X = a;")),
    "関数の中の const の1つの値": (INIT, body("const uint8_t x = a;\n(void)x;")),
    "static の関数の宣言なし": (PROTOTYPE, "static void P(void)\n{\n(void)Get();\n}\n" + body("P();")),
    "外に見せる関数の宣言なし": (PROTOTYPE, "void P(void)\n{\n(void)Get();\n}\n"),
    "配列と数の足し算": (POINTER, body("static uint8_t t[4];\nUse(t + 1);")),
    "数と配列の足し算": (POINTER, body("static uint8_t t[4];\nUse(1 + t);")),
    "配列と変数の足し算": (POINTER, body("static uint8_t t[4];\nUse(t + a);")),
    "ポインターの引き算": (POINTER, body("static uint8_t t[4];\nUse(&t[3] - 1);")),
    "ポインターを進める": (POINTER, body("static const uint8_t *p;\np += a;\nUse(p);")),
    "if の波括弧なし": (BRACES, body("if (a > b) (void)Get();\nelse\n{\n/* なし */\n}")),
    "else の波括弧なし": (BRACES, body("if (a > b)\n{\n(void)Get();\n}\nelse (void)Get();")),
    "for の波括弧なし": (BRACES, body("uint8_t i;\nfor (i = 0U; i < LIMIT; i++) (void)Get();")),
    "switch の波括弧なし": (BRACES, body("switch (a) default: (void)Get();")),
    "while": (LOOP, body("while (Get() != OK)\n{\n(void)Get();\n}")),
    "for で書いた while": (LOOP, body("for (; Get() != OK;)\n{\n(void)Get();\n}")),
    "do while": (LOOP, body("do\n{\n(void)Get();\n} while (a > b);")),
    "goto": (LOOP, body("goto end;\nend:\n(void)Get();")),
    "割り算": (DIVIDE, body("static uint8_t x;\nx = (uint8_t)(a / b);")),
    "余り": (DIVIDE, body("static uint8_t x;\nx = (uint8_t)(a % b);")),
    "割って代入": (DIVIDE, body("static uint8_t x;\nx /= b;")),
    "余りを代入": (DIVIDE, body("static uint8_t x;\nx %= b;")),
    "独自の型を返す関数の割り算": (DIVIDE, typed("static uint8_t x;\nx = (uint8_t)(a / LIMIT);")),
    "後ろのデクリメント": (DECREMENT, body("a--;\n(void)b;")),
    "前のデクリメント": (DECREMENT, body("--a;\n(void)b;")),
    "引いて入れる": (DECREMENT, body("a -= b;")),
    "自分から引いて自分に入れる": (DECREMENT, body("a = (uint8_t)(a - b);")),
    "欄を減らす": (DECREMENT, body("static Item t[4];\nt[a].x = (uint8_t)(t[a].x - b);")),
    "変数のアドレス": (ADDRESS, body("uint8_t x;\nx = a;\nUse(&x);")),
    "独自の型の変数のアドレス": (ADDRESS, body("Item f;\nf.x = a;\nUseItem(&f);")),
    "構造体の中の値のアドレス": (ADDRESS, body("Item f;\nf.x = a;\nUse(&f.x);")),
    "ローカルの配列": (ADDRESS, body("uint8_t t[4];\nt[0] = a;\nUse(t);")),
    "ローカルの配列の途中": (ADDRESS, body("uint8_t t[4];\nt[1] = a;\nUse(&t[1]);")),
    "値で受けた引数のアドレス": (ADDRESS, body("Use(&a);\n(void)b;")),
    "独自の型を返す関数の中のアドレス": (ADDRESS, typed("uint8_t x;\nx = a;\nUse(&x);")),
    "その場で作った値のアドレス": (ADDRESS, body("UseItem(&(Item){a});\n(void)b;")),
    "条件で選んだアドレス": (ADDRESS, body("uint8_t x;\nx = a;\nUse((a > b) ? &x : NULL);")),
    "基本の型の表": (TABLE, "static uint8_t T[2] = {5U, 7U};\n" + body("Use(T);")),
    "構造体の表": (TABLE, "static Item T[2] = {{5U}, {7U}};\n" + body("UseItem(T);")),
    "関数の中の static の表": (TABLE, body("static uint8_t t[2] = {5U, 7U};\nUse(t);")),
    "指す先だけが const の表": (TABLE, 'static const char *T[1] = {"x"};\n' + body("(void)T[0];")),
    "default なし": (SWITCH, body("switch (a)\n{\ncase 1U:\n(void)Get();\nbreak;\n}")),
    "途中の break なし": (
        SWITCH,
        body("switch (a)\n{\ncase 1U:\n(void)Get();\ndefault:\n(void)Get();\nbreak;\n}"),
    ),
    "最後の break なし": (SWITCH, body("switch (a)\n{\ncase 1U:\nbreak;\ndefault:\n(void)Get();\n}")),
    "内側の switch の default なし": (
        SWITCH,
        body("switch (a)\n{\ndefault:\nswitch (b)\n{\ncase 1U:\nbreak;\n}\nbreak;\n}"),
    ),
    "malloc": (HEAP, body("static uint8_t *p;\np = malloc(4U);\nUse(p);")),
    "free": (HEAP, body("static uint8_t *p;\nfree(p);")),
}
GOOD = {
    "宣言と代入を分ける": (INIT, body("uint8_t x;\nx = 1U;\n(void)x;")),
    "const の表": (INIT, "static const uint8_t T[2] = {1U, 2U};\n" + body("Use(T);")),
    "const の構造体の表": (INIT, "static const Item T[2] = {{1U}, {2U}};\n" + body("UseItem(T);")),
    "宣言がある static の関数": (
        PROTOTYPE,
        "static void P(void);\nstatic void P(void)\n{\n(void)Get();\n}\n" + body("P();"),
    ),
    "宣言がヘッダーにある": (PROTOTYPE, body("(void)Get();")),
    "main": (PROTOTYPE, "int main(void)\n{\nreturn 0;\n}\n"),
    "数の足し算": (POINTER, body("static uint8_t x;\nx = (uint8_t)(a + 1U);")),
    "番号で指す": (POINTER, body("static uint8_t t[4];\nUse(&t[1]);")),
    "波括弧がある": (BRACES, body("if (a > b)\n{\n(void)Get();\n}\nelse\n{\n/* なし */\n}")),
    "else if": (
        BRACES,
        body("if (a > b)\n{\n(void)Get();\n}\nelse if (a < b)\n{\n(void)Get();\n}\nelse\n{\n/* なし */\n}"),
    ),
    "for": (LOOP, body("uint8_t i;\nfor (i = 0U; i < LIMIT; i++)\n{\n(void)Get();\n}")),
    "掛け算": (DIVIDE, body("static uint8_t x;\nx = (uint8_t)(a * b);")),
    "文字とコメントの中の割り算": (DIVIDE, body('static const char *p;\np = "a / b"; /* a / b */\n(void)p;')),
    "引き算": (DECREMENT, body("static uint8_t x;\nx = (uint8_t)(a - b);")),
    "別の要素から引く": (DECREMENT, body("static Item t[4];\nt[a].x = (uint8_t)(t[b].x - a);")),
    "インクリメント": (DECREMENT, body("a++;\n(void)b;")),
    "static の変数のアドレス": (ADDRESS, body("static uint8_t x;\nx = a;\nUse(&x);")),
    "ファイルの変数のアドレス": (ADDRESS, "static uint8_t X;\n" + body("X = a;\nUse(&X);")),
    "受け取ったポインターを渡す": (
        ADDRESS,
        "void P(const uint8_t *p);\nvoid P(const uint8_t *p)\n{\nUse(p);\n}\n",
    ),
    "const の表に const がある": (TABLE, "static const uint8_t T[2] = {5U, 7U};\n" + body("Use(T);")),
    "関数の中の作業用の値": (TABLE, body("Item f = {5U};\nUseItem(&f);")),
    "作業用の配列": (TABLE, "static uint8_t T[2];\n" + body("T[0] = a;\nUse(T);")),
    "switch がそろっている": (
        SWITCH,
        body("switch (a)\n{\ncase 1U:\n(void)Get();\nbreak;\ndefault:\n(void)Get();\nbreak;\n}"),
    ),
    "case を並べる": (
        SWITCH,
        body("switch (a)\n{\ncase 1U:\ncase 2U:\n(void)Get();\nbreak;\ndefault:\nbreak;\n}"),
    ),
    "波括弧の中の break": (
        SWITCH,
        body("switch (a)\n{\ncase 1U:\n{\n(void)Get();\nbreak;\n}\ndefault:\nbreak;\n}"),
    ),
    "名前の一部が free": (HEAP, "void My_free(void);\n" + body("My_free();")),
    "ローカルの値を渡す": (ADDRESS, body("uint8_t x;\nx = a;\n(void)K(x);")),
}


def check(
    folder: Path, capsys: pytest.CaptureFixture[str], source: str, header: str = HEADER, other: str = ""
) -> tuple[int, str]:
    (folder / "part.h").write_text(header, encoding="utf-8")
    (folder / "part.c").write_text('#include "part.h"\n' + source, encoding="utf-8")
    (folder / "rules.yaml").write_text("{}", encoding="utf-8")
    (folder / "other.c").write_text('#include "part.h"\n' + other, encoding="utf-8")
    files = [str(folder / "part.c"), str(folder / "other.c")][: 2 if other else 1]
    code = c_rules.main([f"--config={folder / 'rules.yaml'}", f"-I{folder}", *files])
    return code, capsys.readouterr().out


def assert_found(folder: Path, capsys: pytest.CaptureFixture[str], rule: str, *sample: str) -> None:
    """sample は、check の source から後ろの引数。"""
    code, output = check(folder, capsys, *sample)
    assert "読めない" not in output
    assert code == 1
    assert f"：{rule}" in output


def assert_quiet(folder: Path, capsys: pytest.CaptureFixture[str], rule: str, *sample: str) -> None:
    _, output = check(folder, capsys, *sample)
    assert "読めない" not in output
    assert f"：{rule}" not in output


@pytest.mark.only_in_image
@pytest.mark.parametrize("sample", BROKEN.values(), ids=BROKEN.keys())
def test_broken_sample_is_found(
    tmp_path: Path, capsys: pytest.CaptureFixture[str], sample: tuple[str, ...]
) -> None:
    assert_found(tmp_path, capsys, *sample)


@pytest.mark.only_in_image
@pytest.mark.parametrize("sample", GOOD.values(), ids=GOOD.keys())
def test_good_sample_is_not_reported(
    tmp_path: Path, capsys: pytest.CaptureFixture[str], sample: tuple[str, ...]
) -> None:
    assert_quiet(tmp_path, capsys, *sample)
