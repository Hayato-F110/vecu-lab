"""C の書き方の決まり38・39・42〜48の、破った見本と守った見本。形は test_c_rules_samples.py と同じ。"""

from pathlib import Path

import pytest
from c_rules_forms import ARGUMENT, CONDITION
from c_rules_layout import (
    BOOL,
    COMPARE,
    CONSTANT_ONLY,
    DECLARE_FIRST,
    ORDER,
    RESET,
)
from test_c_rules_samples import assert_found, assert_quiet, body

ELSE = "\n{\n(void)Get();\n}\nelse\n{\n/* なし */\n}"
X = "static uint8_t x;\n"
Q = "(void)Get();"
P = "static void P(void);\n"
P_BODY = "static void P(void)\n{\n(void)Get();\n}\n"
CALLS_P = body("P();")
LONG = "typedef struct\n{\nuint8_t x[8];\n} Long;\n"
WIPE = "void Crypto_Wipe(uint8_t *data, uint32_t length);\n"

BROKEN = {
    # 38・42：条件
    "if の条件の数字": (CONDITION, body(f"if (a > 1U){ELSE}")),
    "if の条件の、つないだ中の数字": (CONDITION, body(f"if ((a > b) && (a > 1U)){ELSE}")),
    "if の条件の、かっこのない比較": (CONDITION, body(f"if (a > b && a != LIMIT){ELSE}")),
    "if の条件の、つないだ中の計算": (CONDITION, body(f"if ((a > b) || ((a + b) > LIMIT)){ELSE}")),
    "if の条件の、つないだ中の変数だけ": (CONDITION, body(f"if ((a > b) || a){ELSE}")),
    "if の条件の、かっこのない && と ||": (
        CONDITION,
        body(f"if ((a > b) && (a != LIMIT) || (b == OK)){ELSE}"),
    ),
    "for の条件が <=": (CONDITION, body(f"uint8_t i;\nfor (i = 0U; i <= LIMIT; i++)\n{{\n{Q}\n}}")),
    "for の条件が !=": (CONDITION, body(f"uint8_t i;\nfor (i = 0U; i != LIMIT; i++)\n{{\n{Q}\n}}")),
    "for の条件の数字": (CONDITION, body(f"uint8_t i;\nfor (i = 0U; i < 4U; i++)\n{{\n{Q}\n}}")),
    # 39：引数
    "引数の数字": (ARGUMENT, body("F(a, 1U);")),
    "引数の文字列": (ARGUMENT, "#include <stdio.h>\n" + body('(void)puts("x");')),
    "引数の、番号が数字の要素のアドレス": (ARGUMENT, body("static uint8_t t[4];\nUse(&t[1]);")),
    # 43：文の中の比較
    "代入の比較": (COMPARE, body(X + "x = (a > b);\n(void)x;")),
    "代入の &&": (COMPARE, body(X + "x = (a && b);\n(void)x;")),
    "return の比較": (COMPARE, "Status K(uint8_t a)\n{\nreturn (Status)(a == OK);\n}\n"),
    "引数の比較": (COMPARE, body("(void)K((uint8_t)(a > b));")),
    "配列の番号の比較": (COMPARE, body("static uint8_t t[2];\nt[a > b] = a;")),
    "for の進める所の比較": (
        COMPARE,
        body(f"uint8_t i;\nfor (i = 0U; i < LIMIT; i = (uint8_t)(i + (a > b)))\n{{\n{Q}\n}}"),
    ),
    # 44：bool
    "bool の変数": (BOOL, "#include <stdbool.h>\n" + body("static bool x;\nx = 0;\n(void)x;")),
    "_Bool の引数": (BOOL, "void P(_Bool x);\n"),
    "true": (BOOL, "#include <stdbool.h>\n" + body(X + "x = true;")),
    "atomic_bool": (BOOL, "#include <stdatomic.h>\nstatic atomic_bool S;\n" + body("atomic_store(&S, a);")),
    # 45：宣言の場所
    "文のあとの宣言": (DECLARE_FIRST, body(f"{Q}\nuint8_t x;\nx = a;\n(void)x;")),
    "if の中の宣言": (
        DECLARE_FIRST,
        body(f"if (a > b)\n{{\nuint8_t x;\nx = a;\n(void)x;\n}}\nelse\n{{\n{Q}\n}}"),
    ),
    # 46：ファイルの中の順番
    "define のあとの include": (ORDER, "#define N (1U)\n#include <stdio.h>\n" + body(Q)),
    "型のあとの define": (ORDER, "typedef uint32_t Big;\n#define N (1U)\n" + body(Q)),
    "プロトタイプのあとの型": (ORDER, P + "typedef uint32_t Big;\n" + P_BODY + CALLS_P),
    "変数のあとのプロトタイプ": (ORDER, "static uint8_t X;\n" + P + P_BODY + body("X = a;\nP();")),
    "関数のあとの変数": (ORDER, body(Q) + "static const uint8_t T[2] = {1U, 2U};\n"),
    "関数のあとのプロトタイプ": (ORDER, body(Q) + P + P_BODY),
    "#if の中の、型のあとの define": (
        ORDER,
        "typedef uint32_t Big;\n#if defined(__linux__)\n#define N (1U)\n#endif\n" + body(Q),
    ),
    # 47：static のローカル変数を戻す
    "戻し忘れ": (RESET, body(X + "x = a;\nUse(&x);")),
    "一部だけ戻す": (RESET, body(X + "static uint8_t y;\nx = a;\ny = b;\nUse(&x);\nUse(&y);\nx = 0U;")),
    "使う前に戻す": (RESET, body(X + "x = 0U;\nx = a;\nUse(&x);")),
    "変数の値で戻す": (RESET, body(X + "Use(&x);\nx = a;")),
    "if の中だけで戻す": (RESET, body(X + f"Use(&x);\nif (a > b)\n{{\nx = 0U;\n}}\nelse\n{{\n{Q}\n}}")),
    "配列の1つだけ戻す": (RESET, body("static uint8_t t[4];\nUse(t);\nt[0] = 0U;")),
    "配列の一部だけ、くり返しで戻す": (
        RESET,
        body("static uint8_t t[4];\nuint8_t i;\nUse(t);\nfor (i = 0U; i < 2U; i++)\n{\nt[i] = 0U;\n}"),
    ),
    "消す関数で、一部だけ戻す": (RESET, WIPE + body("static uint8_t t[8];\nUse(t);\nCrypto_Wipe(t, LIMIT);")),
    "くり返しの変数でない番号だけを戻す": (
        RESET,
        body(
            "static uint8_t t[4];\nuint8_t i;\nuint8_t j;\nUse(t);\nj = a;\n"
            "for (i = 0U; i < 4U; i++)\n{\nt[j] = 0U;\n}"
        ),
    ),
    "くり返しで、1つおきに戻す": (
        RESET,
        body("static uint8_t t[4];\nuint8_t i;\nUse(t);\nfor (i = 0U; i < 4U; i += 2U)\n{\nt[i] = 0U;\n}"),
    ),
    "くり返しの条件が、別の変数": (
        RESET,
        body(
            "static uint8_t t[4];\nuint8_t i;\nuint8_t j;\nUse(t);\nj = a;\n"
            "for (i = 0U; j < 4U; i++)\n{\nt[i] = 0U;\n}"
        ),
    ),
    "消す関数に、バイトの数でなく要素の数を渡す": (
        RESET,
        WIPE + body("static uint32_t t[LIMIT];\n(void)t[a];\nCrypto_Wipe((uint8_t *)t, LIMIT);"),
    ),
    "構造体を、関数の中の、0 でない値の表で戻す": (
        RESET,
        body("static const Item used = {5U};\nstatic Item f;\nUseItem(&f);\nf = used;"),
    ),
    "構造体を、0 でない値の表で戻す": (
        RESET,
        "static const Item Used = {5U};\n" + body("static Item f;\nUseItem(&f);\nf = Used;"),
    ),
    "配列の欄の一部が 0 でない表で戻す": (
        RESET,
        LONG + "static const Long Used = {{0U, 5U}};\n" + body("static Long f;\nUse(f.x);\nf = Used;"),
    ),
    "0 でない値を入れて終わる": (RESET, body(X + "x = a;\nUse(&x);\nx = LIMIT;")),
    # 48：define は定数1つ
    "計算のある define": (CONSTANT_ONLY, "#define N (1U + 2U)\n" + body(Q)),
    "sizeof の define": (CONSTANT_ONLY, "#define N ((uint8_t)sizeof(Item))\n" + body(Q)),
    "引数のある define": (CONSTANT_ONLY, "#define N(a) (a)\n" + body(Q)),
    "ほかの名前の define": (CONSTANT_ONLY, "#define N (LIMIT)\n" + body(Q)),
    "波かっこの define": (CONSTANT_ONLY, "#define N {0U}\n" + body(Q)),
}
GOOD = {
    "if の条件の、変数と定数": (CONDITION, body(f"if ((a > b) && (a != LIMIT)){ELSE}")),
    "if の条件の、同じ演算子で3つ": (CONDITION, body(f"if ((a > b) && (a != LIMIT) && (b == OK)){ELSE}")),
    "if の条件の、3つつなぐ": (CONDITION, body(f"if (((a > b) && (a != LIMIT)) || (b == OK)){ELSE}")),
    "for の <": (CONDITION, body(f"uint8_t i;\nfor (i = 0U; i < LIMIT; i++)\n{{\n{Q}\n}}")),
    "引数の、変数と定数": (ARGUMENT, body("F(a, LIMIT);")),
    "引数の NULL": (ARGUMENT, body("Use(NULL);")),
    "if の条件の比較": (COMPARE, body(f"if (a > b){ELSE}")),
    "ビルドのときの確かめ": (COMPARE, '_Static_assert(sizeof(Item) == 1U, "x");\n' + body(Q)),
    "TRUE の名前": (BOOL, "#define TRUE (1U)\n" + body(X + "x = TRUE;\n/* bool */\nUse(&x);")),
    "先頭の宣言": (
        DECLARE_FIRST,
        body("static const uint8_t t[2] = {1U, 2U};\nuint8_t x;\nx = a;\n(void)x;\nUse(t);"),
    ),
    "決めた順番": (
        ORDER,
        "#include <stdio.h>\n#define N (1U)\ntypedef uint32_t Big;\n"
        + P
        + "static uint8_t X;\n"
        + P_BODY
        + body("X = a;\nP();"),
    ),
    "条件つきの include と define": (
        ORDER,
        "#if defined(__linux__)\n#include <stdio.h>\n#define N (1U)\n#endif\n" + body(Q),
    ),
    "終わりで戻す": (RESET, body(X + "x = a;\nUse(&x);\nx = 0U;")),
    "return の前で戻す": (
        RESET,
        "Status K(uint8_t a)\n{\n" + X + "Status r;\nx = a;\nr = Get();\nUse(&x);\nx = 0U;\nreturn r;\n}\n",
    ),
    "配列を、全部のくり返しで戻す": (
        RESET,
        "#define LENGTH (4U)\n"
        + body(
            "static uint8_t t[LENGTH];\nuint8_t i;\nUse(t);\nfor (i = 0U; i < LENGTH; i++)\n{\nt[i] = 0U;\n}"
        ),
    ),
    "配列を、消す関数で戻す": (
        RESET,
        WIPE + body("static uint8_t t[LIMIT];\nUse(t);\nCrypto_Wipe(t, LIMIT);"),
    ),
    "構造体を、空の値で戻す": (
        RESET,
        "static const Item Empty = {0U};\n" + body("static Item f;\nf.x = a;\nUseItem(&f);\nf = Empty;"),
    ),
    "構造体を、関数の中の空の値で戻す": (
        RESET,
        body("static const Item empty = {0U};\nstatic Item f;\nf.x = a;\nUseItem(&f);\nf = empty;"),
    ),
    "配列の欄を持つ構造体を、空の値で戻す": (
        RESET,
        LONG + "static const Long Empty = {{0U}};\n" + body("static Long f;\nUse(f.x);\nf = Empty;"),
    ),
    "文字の配列を、終わりの文字で戻す": (
        RESET,
        "#define LENGTH (4U)\n#define TEXT_END ('\\0')\n"
        + body(
            "static char t[LENGTH];\nuint8_t i;\n(void)puts(t);\n"
            "for (i = 0U; i < LENGTH; i++)\n{\nt[i] = TEXT_END;\n}"
        ).replace("void F", "int puts(const char *s);\nvoid F"),
    ),
    "const の表は戻さない": (RESET, body("static const uint8_t t[2] = {1U, 2U};\nUse(t);")),
    "数の define": (CONSTANT_ONLY, "#define N (4U)\n" + body(Q)),
    "型の付いた数の define": (CONSTANT_ONLY, "#define N ((uint8_t)4U)\n" + body(Q)),
    "文字列の define": (CONSTANT_ONLY, '#define N ("a + b")\n' + body(Q)),
    "値のない define": (CONSTANT_ONLY, "#define N\n" + body(Q)),
}


@pytest.mark.only_in_image
@pytest.mark.parametrize("sample", BROKEN.values(), ids=BROKEN.keys())
def test_broken_layout_is_found(
    tmp_path: Path, capsys: pytest.CaptureFixture[str], sample: tuple[str, ...]
) -> None:
    assert_found(tmp_path, capsys, *sample)


@pytest.mark.only_in_image
@pytest.mark.parametrize("sample", GOOD.values(), ids=GOOD.keys())
def test_good_layout_is_not_reported(
    tmp_path: Path, capsys: pytest.CaptureFixture[str], sample: tuple[str, ...]
) -> None:
    assert_quiet(tmp_path, capsys, *sample)
