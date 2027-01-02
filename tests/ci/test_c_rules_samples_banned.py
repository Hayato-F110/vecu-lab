"""使わない言葉（config/c_banned.yaml）を、C の書き方の検査が断ることを確かめる。

期待する言葉の表は、設定とは別に、ここにも持つ。設定から1つ消えても落ちるようにするため。
"""

from pathlib import Path

import c_rules
import c_rules_banned
import pytest
import yaml
from test_c_rules_samples import HEADER, assert_found, assert_quiet, body

BANNED = c_rules_banned.BANNED

# 関数 → 宣言（標準のヘッダーと同じ形）
FUNCTIONS = {
    "gets": "char *gets(char *s);",
    "sprintf": "int sprintf(char *s, const char *f, ...);",
    "vsprintf": "",
    "strcpy": "char *strcpy(char *to, const char *from);",
    "strcat": "char *strcat(char *to, const char *from);",
    "strncpy": "char *strncpy(char *to, const char *from, size_t n);",
    "strncat": "char *strncat(char *to, const char *from, size_t n);",
    "strtok": "char *strtok(char *s, const char *by);",
    "atoi": "",
    "atol": "",
    "atoll": "",
    "atof": "",
    "rand": "",
    "srand": "",
    "random": "",
    "srandom": "",
    "system": "",
    "popen": "",
    "vfork": "",
    "abort": "",
    "exit": "",
    "_Exit": "",
    "quick_exit": "",
    "atexit": "",
    "at_quick_exit": "",
    "asctime": "",
    "ctime": "",
    "gmtime": "",
    "localtime": "",
    "qsort": "",
    "bsearch": "",
    "signal": "",
    "tmpnam": "",
    "tmpfile": "",
    "mktemp": "",
}
WORDS = {
    "union": "typedef union\n{\nuint8_t x;\n} Both;\n",
    "restrict": "typedef const uint8_t *restrict Place;\n",
    "register": body("register uint8_t x;\nx = a;\n(void)x;"),
    "float": "typedef float Real;\n",
    "double": "typedef double Real;\n",
    "_Float16": "typedef _Float16 Real;\n",
    "_Complex": "typedef _Complex int Real;\n",
    "_Generic": body("(void)_Generic(a, uint8_t: 2, default: 1);"),
    "_Noreturn": "_Noreturn void P(void);\n",
    "_Alignas": "typedef struct\n{\n_Alignas(8) uint8_t x;\n} Wide;\n",
    "asm": body('__asm__("nop");'),
    "UINT8_C": body("(void)UINT8_C(1);"),
    "INT32_C": body("(void)INT32_C(1);"),
    "UINTMAX_C": body("(void)UINTMAX_C(1);"),
}
HEADERS = [
    *("setjmp.h", "fenv.h", "tgmath.h", "math.h", "complex.h", "wchar.h", "wctype.h", "locale.h"),
    *("threads.h", "stdnoreturn.h", "stdalign.h"),
]


def calls(name: str) -> str:
    """名前を渡すだけの見本。引数の形が違っても、読めるようにするため。"""
    declared = FUNCTIONS[name] or f"void {name}(void);"
    use = "typedef void (*Call)(void);\nstatic void Give(Call call);\nstatic void Give(Call call)\n"
    return f"{declared}\n{use}{{\n(void)call;\n}}\n" + body(f"Give((Call)&{name});")


# stdlib.h を読むと、本物の宣言と形がぶつかる
PLAIN = HEADER.replace("#include <stdlib.h>\n", "")


@pytest.mark.only_in_image
@pytest.mark.parametrize("name", FUNCTIONS)
def test_banned_function(tmp_path: Path, capsys: pytest.CaptureFixture[str], name: str) -> None:
    assert_found(tmp_path, capsys, f"{BANNED}（{name}）", calls(name), PLAIN)


@pytest.mark.only_in_image
@pytest.mark.parametrize("word", WORDS)
def test_banned_word(tmp_path: Path, capsys: pytest.CaptureFixture[str], word: str) -> None:
    assert_found(tmp_path, capsys, f"{BANNED}（", WORDS[word])


@pytest.mark.only_in_image
@pytest.mark.parametrize("name", HEADERS)
def test_banned_header(tmp_path: Path, capsys: pytest.CaptureFixture[str], name: str) -> None:
    assert_found(tmp_path, capsys, f"{BANNED}（{name}）", f"#include <{name}>\n" + body("(void)Get();"))


# float・double と書かない小数
FRACTIONS = {
    "計算の中": body("static uint32_t x;\nx = (uint32_t)(a * 0.5);"),
    "型を変えるだけ": body("static uint32_t x;\nx = (uint32_t)2.5F;"),
    "16 ビットの小数": body("static uint32_t x;\nx = (uint32_t)2.5f16;"),
    "128 ビットの小数": body("static uint32_t x;\nx = (uint32_t)2.5q;"),
    "マクロの中": "#define HALF (0.5)\n" + body("static uint32_t x;\nx = (uint32_t)(a * HALF);"),
    "関数の外": "static const uint8_t X[] = {(uint8_t)2.5};\n" + body("(void)X[a];"),
}


@pytest.mark.only_in_image
@pytest.mark.parametrize("sample", FRACTIONS.values(), ids=FRACTIONS.keys())
def test_fraction_without_the_word(tmp_path: Path, capsys: pytest.CaptureFixture[str], sample: str) -> None:
    assert_found(tmp_path, capsys, f"{BANNED}（小数の値）", sample)


GOOD = {
    "コメントの中": "/* strcpy(a, b); float */\n" + body("(void)Get();"),
    "文字列の中": body('static const char *p;\np = "float union gets(x)";\n(void)p;'),
    "名前の一部": "static uint8_t float_count;\n" + body("float_count = a;"),
    "同じ名前の変数": body("uint8_t signal;\nsignal = a;\n(void)signal;"),
    "書式を渡して長さも渡す": "#include <stdio.h>\n" + body('static char t[4];\n(void)snprintf(t, 4U, "x");'),
}


@pytest.mark.only_in_image
@pytest.mark.parametrize("sample", GOOD.values(), ids=GOOD.keys())
def test_other_use_is_quiet(tmp_path: Path, capsys: pytest.CaptureFixture[str], sample: str) -> None:
    assert_quiet(tmp_path, capsys, BANNED, sample)


def test_fractions_are_refused_everywhere() -> None:
    """小数を使ってよいファイルはない（オーナーの決定）。製品の C も、テストの C も、測る道具の C も同じ。"""
    rows = yaml.safe_load((c_rules.ROOT / "config/c_banned.yaml").read_text(encoding="utf-8"))["groups"]
    (row,) = [row for row in rows if "double" in row.get("words", [])]
    # -pedantic を付けないと、コンパイラーが警告なしで受け付ける、ほかの名前の小数の型も断る
    sizes = {f"_Float{size}" for size in (16, 32, 64, 128)} | {
        "_Float32x",
        "_Float64x",
        "__float128",
        "__fp16",
        "__bf16",
    }
    decimals = {f"_Decimal{size}" for size in (32, 64, 128)}
    assert {"float", "double", "_Complex"} | sizes | decimals <= set(row["words"])
    assert not {"allowed", "tests_may_use"} & set(row)


SAMPLE = """groups:
  - reason: 見本
    functions: [Stop]
    words: [float, double]
    allowed:
      bsw/a.c: 使う理由
  - reason: 見本2
    words: [union]
    tests_may_use: 使う理由
"""
CALL = "void Stop(void);\n" + body("Stop();")
FRACTION = "void P(void);\nvoid P(void)\n{\n(void)0.5;\n}\n"
# 名前 → （ファイルと中身、出るはずの文の一部。空なら、何も出ない）
ALLOWANCES = {
    "許したファイル": ({"bsw/a.c": CALL}, ""),
    "許していないファイル": ({"bsw/a.c": CALL, "bsw/b.c": CALL}, f"bsw/b.c:5 F：{BANNED}（Stop）"),
    "使わなくなった許可": ({"bsw/a.c": body("(void)Get();")}, "許可に当てはまる所がない（消す）：bsw/a.c"),
    "見ていないファイルの許可": ({"bsw/b.c": body("(void)Get();")}, ""),
    "テストだけに許した言葉を、テストが使う": ({"tests/a.c": WORDS["union"]}, ""),
    "許したファイルの小数": ({"bsw/a.c": CALL + FRACTION}, ""),
    "許していないファイルの小数": ({"bsw/a.c": CALL, "bsw/b.c": FRACTION}, f"{BANNED}（小数の値）"),
    "テストだけに許した言葉を、製品が使う": ({"bsw/b.c": WORDS["union"]}, f"{BANNED}（union）"),
}


@pytest.mark.only_in_image
@pytest.mark.parametrize("name", ALLOWANCES)
def test_allowance(
    name: str, tmp_path: Path, capsys: pytest.CaptureFixture[str], monkeypatch: pytest.MonkeyPatch
) -> None:
    files, message = ALLOWANCES[name]
    monkeypatch.chdir(tmp_path)
    monkeypatch.setattr(c_rules, "ROOT", tmp_path)
    Path("part.h").write_text(HEADER, encoding="utf-8")
    for file, text in files.items():
        Path(file).parent.mkdir(exist_ok=True)
        Path(file).write_text('#include "part.h"\n' + text, encoding="utf-8")
    Path("rules.yaml").write_text("{}", encoding="utf-8")
    Path("banned.yaml").write_text(SAMPLE, encoding="utf-8")
    c_rules.main(["--config=rules.yaml", "--banned=banned.yaml", "-I.", *files])
    output = capsys.readouterr().out
    assert "読めない" not in output
    if message:
        assert message in output
    else:
        assert BANNED not in output
        assert "許可" not in output


@pytest.mark.parametrize("line", ["    allowed:\n      bsw/a.c: ''", "    tests_may_use: ''"])
def test_allowance_without_a_reason_is_refused(tmp_path: Path, line: str) -> None:
    file = tmp_path / "banned.yaml"
    file.write_text(f"groups:\n  - reason: 見本\n    words: [float]\n{line}\n", encoding="utf-8")
    with pytest.raises(ValueError, match="理由"):
        c_rules_banned.Banned(file)
