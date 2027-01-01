"""tools/static.sh：誤りを入れた C を、全体の検査と同じ指定で渡すと落ちる。外すと決めた指摘では落ちない。"""

import json
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[2]
pytestmark = pytest.mark.only_in_image

WIDENING = (
    "#include <stdint.h>\nuint64_t F(uint32_t a, uint32_t b);\n"
    "uint64_t F(uint32_t a, uint32_t b)\n{\n    return a * b;\n}\n"
)
NULL_READ = "int F(int a);\nint F(int a)\n{\n    int *p = 0;\n    return (a == 1) ? *p : 0;\n}\n"
COPY = (
    "#include <string.h>\nvoid F(char *to, const char *from);\n"
    "void F(char *to, const char *from)\n{\n    (void)strcpy(to, from);\n}\n"
)
LOST_ERROR = (
    "#include <stdlib.h>\nint F(const char *text);\nint F(const char *text)\n{\n    return atoi(text);\n}\n"
)
GOOD = (
    "#include <stdint.h>\n#include <string.h>\n"
    "void F(uint8_t *to, const uint8_t *from, uint32_t a, uint32_t b);\n"
    "void F(uint8_t *to, const uint8_t *from, uint32_t a, uint32_t b)\n{\n"
    "    if (a < b)\n    {\n        (void)memcpy(to, from, a);\n    }\n}\n"
)
OTHER_NAME = "int F(int speed);\nint F(int door)\n{\n    return door;\n}\n"
TIDY = {
    "宣言と本体で、引数の名前が違う": (OTHER_NAME, "readability-inconsistent-declaration-parameter-name"),
    "掛け算のあとで広げる（bugprone）": (WIDENING, "bugprone-implicit-widening-of-multiplication-result"),
    "NULL の先を読む（clang-analyzer）": (NULL_READ, "clang-analyzer-core.NullDereference"),
    "長さを見ない写し（clang-analyzer）": (COPY, "clang-analyzer-security.insecureAPI.strcpy"),
    "失敗に気づけない変換（cert）": (LOST_ERROR, "cert-err34-c"),
}
LOST_VALUE = "int G(void);\nint F(void);\nint F(void)\n{\n    int a = G();\n    a = G();\n    return a;\n}\n"
FAR = (
    "int G(void);\nint F(int b);\nint F(int b)\n{\n    int a;\n    int c = 0;\n    if (b > 0)\n    {\n"
    "        a = G();\n        c = a + b;\n    }\n    return c;\n}\n"
)


# 自分のヘッダーだけにある誤り。.c の外の指摘は、見る指定がないと、知らせずに合格する
USES_HEADER = '#include "part.h"\nint F(void);\nint F(void)\n{\n    return LIMIT(1);\n}\n'
BAD_HEADERS = {
    "予約済みの名前": ("#define _PART_MAX (4)\n#define LIMIT(a) (a)\n", "cert-dcl37-c"),
    "引数にかっこのないマクロ": ("#define LIMIT(a) (a * 2)\n", "bugprone-macro-parentheses"),
}


def check(tmp_path: Path, mode: str, source: str) -> tuple[int, str]:
    file = tmp_path / "part.c"
    file.write_text(source, encoding="utf-8")
    command = {"directory": str(tmp_path), "file": str(file), "command": f"gcc -std=c11 -c {file}"}
    (tmp_path / "compile_commands.json").write_text(json.dumps([command]), encoding="utf-8")
    given = [str(tmp_path)] if mode == "tidy" else []
    run = subprocess.run(
        ["sh", "tools/static.sh", mode, *given, str(file)],
        cwd=ROOT,
        capture_output=True,
        text=True,
        check=False,
    )
    return run.returncode, run.stdout + run.stderr


@pytest.mark.parametrize("name", TIDY)
def test_clang_tidy_stops_on_each_kind(tmp_path: Path, name: str) -> None:
    source, rule = TIDY[name]
    code, shown = check(tmp_path, "tidy", source)
    assert code != 0
    assert rule in shown


@pytest.mark.parametrize("name", BAD_HEADERS)
def test_clang_tidy_stops_on_our_header(tmp_path: Path, name: str) -> None:
    header, rule = BAD_HEADERS[name]
    (tmp_path / "part.h").write_text(header, encoding="utf-8")
    code, shown = check(tmp_path, "tidy", USES_HEADER)
    assert code != 0
    assert rule in shown


def test_clang_tidy_passes_what_we_decided_to_allow(tmp_path: Path) -> None:
    """memcpy と、同じ型の引数が並ぶ関数。"""
    code, shown = check(tmp_path, "tidy", GOOD)
    assert code == 0, shown


def test_style_stops_on_a_value_nobody_reads(tmp_path: Path) -> None:
    code, shown = check(tmp_path, "style", LOST_VALUE)
    assert code != 0
    assert "redundantInitialization" in shown or "redundantAssignment" in shown


def test_style_passes_variables_declared_at_the_top(tmp_path: Path) -> None:
    code, shown = check(tmp_path, "style", FAR)
    assert code == 0, shown


def test_all_product_code_is_checked() -> None:
    script = (ROOT / "tools/static.sh").read_text(encoding="utf-8")
    # FreeRTOS の版だけは、ふだんのビルドの指定では読めないので、別に見る
    assert "find bsw ecu_a ecu_b -name '*.c' ! -path 'bsw/os_freertos/*'" in script
    text = (ROOT / "tools/check.sh").read_text(encoding="utf-8")
    assert 'run clang-tidy sh tools/static.sh tidy "$CMAKE_DIR"\n' in text
    assert (
        'run clang-tidy-freertos sh tools/static.sh tidy "$RTOS_DIR" bsw/os_freertos/OsFreeRtos.c\n' in text
    )
    assert "run cppcheck-style sh tools/static.sh style\n" in text
