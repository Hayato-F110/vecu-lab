"""式と型の書き方の決まり（3・34〜41）の、破った見本と守った見本。形は test_c_rules_samples.py と同じ。"""

from pathlib import Path

import pytest
from c_rules_files import IN_HEADER
from c_rules_forms import (
    ARGUMENT,
    BARE_FUNCTION,
    CALL_IN_EXPRESSION,
    CONDITION,
    DEFINE,
    PADDING,
    POINTER_ORDER,
    RETURN_VALUE,
    TERNARY,
    UNMEASURED,
    VOID_POINTER,
)
from test_c_rules_samples import HEADER, assert_found, assert_quiet, body, typed

ELSE = "\n{\n(void)Get();\n}\nelse\n{\n/* なし */\n}"
X = "static uint8_t x;\n"
ATOMIC = "#include <stdatomic.h>\nstatic atomic_int S;\n"
ERRNO = "#include <errno.h>\n"
MACRO_ONLY = "#ifndef PART_H\n#define PART_H\n#define N 4U\n#endif\n"


def header(text: str) -> str:
    return HEADER.replace("#endif\n", f"{text}\n#endif\n")


PADDED = "typedef struct\n{\nuint8_t a;\nuint8_t pad[3];\n} Full;\n"

POINTERS = "static const uint8_t *p;\nstatic const uint8_t *q;\n"
CALLBACK = "typedef void (*Callback)(uint8_t a, uint8_t b);\n"

BROKEN = {
    "かっこのない数": (DEFINE, "#define N 4U\n" + body("(void)Get();")),
    "型だけがかっこの中": (DEFINE, "#define N (uint8_t)4U\n" + body("(void)Get();")),
    "かっこが2組": (DEFINE, "#define N (1U) + (2U)\n" + body("(void)Get();")),
    "引数のある define": (DEFINE, "#define N(a) a\n" + body("(void)Get();")),
    "次の行に続く define": (DEFINE, "#define N \\\n    4U\n" + body("(void)Get();")),
    "三項演算子": (TERNARY, body(X + "x = (a > b) ? a : b;")),
    "1バイトの構造体": (PADDING, body("(void)Get();")),
    "6バイトの構造体": (
        PADDING,
        "struct Six\n{\nuint16_t a[3];\n};\n" + body("(void)Get();"),
        HEADER.replace("uint8_t x;", "uint32_t x;"),
    ),
    "構造体の中の、名前のある構造体": (
        PADDING,
        "struct Out\n{\nstruct In\n{\nuint8_t a;\n} in;\nuint8_t pad[3];\n};\n" + body("(void)Get();"),
        HEADER.replace("uint8_t x;", "uint32_t x;"),
    ),
    "構造体の中の、名前のない構造体": (
        UNMEASURED,
        "struct Out\n{\nstruct\n{\nuint8_t a;\n} in;\nuint8_t pad[3];\n};\n" + body("(void)Get();"),
    ),
    "変数だけの、名前のない構造体": (UNMEASURED, "static struct\n{\nuint8_t a;\n} S;\n" + body("Use(&S.a);")),
    "ポインターだけに名前を付けた構造体": (
        UNMEASURED,
        "typedef struct\n{\nuint8_t a;\n} *Ptr;\n" + body("(void)Get();"),
    ),
    "関数の中の構造体": (UNMEASURED, body("struct In\n{\nuint8_t a;\n};\nstatic struct In s;\nUse(&s.a);")),
    "外の関数に渡す関数の、中の void *": (
        VOID_POINTER,
        "static int By(const void *l, const void *r);\nstatic int By(const void *l, const void *r)\n"
        "{\nstatic const void *p;\np = l;\n(void)p;\n(void)r;\nreturn 0;\n}\n"
        + body("static uint8_t t[4];\nqsort(t, 4U, 1U, By);"),
    ),
    "void * の変数": (VOID_POINTER, body("static void *p;\np = NULL;\n(void)p;")),
    "const void * の引数": (VOID_POINTER, "void P(const void *p);\nvoid P(const void *p)\n{\n(void)p;\n}\n"),
    "void * を返す関数": (VOID_POINTER, "void *P(void);\n"),
    "void * の欄": (VOID_POINTER, "typedef struct\n{\nvoid *p;\n} Box;\n"),
    "void * への変換": (VOID_POINTER, body("static const uint8_t *p;\np = (void *)&a;\n(void)p;")),
    "自分の関数に渡す void *": (
        VOID_POINTER,
        "void P(void *p);\nvoid P(void *p)\n{\n(void)p;\n}\n" + body("P(NULL);"),
    ),
    "条件が2つ": (CONDITION, body(f"if ((a > b) && (a > 1U)){ELSE}")),
    "条件が関数": (CONDITION, body(f"if (Get() == OK){ELSE}")),
    "条件が値だけ": (CONDITION, body(f"if (a){ELSE}")),
    "条件が否定": (CONDITION, body(f"if (!a){ELSE}")),
    "条件の中の計算": (CONDITION, body(f"if ((a + 1U) > b){ELSE}")),
    "条件の中の sizeof": (CONDITION, body(f"if (a > sizeof(b)){ELSE}")),
    "for の条件が2つ": (
        CONDITION,
        body("uint8_t i;\nfor (i = 0U; (i < LIMIT) && (a > b); i++)\n{\n(void)Get();\n}"),
    ),
    "引数の計算": (ARGUMENT, body("(void)K((uint8_t)(a + 1U));")),
    "引数の比較": (ARGUMENT, body("(void)K(a > b);")),
    "引数の関数": (ARGUMENT, body("(void)K(Get());")),
    "引数の sizeof": (ARGUMENT, body("(void)K(sizeof(a));")),
    "引数の番号の計算": (ARGUMENT, body("static uint8_t t[4];\n(void)K(t[a + 1U]);")),
    "マクロの引数に書いた計算": (
        ARGUMENT,
        "#define SAME(v) (v)\n" + body("(void)K(SAME((uint8_t)(a + 1U)));"),
    ),
    "計算の中の関数": (CALL_IN_EXPRESSION, body(X + "x = (uint8_t)(Get() + 1U);")),
    "比較の中の関数": (CALL_IN_EXPRESSION, body(f"if (Get() == OK){ELSE}")),
    "否定の中の関数": (CALL_IN_EXPRESSION, body("static _Bool x;\nx = !Get();")),
    "足して代入の中の関数": (CALL_IN_EXPRESSION, body(X + "x += Get();")),
    "番号の中の関数": (CALL_IN_EXPRESSION, body(X + "static uint8_t t[4];\nx = t[Get()];")),
    "指す先を取り出す関数": (
        CALL_IN_EXPRESSION,
        "Item *Find(void);\n" + body(X + "x = Find()->x;"),
    ),
    "指す先を読む関数": (CALL_IN_EXPRESSION, "uint8_t *Find(void);\n" + body(X + "x = *Find();")),
    "比較の中の atomic_load": (CALL_IN_EXPRESSION, ATOMIC + body(f"if (atomic_load(&S) == 1){ELSE}")),
    "条件の中の atomic_load": (CONDITION, ATOMIC + body(f"if (atomic_load(&S) == 1){ELSE}")),
    "atomic_store の引数の計算": (ARGUMENT, ATOMIC + body("atomic_store(&S, a + 1);")),
    "atomic_load どうしの比較": (CONDITION, ATOMIC + body(f"if (atomic_load(&S) == atomic_load(&S)){ELSE}")),
    "引数の atomic_load": (ARGUMENT, ATOMIC + body("exit(atomic_load(&S));")),
    "return の atomic_load": (
        RETURN_VALUE,
        ATOMIC + "int G(void);\nint G(void)\n{\nreturn atomic_load(&S);\n}\n",
    ),
    "マクロだけのヘッダーの define": (DEFINE, "typedef int Number;\n", MACRO_ONLY),
    "引数に書いた構造体の値": (ARGUMENT, "void P(Item i);\n" + body("P((Item){a});")),
    "return の計算": (RETURN_VALUE, "Status K(uint8_t a)\n{\nreturn (Status)(a + 1U);\n}\n"),
    "return の関数": (RETURN_VALUE, "Status K(uint8_t a)\n{\n(void)a;\nreturn Get();\n}\n"),
    "return の数": (RETURN_VALUE, "Status K(uint8_t a)\n{\n(void)a;\nreturn 1U;\n}\n"),
    "ヘッダーの const でない extern": (IN_HEADER, body("(void)Get();"), header("extern uint8_t Shared;")),
    "ヘッダーの指す先だけが const の extern": (
        IN_HEADER,
        body("(void)Get();"),
        header("extern const char *Names[];"),
    ),
    **{
        f"ポインターどうしの {mark}": (POINTER_ORDER, POINTERS + body(f"if (p {mark} q){ELSE}"))
        for mark in ("<", "<=", ">", ">=")
    },
    "名前を付けたポインターの大小": (
        POINTER_ORDER,
        "typedef const uint8_t *Ptr;\nstatic Ptr p;\nstatic Ptr q;\n" + body(f"if (p < q){ELSE}"),
    ),
    "配列とポインターの大小": (
        POINTER_ORDER,
        "static const uint8_t *p;\nstatic uint8_t t[4];\n" + body(f"if (p < t){ELSE}"),
    ),
    "& のない関数を引数に書く": (
        BARE_FUNCTION,
        "static int By(const void *l, const void *r);\nstatic int By(const void *l, const void *r)\n"
        "{\n(void)l;\n(void)r;\nreturn 0;\n}\n" + body("static uint8_t t[4];\nqsort(t, 4U, 1U, By);"),
    ),
    "& のない関数を表に書く": (BARE_FUNCTION, CALLBACK + "static const Callback Table[1] = {F};\n"),
    "& のない関数を代入する": (BARE_FUNCTION, CALLBACK + body("static Callback c;\nc = F;")),
    "& のない関数を NULL と比べる": (BARE_FUNCTION, body(f"if (F == NULL){ELSE}")),
}
GOOD = {
    "かっこのある define": (DEFINE, "#define N ((uint8_t)(1U + 2U))\n" + body("(void)Get();")),
    "構造体の初めの値の define": (DEFINE, "#define N(a) {.x = (a)}\n" + body("(void)Get();")),
    "値のない define": (DEFINE, "#define N /* 印 */\n" + body("(void)Get();")),
    "コメントの中の define": (DEFINE, "/*\n#define N 4U\n*/\n" + body("(void)Get();")),
    "4バイトにした構造体": (
        PADDING,
        PADDED + body("(void)Get();"),
        HEADER.replace("uint8_t x;", "uint32_t x;"),
    ),
    "NULL": (VOID_POINTER, body("static const uint8_t *p;\np = NULL;\nUse(p);")),
    "外の関数に渡す": (VOID_POINTER, body("static uint8_t t[4];\nfree(t);")),
    "外の関数が決めた形の関数": (
        VOID_POINTER,
        "static int By(const void *l, const void *r);\nstatic int By(const void *l, const void *r)\n"
        "{\n(void)l;\n(void)r;\nreturn 0;\n}\n" + body("static uint8_t t[4];\nqsort(t, 4U, 1U, By);"),
    ),
    "外の関数から受ける変数": (VOID_POINTER, body("static void *p;\np = malloc(4U);\nfree(p);")),
    "変数どうしの比較": (CONDITION, body(f"if (a > b){ELSE}")),
    "ポインターが同じか": (POINTER_ORDER, POINTERS + body(f"if (p == q){ELSE}\nif (p != q){ELSE}")),
    "指す先の大小": (POINTER_ORDER, POINTERS + body(f"if (*p < *q){ELSE}")),
    "数の大小": (POINTER_ORDER, body(f"if (a < b){ELSE}")),
    "& を付けた関数": (BARE_FUNCTION, CALLBACK + "static const Callback Table[1] = {&F};\n"),
    "関数の呼び出し": (BARE_FUNCTION, CALLBACK + body("static Callback c;\nF(a, b);\nc(a, b);\n(*c)(a, b);")),
    "マクロに渡した関数": (BARE_FUNCTION, "#define RUN(f) (f(a, b))\n" + body("RUN(F);")),
    "名前付きの定数との比較": (CONDITION, body(f"if (a == OK){ELSE}")),
    "計算の入った定数との比較": (CONDITION, "#define N (LIMIT * 2U)\n" + body(f"if (a == N){ELSE}")),
    "欄と要素の比較": (CONDITION, body(f"static Item t[4];\nif (t[a].x == b){ELSE}")),
    "止まらない for": (CONDITION, body("for (;;)\n{\n(void)Get();\n}")),
    "変数・定数・数の引数": (ARGUMENT, body("F(a, LIMIT);\nF(b, 1U);")),
    "アドレスの引数": (ARGUMENT, body("static uint8_t t[4];\nUse(&t[1]);\nUse(t);\nUse(&t[a]);")),
    "名前を付けた sizeof": (ARGUMENT, "#define N ((uint8_t)sizeof(Item))\n" + body("(void)K(N);")),
    "引数の型が共用体の外の関数": (
        ARGUMENT,
        "#define _GNU_SOURCE\n#include <sys/socket.h>\n"
        + body("static struct sockaddr s;\n(void)bind(1, (const struct sockaddr *)&s, 1U);"),
    ),
    "欄の引数": (ARGUMENT, body("static Item f;\n(void)K(f.x);")),
    "関数の結果を代入": (CALL_IN_EXPRESSION, body(X + "x = Get();\nx = (uint8_t)K(a);")),
    "atomic_load の結果を代入": (CALL_IN_EXPRESSION, ATOMIC + body("static int x;\nx = atomic_load(&S);")),
    "errno との比較": (CONDITION, ERRNO + body(f"if (errno == EINTR){ELSE}")),
    "計算の中の errno": (
        CALL_IN_EXPRESSION,
        ERRNO + body("static _Bool x;\nx = (a == 0U) && (errno == EINTR);"),
    ),
    "return の変数": (RETURN_VALUE, "Status K(uint8_t a)\n{\nreturn a;\n}\n"),
    "return の名前付きの定数": (RETURN_VALUE, typed("(void)a;")),
    "値を返さない return": (RETURN_VALUE, body("(void)Get();\nreturn;")),
    "ヘッダーの extern const の表": (
        IN_HEADER,
        body("(void)Get();"),
        header("extern const uint8_t Table[];\nextern const Item One;\nextern const char *const Names[];"),
    ),
}


@pytest.mark.only_in_image
@pytest.mark.parametrize("sample", BROKEN.values(), ids=BROKEN.keys())
def test_broken_form_is_found(
    tmp_path: Path, capsys: pytest.CaptureFixture[str], sample: tuple[str, ...]
) -> None:
    assert_found(tmp_path, capsys, *sample)


@pytest.mark.only_in_image
@pytest.mark.parametrize("sample", GOOD.values(), ids=GOOD.keys())
def test_good_form_is_not_reported(
    tmp_path: Path, capsys: pytest.CaptureFixture[str], sample: tuple[str, ...]
) -> None:
    assert_quiet(tmp_path, capsys, *sample)
