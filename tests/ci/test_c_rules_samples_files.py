"""C の書き方の決まりのうち、ファイルの全体や、ファイルどうしの関係を見るものの見本。"""

from pathlib import Path

import c_rules
import pytest
from c_rules_files import (
    COMMENT,
    CONCURRENT,
    CONFUSING,
    GUARD,
    IN_HEADER,
    LONG_FILE,
    LONG_FUNCTION,
    RECURSION,
    STATIC_FUNCTION,
    STATIC_VARIABLE,
)
from test_c_rules_samples import HEADER, assert_found, assert_quiet, body

EMPTY = body("(void)Get();")
END = "#endif\n"


def function(name: str, call: str) -> str:
    return f"void {name}(void);\nvoid {name}(void)\n{{\n{call}\n}}\n"


def header(line: str) -> str:
    """見本のヘッダーの最後に、1つ足す。"""
    return HEADER.replace(END, line + END)


NO_GUARD = HEADER.replace("#ifndef PART_H\n#define PART_H\n", "").replace(END, "")
WRONG_GUARD = HEADER.replace("#define PART_H", "#define PART")
STATIC = "static void P(void);\nstatic void P(void)\n{\n(void)0;\n}\n"

MAIN = "int main(void)\n{\nF(1U, 2U);\nreturn 0;\n}\n"
FUZZER_ENTRY = (
    "#include <stddef.h>\nint LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);\n"
    "int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)\n"
    "{\n(void)data;\n(void)size;\nreturn 0;\n}\n"
)

# 名前 → （決まり、part.c、part.h、other.c）
BROKEN = {
    # 同時に動く処理の部品
    "threads.h": (CONCURRENT, "#include <threads.h>\n" + EMPTY, HEADER, ""),
    "stdatomic.h": (CONCURRENT, "#include <stdatomic.h>\n" + EMPTY, HEADER, ""),
    "pthread.h": (CONCURRENT, "#  include <pthread.h>\n" + EMPTY, HEADER, ""),
    "semaphore.h": (CONCURRENT, "#include <semaphore.h>\n" + EMPTY, HEADER, ""),
    "引用符の stdatomic.h": (CONCURRENT, '#include "stdatomic.h"\n' + EMPTY, HEADER, ""),
    "ヘッダーの pthread.h": (CONCURRENT, EMPTY, header("#include <pthread.h>\n"), ""),
    "_Atomic": (CONCURRENT, "static _Atomic int X;\n" + body("X = 1;"), HEADER, ""),
    "_Thread_local": (CONCURRENT, "static _Thread_local int X;\n" + body("X = 1;"), HEADER, ""),
    "__thread": (CONCURRENT, "static __thread int X;\n" + body("X = 1;"), HEADER, ""),
    "__atomic_store_n": (
        CONCURRENT,
        "static int X;\n" + body("__atomic_store_n(&X, 1, __ATOMIC_SEQ_CST);"),
        HEADER,
        "",
    ),
    "外から呼ばれない関数": (STATIC_FUNCTION, EMPTY, HEADER, ""),
    "libFuzzer の入口に似た名前の関数": (
        STATIC_FUNCTION,
        function("LLVMFuzzerOther", "(void)0;"),
        HEADER,
        "",
    ),
    "同じファイルだけで呼ぶ関数": (STATIC_FUNCTION, function("P", "(void)0;") + body("P();"), HEADER, ""),
    "元の関数をだれも呼ばない --wrap": (STATIC_FUNCTION, function("__wrap_P", "(void)0;"), HEADER, ""),
    "外から使われない変数": (STATIC_VARIABLE, "uint8_t Count;\n" + body("Count = a;"), HEADER, ""),
    "独自の型の変数": (STATIC_VARIABLE, "Item Current;\n" + body("Current.x = a;"), HEADER, ""),
    "ヘッダーに関数の実体": (IN_HEADER, EMPTY, header("static inline void H(void)\n{\n(void)0;\n}\n"), ""),
    "ヘッダーに変数の実体": (IN_HEADER, EMPTY, header("uint8_t X;\n"), ""),
    "守りがない": (GUARD, EMPTY, NO_GUARD, ""),
    "守りの名前が食い違う": (GUARD, EMPTY, WRONG_GUARD, ""),
    "// のコメント": (COMMENT, "// x\n" + EMPTY, HEADER, ""),
    "行の途中の //": (COMMENT, body("(void)Get(); // x"), HEADER, ""),
    "ヘッダーの //": (COMMENT, EMPTY, header("// x\n"), ""),
    "自分を呼ぶ": (RECURSION, function("P", "P();"), HEADER, ""),
    "2つで呼び合う": (
        RECURSION,
        "void Q(void);\n" + function("P", "Q();") + function("Q", "P();"),
        HEADER,
        "",
    ),
    "ファイルをまたいで呼び合う": (
        RECURSION,
        "void Q(void);\n" + function("P", "Q();"),
        HEADER,
        "void P(void);\n" + function("Q", "P();"),
    ),
    # body は、中身のほかに3行ある
    "41行の関数": (LONG_FUNCTION, body("\n".join(["(void)Get();"] * 38)), HEADER, ""),
    "bool を返す41行の関数": (
        LONG_FUNCTION,
        "#include <stdbool.h>\nbool P(void);\nbool P(void)\n{\n"
        + "(void)Get();\n" * 37
        + "return true;\n}\n",
        HEADER,
        "",
    ),
    "ファイルの変数と引数が、大文字と小文字だけ違う": (
        CONFUSING,
        "static uint8_t Speed;\nvoid P(uint8_t speed);\nvoid P(uint8_t speed)\n{\nSpeed = speed;\n}\n"
        + EMPTY,
        HEADER,
        "",
    ),
    "型と変数が、大文字と小文字だけ違う": (
        CONFUSING,
        "typedef uint8_t Job;\n" + body("Job job;\njob = a;\n(void)job;"),
        HEADER,
        "",
    ),
    "列挙型と変数が、大文字と小文字だけ違う": (
        CONFUSING,
        "enum Mode\n{\nMODE_A = 0\n};\n" + body("uint8_t mode;\nmode = a;\n(void)mode;"),
        HEADER,
        "",
    ),
    "関数と変数が、大文字と小文字だけ違う": (
        CONFUSING,
        "static void Sync(void);\nstatic void Sync(void)\n{\n(void)Get();\n}\n"
        + body("uint8_t sync;\nsync = a;\n(void)sync;\nSync();"),
        HEADER,
        "",
    ),
    "構造体の欄と変数が、大文字と小文字だけ違う": (
        CONFUSING,
        "typedef struct\n{\nuint32_t count;\n} Box;\nstatic uint8_t Count;\n" + body("Count = a;"),
        HEADER,
        "",
    ),
    # check が #include を1行足し、EMPTY は4行
    "501行のファイル": (LONG_FILE, EMPTY + "/* x */\n" * 496, HEADER, ""),
}
GOOD = {
    "コメントと文字列の中の _Atomic": (
        CONCURRENT,
        "/* _Atomic <pthread.h> */\n" + body('static const char *p;\np = "_Thread_local";\n(void)p;'),
        HEADER,
        "",
    ),
    "名前の一部が atomic": (CONCURRENT, "static int My_atomic_x;\n" + body("My_atomic_x = 1;"), HEADER, ""),
    "ほかのファイルから呼ばれる関数": (
        " P：" + STATIC_FUNCTION,
        function("P", "(void)0;"),
        HEADER,
        "void P(void);\n" + body("P();"),
    ),
    "static の関数": (STATIC_FUNCTION, STATIC + body("P();"), HEADER, MAIN),
    # 外の部品のヘッダーが宣言した関数は、static にすると、宣言と食い違ってコンパイルできない
    "システムの関数を差し替える": (
        STATIC_FUNCTION,
        "#include <unistd.h>\nint fsync(int fd)\n{\nreturn fd;\n}\n",
        HEADER,
        "",
    ),
    "リンカーの --wrap で差し替える関数": (
        " __wrap_P：" + STATIC_FUNCTION,
        function("__wrap_P", "(void)0;"),
        HEADER,
        "void P(void);\n" + body("P();"),
    ),
    "main": (STATIC_FUNCTION, "int main(void)\n{\nreturn 0;\n}\n", HEADER, ""),
    # 名前・引数・戻り値の形を、libFuzzer が決めている
    "libFuzzer の入口の static": (STATIC_FUNCTION, FUZZER_ENTRY, HEADER, ""),
    "libFuzzer の入口の int": ("符号のある整数を使っている", FUZZER_ENTRY, HEADER, ""),
    "ほかのファイルが使う変数": (
        STATIC_VARIABLE,
        "uint8_t Count;\n" + EMPTY,
        header("extern uint8_t Count;\n"),
        function("Q", "Count = 1U;"),
    ),
    "static の変数": (STATIC_VARIABLE, "static uint8_t Count;\n" + body("Count = a;"), HEADER, ""),
    "関数の中の変数": (STATIC_VARIABLE, body("uint8_t x;\nx = a;\n(void)x;"), HEADER, ""),
    "ヘッダーに宣言だけ": (IN_HEADER, EMPTY, header("extern const uint8_t X;\n"), ""),
    "守りがある": (GUARD, EMPTY, HEADER, ""),
    "文字列の中の //": (COMMENT, body('static const char *p;\np = "http://x";\n(void)p;'), HEADER, ""),
    "コメントの中の //": (COMMENT, "/* http://x */\n" + EMPTY, HEADER, ""),
    "順に呼ぶだけ": (RECURSION, function("Q", "(void)0;") + function("P", "Q();"), HEADER, ""),
    "40行の関数": (LONG_FUNCTION, body("\n".join(["(void)Get();"] * 37)), HEADER, ""),
    # bool はシステムのマクロなので、関数の始まりの場所が、システムのヘッダーになる
    "bool を返す短い関数": (
        LONG_FUNCTION,
        "#include <stdbool.h>\n" + "/* x */\n" * 60 + "bool P(void);\nbool P(void)\n{\nreturn true;\n}\n",
        HEADER,
        "",
    ),
    "500行のファイル": (LONG_FILE, EMPTY + "/* x */\n" * 495, HEADER, ""),
    # 外の名前は選べない。自分の関数が、中で外の関数を呼ぶ形は残る
    "外の部品の型と変数": (
        CONFUSING,
        "#include <stdio.h>\n" + body("static FILE *file;\n(void)file;"),
        HEADER,
        "",
    ),
    "同じ名前の引数": (
        CONFUSING,
        "static void P(uint8_t speed);\nstatic void P(uint8_t speed)\n{\n(void)speed;\n}\n" + body("P(a);"),
        HEADER,
        "",
    ),
}


@pytest.mark.only_in_image
@pytest.mark.parametrize("sample", BROKEN.values(), ids=BROKEN.keys())
def test_broken_file(tmp_path: Path, capsys: pytest.CaptureFixture[str], sample: tuple[str, ...]) -> None:
    assert_found(tmp_path, capsys, *sample)


@pytest.mark.only_in_image
@pytest.mark.parametrize("sample", GOOD.values(), ids=GOOD.keys())
def test_good_file(tmp_path: Path, capsys: pytest.CaptureFixture[str], sample: tuple[str, ...]) -> None:
    assert_quiet(tmp_path, capsys, *sample)


def check_together(files: dict[str, str], capsys: pytest.CaptureFixture[str]) -> str:
    """製品とテストのファイルを、本物と同じ場所の名前で並べて調べる。"""
    for name, text in files.items():
        Path(name).parent.mkdir(parents=True, exist_ok=True)
        Path(name).write_text(text, encoding="utf-8")
    Path("rules.yaml").write_text("{}", encoding="utf-8")
    c_rules.main(["--config=rules.yaml", *files])
    return capsys.readouterr().out


@pytest.mark.only_in_image
@pytest.mark.parametrize(
    ("maker", "user", "is_found"),
    [
        ("bsw/part.c", "tests/unit/test_part.c", True),
        ("bsw/part.c", "bsw/other.c", False),
        ("tests/unit/bench.c", "tests/unit/test_part.c", False),
    ],
    ids=["製品の関数を、テストだけが使う", "製品の関数を、製品が使う", "テストの部品を、テストが使う"],
)
def test_use_by_a_test_does_not_hide_a_missing_static(
    tmp_path: Path,
    capsys: pytest.CaptureFixture[str],
    monkeypatch: pytest.MonkeyPatch,
    maker: str,
    user: str,
    is_found: bool,
) -> None:
    """テストからも呼ぶようになると、製品の中だけで使う関数の static の付け忘れに気づけなくなるのを防ぐ"""
    monkeypatch.chdir(tmp_path)
    files = {maker: function("P", "(void)0;"), user: "void P(void);\n" + function("Q", "P();")}
    assert (f" P：{STATIC_FUNCTION}" in check_together(files, capsys)) == is_found


SEND = "void Send(void);\n"
RECEIVE = "void Receive(void);\n"
# 名前 → （製品とテストのファイル、自分を呼んでいるとみなすか）
LOOPS = {
    "代役だけが、製品の関数を呼び返す": (
        {
            "bsw/a.c": SEND + function("Receive", "Send();"),
            "bsw/b.c": function("Send", "(void)0;"),
            "tests/unit/fake.c": RECEIVE + function("Send", "Receive();"),
        },
        False,
    ),
    "製品の関数どうしが、代役のある所で回る": (
        {
            "bsw/a.c": SEND + function("Receive", "Send();"),
            "bsw/b.c": RECEIVE + function("Send", "Receive();"),
            "tests/unit/fake.c": function("Send", "(void)0;"),
        },
        True,
    ),
    "テストの C どうしで回る": (
        {
            "tests/unit/a.c": SEND + function("Receive", "Send();"),
            "tests/unit/b.c": RECEIVE + function("Send", "Receive();"),
        },
        True,
    ),
}


@pytest.mark.only_in_image
@pytest.mark.parametrize("name", LOOPS)
def test_fake_is_not_mixed_with_the_product(
    name: str, tmp_path: Path, capsys: pytest.CaptureFixture[str], monkeypatch: pytest.MonkeyPatch
) -> None:
    """同じ名前の代役と製品の関数を1つに数えると、回っていない呼び出しが、回って見える"""
    monkeypatch.chdir(tmp_path)
    files, is_loop = LOOPS[name]
    assert (RECURSION in check_together(files, capsys)) == is_loop


@pytest.mark.only_in_image
def test_reading_at_once_gives_the_same_answer(
    tmp_path: Path, capsys: pytest.CaptureFixture[str], monkeypatch: pytest.MonkeyPatch
) -> None:
    """ファイルを別々のプロセスで同時に読んでも、ファイルどうしの関係と、並べる順が変わらない。"""
    monkeypatch.chdir(tmp_path)
    count = c_rules.FEW_FILES + 2
    files = {
        f"bsw/part{i}.c": f"void P{(i + 1) % count}(void);\n" + function(f"P{i}", f"P{(i + 1) % count}();")
        for i in range(count)
    }
    files["bsw/alone.c"] = function("Alone", "(void)0;")
    expected = check_together(files, capsys)
    assert f" Alone：{STATIC_FUNCTION}" in expected
    assert expected.count(RECURSION) == count  # 輪になって呼ぶ。全部のファイルを合わせないと分からない
    for jobs in ("1", "3"):
        c_rules.main(["--config=rules.yaml", f"--jobs={jobs}", *files])
        assert capsys.readouterr().out == expected
