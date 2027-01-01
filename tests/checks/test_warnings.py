"""ビルドの警告：足した指定の1つずつに、それだけに触れる C を渡すと、ビルドが落ちる。

指定は CMakeLists.txt と tools/warnings.sh から読む。そこから外すと、このテストが落ちる。
"""

import re
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[2]
pytestmark = pytest.mark.only_in_image


def cmake_flags() -> list[str]:
    """全部の C に付ける指定。gcc だけの分も含む。ビルドには gcc を使う。"""
    text = re.sub(r"#.*", "", (ROOT / "CMakeLists.txt").read_text(encoding="utf-8"))
    first = re.search(r"target_compile_options\(vecu_options INTERFACE\s([^)]*-Wall[^)]*)\)", text)
    gnu = r"if\(CMAKE_C_COMPILER_ID STREQUAL \"GNU\"\)\s+"
    only_gcc = re.search(gnu + r"target_compile_options\(vecu_options INTERFACE([^)]*)\)", text)
    assert first and only_gcc
    return first[1].split() + only_gcc[1].split()


def optimized_flags() -> list[str]:
    """最適化を付けた、警告だけのビルドの指定。"""
    text = (ROOT / "tools/warnings.sh").read_text(encoding="utf-8")
    found = re.search(r'-DCMAKE_C_FLAGS="([^"]*)"', text)
    assert found
    return found[1].split()


def build(tmp_path: Path, source: str, flags: list[str]) -> tuple[int, str]:
    """ECU と同じ C11 で、作るだけ。返すのは、終わりの番号と、表示。"""
    (tmp_path / "part.c").write_text(source, encoding="utf-8")
    run = subprocess.run(
        ["gcc", "-std=c11", *flags, "-c", "part.c", "-o", "part.o"],
        cwd=tmp_path,
        env={"PATH": "/usr/bin:/bin", "LC_ALL": "C"},
        capture_output=True,
        text=True,
        check=False,
    )
    return run.returncode, run.stderr


HEAD = "#include <stdint.h>\n"
BROKEN = {
    "-Warith-conversion": HEAD + "uint8_t F(uint8_t a);\nuint8_t F(uint8_t a)\n{\nreturn a + 1U;\n}\n",
    "-Wcast-align=strict": HEAD
    + "const uint32_t *F(const uint8_t *a);\nconst uint32_t *F(const uint8_t *a)\n{\n"
    + "return (const uint32_t *)a;\n}\n",
    "-Wcast-qual": HEAD
    + "uint8_t *F(const uint8_t *a);\nuint8_t *F(const uint8_t *a)\n{\nreturn (uint8_t *)a;\n}\n",
    "-Wwrite-strings": 'char *F(void);\nchar *F(void)\n{\nchar *a = "x";\nreturn a;\n}\n',
    "-Wvla": "int F(int n);\nint F(int n)\n{\nint t[n];\nt[0] = n;\nreturn t[0];\n}\n",
    "-Wold-style-definition": "int F(int a);\nint F(a)\nint a;\n{\nreturn a;\n}\n",
    "-Wpedantic": "int F(void);\nint F(void)\n{\nreturn 0b11;\n}\n",
}
# 指定と違う言葉で知らせるもの
STOPPED_BY = {
    "-Wwrite-strings": "discards 'const' qualifier",  # 文字列に const が付き、別の警告で止まる
    "-Wpedantic": "binary constants are a C23 feature",  # -pedantic-errors は、指定の名前を出さない
}
GOOD = HEAD + "uint8_t F(uint8_t a);\nuint8_t F(uint8_t a)\n{\nreturn (uint8_t)(a + 1U);\n}\n"
BIG_STACK = "void Use(unsigned char *t);\nvoid F(void);\nvoid F(void)\n{\nunsigned char t[600];\nUse(t);\n}\n"
# 最適化しないと、くり返しの中身をたどらず、気づかない誤り
PAST_END = (
    "static int T[4];\nint F(void);\nint F(void)\n{\nint i;\nint sum = 0;\n"
    "for (i = 0; i <= 4; i++)\n{\nT[i] = i;\nsum += T[i];\n}\nreturn sum;\n}\n"
)


@pytest.mark.parametrize("flag", BROKEN)
def test_each_warning_stops_the_build(tmp_path: Path, flag: str) -> None:
    code, shown = build(tmp_path, BROKEN[flag], cmake_flags())
    assert code != 0
    assert STOPPED_BY.get(flag, flag.split("=")[0].replace("-W", "-Werror=")) in shown


@pytest.mark.parametrize("flag", BROKEN)
def test_sample_breaks_only_that_warning(tmp_path: Path, flag: str) -> None:
    """その指定だけを外すと、通る。ほかの指定で落ちていたら、外れても気づけない。"""
    given = "-pedantic-errors" if flag == "-Wpedantic" else flag
    assert build(tmp_path, BROKEN[flag], [name for name in cmake_flags() if name != given]) == (0, "")


def test_good_code_is_built(tmp_path: Path) -> None:
    assert build(tmp_path, GOOD, cmake_flags() + optimized_flags()) == (0, "")


def test_big_stack_stops_the_optimized_build(tmp_path: Path) -> None:
    code, shown = build(tmp_path, BIG_STACK, cmake_flags() + optimized_flags())
    assert code != 0
    assert "-Werror=stack-usage" in shown


def test_optimized_build_finds_more(tmp_path: Path) -> None:
    assert build(tmp_path, PAST_END, cmake_flags())[0] == 0
    assert build(tmp_path, PAST_END, cmake_flags() + optimized_flags())[0] != 0


def test_optimized_build_covers_both_ecus_and_both_os() -> None:
    text = (ROOT / "tools/warnings.sh").read_text(encoding="utf-8")
    assert "for os in own freertos; do" in text
    assert "-DVECU_SANITIZE=OFF" in text
    assert "--target ecu_a ecu_b" in text
    assert "run warnings sh tools/warnings.sh" in (ROOT / "tools/check.sh").read_text(encoding="utf-8")
