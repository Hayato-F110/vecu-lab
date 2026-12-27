"""C の書き方の決まりのうち、値の使われ方を見るものの見本。書き方は test_c_rules_samples.py と同じ。"""

from pathlib import Path

import pytest
from c_rules_flow import EQUAL, NULL, OVERFLOW, READ_ONLY, SIGNED
from test_c_rules_samples import assert_found, assert_quiet, body, typed

ELSE = "\nelse\n{\n/* なし */\n}"


def pointer(text: str, parameter: str = "const uint8_t *p") -> str:
    return f"void P({parameter});\nvoid P({parameter})\n{{\n{text}\n}}\n"


def checked(text: str, parameter: str = "const uint8_t *p") -> str:
    """NULL を確かめてから使う関数。"""
    return pointer(f"if (p != NULL)\n{{\n{text}\n}}{ELSE}", parameter)


BROKEN = {
    "数えた値を == で見る": (
        EQUAL,
        body(f"static uint8_t n;\nif (n == LIMIT)\n{{\nn = 0U;\n}}{ELSE}\nn++;"),
    ),
    "左右が逆": (EQUAL, body(f"static uint8_t n;\nif (LIMIT == n)\n{{\nn = 0U;\n}}{ELSE}\nn++;")),
    "+= で数えた値": (EQUAL, body(f"static uint8_t n;\nif (n == LIMIT)\n{{\nn = 0U;\n}}{ELSE}\nn += a;")),
    "for の終わり": (EQUAL, body("uint8_t i;\nfor (i = 0U; !(i == LIMIT); i++)\n{\n(void)Get();\n}")),
    "1つの値を読むだけ": (READ_ONLY, checked("(void)K(*p);")),
    "構造体を読むだけ": (READ_ONLY, checked("(void)K(p->x);", "const Item *p")),
    "確かめずに書く": (NULL, pointer("*p = 1U;", "uint8_t *p")),
    "独自の型の引数": (NULL, pointer("p->x = 1U;", "Item *p")),
    "2つのうち1つだけ確かめる": (
        NULL,
        pointer(f"if (p != NULL)\n{{\n*p = *q;\n}}{ELSE}", "uint8_t *p, const uint8_t *q"),
    ),
    "static の関数でも確かめる": (
        NULL,
        "static void P(uint8_t *p);\nstatic void P(uint8_t *p)\n{\n*p = 1U;\n}\n" + body("P(NULL);"),
    ),
    "int の変数": (SIGNED, body("int x;\nx = (int)a;\n(void)x;")),
    "int32_t の変数": (SIGNED, body("int32_t x;\nx = (int32_t)a;\n(void)x;")),
    "引数の2つ目": (
        SIGNED,
        pointer("(void)a;\n(void)b;", "uint8_t a, int b"),
    ),
    "戻り値": (SIGNED, "static int P(void);\nstatic int P(void)\n{\nreturn 1;\n}\n" + body("(void)P();")),
    "--wrap の本体だけで使う変数": (
        SIGNED,
        "int __wrap_atoi(const char *text);\nint __wrap_atoi(const char *text)\n"
        "{\nint x;\nx = 1;\n(void)x;\n(void)text;\nreturn 0;\n}\n",
    ),
    "構造体の欄": (SIGNED, "typedef struct\n{\nlong x;\n} Bad;\n" + body("(void)a;")),
    "上限なし": (OVERFLOW, body("static uint8_t n;\nn++;")),
    "上限なしの +=": (OVERFLOW, body("static uint8_t n;\nn += a;")),
    "別の変数を確かめている": (OVERFLOW, body(f"static uint8_t n;\nif (a < LIMIT)\n{{\nn++;\n}}{ELSE}")),
    "上限を超えても足すことがある if": (
        OVERFLOW,
        body(f"static uint8_t n;\nif ((n < LIMIT) || (a != b))\n{{\nn++;\n}}{ELSE}"),
    ),
    "下限だけを確かめている": (OVERFLOW, body(f"static uint8_t n;\nif (n > 0U)\n{{\nn++;\n}}{ELSE}")),
    "上限を超えた側で足す": (
        OVERFLOW,
        body("static uint8_t n;\nif (n < LIMIT)\n{\n(void)Get();\n}\nelse\n{\nn++;\n}"),
    ),
    "上限を超えても続くことがある for": (
        OVERFLOW,
        body("uint8_t i;\nfor (i = 0U; (i < LIMIT) || (a != b); i++)\n{\n(void)Get();\n}"),
    ),
    "独自の型を返す関数の中の ++": (OVERFLOW, typed("static uint8_t n;\nn++;")),
    "main の、返さない変数": (
        SIGNED,
        "int main(void)\n{\nstatic int i;\nstatic int code;\ni = 0;\n(void)i;\ncode = 0;\nreturn code;\n}\n",
    ),
}
GOOD = {
    ">= で見る": (EQUAL, body(f"static uint8_t n;\nif (n >= LIMIT)\n{{\nn = 0U;\n}}{ELSE}\nn++;")),
    "0 と比べる": (EQUAL, body(f"static uint8_t n;\nif (n == 0U)\n{{\n(void)Get();\n}}{ELSE}\nn++;")),
    "数えない値を比べる": (EQUAL, body(f"if (a == LIMIT)\n{{\n(void)Get();\n}}{ELSE}")),
    "番号が同じかを見る": (
        EQUAL,
        body(f"uint8_t i;\nfor (i = 0U; i < LIMIT; i++)\n{{\nif (i == a)\n{{\n(void)Get();\n}}{ELSE}\n}}"),
    ),
    "書き込む": (READ_ONLY, checked("*p = 1U;", "uint8_t *p")),
    "構造体に書き込む": (READ_ONLY, checked("p->x = 1U;", "Item *p")),
    "配列として読む": (READ_ONLY, checked("(void)K(p[1]);")),
    "ほかの関数に渡す": (READ_ONLY, checked("Use(p);")),
    "確かめてから使う": (NULL, checked("*p = 1U;", "uint8_t *p")),
    "== NULL で断る": (NULL, pointer("if (p == NULL)\n{\n(void)Get();\n}\nelse\n{\nUse(p);\n}")),
    "使わないポインター": (NULL, pointer("(void)p;")),
    "ポインターのない関数": (NULL, body("(void)a;")),
    "符号なし": (SIGNED, body("uint32_t x;\nx = a;\n(void)x;")),
    "文字": (SIGNED, body('static const char *p;\np = "x";\n(void)p;')),
    "main": (SIGNED, "int main(void)\n{\nreturn 0;\n}\n"),
    "main が返す変数": (SIGNED, "int main(void)\n{\nstatic int code;\ncode = 0;\nreturn code;\n}\n"),
    "--wrap の戻り値と引数": (
        SIGNED,
        "int __wrap_abs(int value);\nint __wrap_abs(int value)\n"
        "{\nint result;\nresult = 0;\n(void)value;\nreturn result;\n}\n",
    ),
    "外のヘッダーが宣言した関数の、代わりの実体": (
        SIGNED,
        "int abs(int value)\n{\nint result;\nresult = 0;\n(void)value;\nreturn result;\n}\n",
    ),
    "main の引数": (SIGNED, "int main(int argc, char **argv)\n{\n(void)argc;\n(void)argv;\nreturn 0;\n}\n"),
    "外の関数の戻り値を受ける": (SIGNED, body("int x;\nx = atoi(NULL);\n(void)x;")),
    "外の関数に渡す": (SIGNED, "void P(int code);\nvoid P(int code)\n{\nexit(code);\n}\n"),
    "for の上限": (OVERFLOW, body("uint8_t i;\nfor (i = 0U; i < LIMIT; i++)\n{\n(void)Get();\n}")),
    "上限と、ほかの条件を見る for": (
        OVERFLOW,
        body("uint8_t i;\nfor (i = 0U; (i < LIMIT) && (a != b); i++)\n{\n(void)Get();\n}"),
    ),
    "上限に届いた側と分けて足す": (
        OVERFLOW,
        body("static uint8_t n;\nif ((n >= LIMIT) || (a != b))\n{\nn = 0U;\n}\nelse\n{\nn++;\n}"),
    ),
    "先に上限を確かめる": (OVERFLOW, body(f"static uint8_t n;\nif (n < LIMIT)\n{{\nn++;\n}}{ELSE}")),
}


@pytest.mark.only_in_image
@pytest.mark.parametrize("sample", BROKEN.values(), ids=BROKEN.keys())
def test_broken_value(tmp_path: Path, capsys: pytest.CaptureFixture[str], sample: tuple[str, ...]) -> None:
    assert_found(tmp_path, capsys, *sample)


@pytest.mark.only_in_image
@pytest.mark.parametrize("sample", GOOD.values(), ids=GOOD.keys())
def test_good_value(tmp_path: Path, capsys: pytest.CaptureFixture[str], sample: tuple[str, ...]) -> None:
    assert_quiet(tmp_path, capsys, *sample)
