"""C の書き方の検査（tools/c_rules.py）が、決まりを破ったコードを見つけ、守ったコードを通すことを確かめる。

小さな C を作って検査に渡す。clang が要るので、開発用のイメージの中で流す。
"""

import re
from collections.abc import Callable
from pathlib import Path

import c_rules
import c_rules_files
import pytest

ROOT = Path(__file__).resolve().parents[2]

Run = Callable[..., tuple[int, str]]


@pytest.fixture
def run(tmp_path: Path, capsys: pytest.CaptureFixture[str], monkeypatch: pytest.MonkeyPatch) -> Run:
    # ここの見本は、関数の形の決まり5つを見る。ほかの決まりは test_c_rules_samples*.py で見る
    monkeypatch.setattr(c_rules.Checker, "check_values", lambda *_: None)

    def call(source: str, *, header: str = "", system: str = "", config: str = "{}") -> tuple[int, str]:
        (tmp_path / "src").mkdir()
        (tmp_path / "sys").mkdir()
        (tmp_path / "src/part.h").write_text(header, encoding="utf-8")
        (tmp_path / "sys/outside.h").write_text(system, encoding="utf-8")
        (tmp_path / "src/part.c").write_text(source, encoding="utf-8")
        (tmp_path / "rules.yaml").write_text(config, encoding="utf-8")
        code = c_rules.main(
            [
                f"--config={tmp_path / 'rules.yaml'}",
                f"-I{tmp_path / 'src'}",
                f"--outside={tmp_path / 'sys'}",
                str(tmp_path / "src/part.c"),
            ]
        )
        return code, capsys.readouterr().out

    return call


ELSE = c_rules.ELSE
RETURN = c_rules.RETURN
PARAMS = c_rules.PARAMS
NEST = c_rules.NEST
BRANCH = c_rules.BRANCH

ONE_IF = """int f(int a)
{
    if (a > 0)
    {
        a = 1;
    }
%s    return a;
}
"""
FOUR = """int f(int a, int b, int c, int d)
{
    return a + b + c + d;
}
"""
# 名前 → （コード、決まり、行）
BROKEN = {
    "else なし": (ONE_IF % "", ELSE, 3),
    "空の else": (ONE_IF % "    else\n    {\n    }\n", ELSE, 3),
    "セミコロンだけの else": (ONE_IF % "    else\n        ;\n", ELSE, 3),
    "空のコメントだけの else": (ONE_IF % "    else\n    {\n        /*  */\n    }\n", ELSE, 3),
    "else if の最後に else がない": (
        ONE_IF % "    else if (a < 0)\n    {\n        a = 2;\n    }\n",
        ELSE,
        7,
    ),
    "途中の return": (
        "int f(int a)\n{\n    if (a > 0)\n    {\n        return 1;\n    }\n"
        "    else\n    {\n        /* 続ける */\n    }\n    return a;\n}\n",
        RETURN,
        5,
    ),
    "最後の if の中の return": (
        "void f(int a)\n{\n    if (a > 0)\n    {\n        return;\n    }\n"
        "    else\n    {\n        /* 何もしない */\n    }\n}\n",
        RETURN,
        5,
    ),
    "引数4つ": (FOUR, PARAMS, 1),
}
broken = pytest.mark.parametrize(("source", "rule", "line"), BROKEN.values(), ids=BROKEN.keys())


@pytest.mark.only_in_image
@broken
def test_broken_rule_is_reported(run: Run, source: str, rule: str, line: int) -> None:
    code, output = run(source)
    assert code == 1
    assert f"part.c:{line} f：{rule}" in output


@pytest.mark.only_in_image
@broken
def test_function_after_include_is_checked(run: Run, source: str, rule: str, line: int) -> None:
    code, output = run('#include <outside.h>\n#include "part.h"\n' + source, header="int g(int a);\n")
    assert code == 1
    assert f"part.c:{line + 2} f：{rule}" in output


@pytest.mark.only_in_image
@broken
def test_function_in_own_header_is_checked(run: Run, source: str, rule: str, line: int) -> None:
    code, output = run(
        '#include "part.h"\nint g(void)\n{\n    return 0;\n}\n', header="static inline " + source
    )
    assert code == 1
    assert f"part.h:{line} f：{rule}" in output


@pytest.mark.only_in_image
@broken
def test_function_made_by_own_macro_is_checked(run: Run, source: str, rule: str, line: int) -> None:
    body = source.replace(" f(", " name##_f(").rstrip("\n").replace("\n", " \\\n")
    code, output = run(f"#define MAKE(name) {body}\nMAKE(x)\n")
    assert code == 1
    assert f"part.c:{line} x_f：{rule}" in output


def nested(depth: int) -> str:
    text = "a = 1;"
    for _ in range(depth):
        text = f"if (a > 0) {{ {text} }} else {{ /* 何もしない */ }}"
    return text


def function(body: str) -> str:
    return f"int f(int a)\n{{\n    {body}\n    return a;\n}}\n"


@pytest.mark.only_in_image
@pytest.mark.parametrize(("depth", "code"), [(3, 0), (4, 1)])
def test_if_depth_limit(run: Run, depth: int, code: int) -> None:
    result, output = run(function(nested(depth)))
    assert result == code, output
    assert (NEST in output) == bool(code)


@pytest.mark.only_in_image
def test_loop_between_ifs_does_not_reset_depth(run: Run) -> None:
    code, output = run(
        function(f"if (a > 5) {{ while (a > 9) {{ {nested(3)} }} }} else {{ /* 何もしない */ }}")
    )
    assert code == 1
    assert NEST in output


# 分かれ道を n 個作る書き方。&& と || は、if の1つと合わせて n 個
BRANCHES: dict[str, Callable[[int], str]] = {
    "&&": lambda n: "if (" + " && ".join(["(a > 0)"] * n) + ") { a = 1; } else { /* なし */ }",
    "||": lambda n: "if (" + " || ".join(["(a > 0)"] * n) + ") { a = 1; } else { /* なし */ }",
    "for": lambda n: "for (int i = 0; i < a; i++) { a--; }\n" * n,
    "while": lambda n: "while (a > 0) { a--; }\n" * n,
    "do": lambda n: "do { a--; } while (a > 0);\n" * n,
    "?:": lambda n: "a = (a > 0) ? 1 : 2;\n" * n,
    "case": lambda n: (
        "switch (a) {" + "".join(f"case {i}: a = 1; break;" for i in range(n)) + "default: break; }"
    ),
}


@pytest.mark.only_in_image
@pytest.mark.parametrize("make", BRANCHES.values(), ids=BRANCHES.keys())
@pytest.mark.parametrize(("count", "code"), [(9, 0), (10, 1)])
def test_branch_limit(run: Run, make: Callable[[int], str], count: int, code: int) -> None:
    # 複雑さは「分かれ道の数 + 1」。10 までは通す
    result, output = run(function(make(count)))
    assert result == code, output
    assert (BRANCH in output) == bool(code)


GOOD = """#include <outside.h>
int f(int a, int b, int c)
{
    if (a > 0)
    {
        a = b;
    }
    else if (a < 0)
    {
        a = c;
    }
    else
    {
        /* 0 はそのまま */
    }
    OUTSIDE(a);
    return a;
}
void g(int a)
{
    (void)a;
}
int h(int a);
"""


@pytest.mark.only_in_image
def test_good_code_passes(run: Run) -> None:
    code, output = run(GOOD, system="#define OUTSIDE(x) do { if (x) { x = 0; } } while (0)\n")
    assert code == 0, output
    assert "関数 2個" in output


@pytest.mark.only_in_image
def test_unreadable_c_fails(run: Run) -> None:
    code, output = run("int f(\n")
    assert code == 1
    assert "読めない" in output


@pytest.mark.only_in_image
def test_file_whose_functions_are_not_found_fails(run: Run) -> None:
    code, output = run("#ifdef NEVER\n" + FOUR + "#endif\nint unused;\n")
    assert code == 1
    assert "関数が1つも見つからない" in output


@pytest.mark.only_in_image
def test_file_with_only_data_passes(run: Run) -> None:
    code, output = run("/* f(x) { のような説明 */\nconst int Table[] = {1, 2};\n")
    assert code == 0, output


def test_no_file_fails() -> None:
    with pytest.raises(SystemExit) as stopped:
        c_rules.main([])
    assert stopped.value.code != 0


def exception(file: str = "part.c", function: str = "f", reason: str = "外の決まり") -> str:
    return f"exceptions:\n  - {{file: {file}, function: {function}, rule: {PARAMS}, reason: {reason}}}\n"


@pytest.mark.only_in_image
def test_exception_with_reason_passes(run: Run) -> None:
    code, output = run(FOUR, config=exception())
    assert code == 0, output


@pytest.mark.only_in_image
@pytest.mark.parametrize("reason", ["''", "'  '", "null"])
def test_exception_without_reason_fails(run: Run, reason: str) -> None:
    code, output = run(FOUR, config=exception(reason=reason))
    assert code == 1
    assert "理由がない" in output


@pytest.mark.only_in_image
@pytest.mark.parametrize("wrong", [{"file": "other.c"}, {"function": "g"}])
def test_exception_that_matches_nothing_fails(run: Run, wrong: dict[str, str]) -> None:
    code, output = run(FOUR, config=exception(**wrong))
    assert code == 1
    assert "当てはまる所がない" in output
    assert f"part.c:1 f：{PARAMS}" in output


@pytest.mark.only_in_image
def test_exception_does_not_hide_another_rule(run: Run) -> None:
    source = FOUR.replace("{\n", "{\n    if (a > 0)\n    {\n        b = 1;\n    }\n", 1)
    code, output = run(source, config=exception())
    assert code == 1
    assert f"part.c:3 f：{ELSE}" in output


@pytest.mark.only_in_image
@pytest.mark.parametrize(
    ("allowed", "code"),
    [
        ("{part.c: {引数が多い: 1}}", 0),
        ("{part.c: {引数が多い: 2}}", 1),  # 減ったら、表の数も減らす
        ("{part.c: {return が最後でない: 1}}", 1),  # 合計が同じでも、別の決まり
        ("{other.c: {引数が多い: 1}}", 1),  # 合計が同じでも、別のファイル
    ],
)
def test_known_violations_are_counted_per_file_and_rule(run: Run, allowed: str, code: int) -> None:
    result, output = run(FOUR, config=f"remaining: {allowed}\n")
    assert result == code, output


@pytest.mark.only_in_image
def test_function_that_returns_a_system_macro_type_is_checked(run: Run) -> None:
    """bool は、システムのヘッダーのマクロ。戻り値の型の場所で見分けると、関数ごと見落とす。"""
    source = (
        "#include <stdbool.h>\nbool f(int a, int b, int c, int d)\n{\n    return (a + b + c + d) > 0;\n}\n"
    )
    code, output = run(source)
    assert code == 1
    assert f"part.c:2 f：{PARAMS}" in output
    assert "part.c：関数 1個" in output


@pytest.mark.only_in_image
@pytest.mark.parametrize(("count", "code"), [(9, 0), (10, 1)])
def test_condition_that_starts_with_a_system_macro_is_counted(run: Run, count: int, code: int) -> None:
    condition = "true" + " && a" * count
    source = f"#include <stdbool.h>\nint f(bool a)\n{{\n    int r = ({condition}) + 0;\n    return r;\n}}\n"
    result, output = run(source)
    assert result == code, output
    assert (BRANCH in output) == bool(code)


@pytest.mark.only_in_image
def test_labels_with_the_same_body_are_one_branch(run: Run) -> None:
    """値が増えても、道は増えない。"""
    labels = "".join(f"case {i}: " for i in range(20))
    source = (
        f"int f(int a)\n{{\n    switch (a) {{ {labels} a = 1; break; default: break; }}\n    return a;\n}}\n"
    )
    code, output = run(source)
    assert code == 0, output


def test_limits_match_the_standard() -> None:
    """標準（03）に書いた上限と、検査の上限が同じ。片方だけ変えると落ちる。"""
    pages = ("03-coding.md", "03-c-rules.md")
    text = "".join((ROOT / "docs/standard" / page).read_text(encoding="utf-8") for page in pages)
    assert f"引数は{c_rules.MAX_PARAMS}つまで" in text
    assert f"いちばん外の `if` も数えて{c_rules.MAX_IF_DEPTH}段まで" in text
    assert (
        f"関数は{c_rules_files.MAX_FUNCTION_LINES}行、ファイルは{c_rules_files.MAX_FILE_LINES}行まで" in text
    )
    assert f"複雑さ（分かれ道の数＋1）は{c_rules.MAX_COMPLEXITY}まで" in text
    # Python の側（ruff の C901）も、同じ上限にする
    project = (ROOT / "pyproject.toml").read_text(encoding="utf-8")
    assert f"max-complexity = {c_rules.MAX_COMPLEXITY}\n" in project


def test_image_has_what_the_tests_look_for() -> None:
    """場所が違うと、イメージの中だけのテストが、黙って飛ばされる。clang の名前が違うと、検査が動かない。"""
    dockerfile = (ROOT / "docker/Dockerfile").read_text(encoding="utf-8")
    place = re.search(
        r'^ONLY_IN_IMAGE = "(.+)"$', (ROOT / "tests/conftest.py").read_text("utf-8"), re.MULTILINE
    )
    assert place and f"COPY --from=wolfssl {place[1]} {place[1]}\n" in dockerfile
    assert f" {c_rules.CLANG} " in dockerfile


def test_outside_folder_in_own_folder_is_outside(tmp_path: Path) -> None:
    # Simulink が生成したヘッダーは、自分の C のフォルダの中にある
    checker = c_rules.Checker([tmp_path / "model"], [tmp_path / "model/generated"])
    assert checker.is_own(str(tmp_path / "model/part.h"))
    assert not checker.is_own(str(tmp_path / "model/generated/part.h"))
