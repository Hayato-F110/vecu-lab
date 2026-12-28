"""残りを数える道具（tools/judge.py）が、線を超えたものを見つけ、超えていないものを数えないことを確かめる。"""

import subprocess
from pathlib import Path

import judge
import pytest

ROOT = Path(__file__).resolve().parents[2]

HEAD = "/* 説明 */\n"
COMBINATIONS = 58
# 見本の番号。このファイル自身が「番号が残っている」と数えられないよう、分けて書く
TRACE = "ABC" + "-12"
DAY = "11" + "/13"
LINES = "".join(f"a{i} = b{i} + c{i};\n" for i in range(60))


def found(name: str, text: str) -> list[int]:
    """見つかった観点の番号。"""
    return sorted({hit.point for hit in judge.inspect(name, text)})


@pytest.mark.parametrize(
    ("name", "text", "point"),
    [
        ("a.c", "int a;\n", 1),
        ("a.py", "import os\n", 1),
        ("a.m", "x = 1;\n", 1),
        ("a.c", HEAD + f"/* {TRACE}で直した */\n", 2),
        ("a.c", HEAD + f"/* {DAY}に直した */\n", 2),
        ("a.c", HEAD + LINES, 3),
        ("Rte.c.j2", "{# 何を作るひな形か #}\n" + "{% if a %}\n" * 41, 3),
        ("a.c", HEAD + "/* 1 */ a = b;\n" * 500, 4),
        ("a.c", HEAD + "void f(void)\n{\n" + "    a = b; /* 1 */\n" * 39 + "}\n", 4),
        ("a.py", '"""説明"""\ndef f():\n' + "    a = b  # 1\n" * 40, 4),
        ("a.mjs", "// 説明\nexport function f() {\n" + "  a = b; // 1\n" * 39 + "}\n", 4),
        ("a.md", "# 題\n`tools/ない.py`\n", 6),
        ("a.c", HEAD + "int a;\n(void)Send(a);\n", 11),
        ("a.c", HEAD + "int a;\n(void)memcpy_s(a, b);\n", 11),
        ("a.c", HEAD + "int a;\n(void)strncat_s(a, b);\n", 11),
        ("a.py", '"""説明"""\ntry:\n    f()\nexcept OSError:\n    pass\n', 11),
        ("a.py", '"""説明"""\ndef f():  # ' + "noqa: C901\n    g()\n", 7),
        ("a.c", HEAD + "if (a > 12U)\n", 16),
        ("a.py", '"""説明"""\nx = a > 12\n', 16),
        ("a.md", "# 題\n[x](ない.md)\n", 18),
    ],
)
def test_over_the_line_is_found(name: str, text: str, point: int) -> None:
    assert found(name, text) == [point]


@pytest.mark.parametrize(
    ("name", "text"),
    [
        ("a.c", HEAD + "/* SWR-012 再送を断る */\n"),
        # 資産・損害・脅威・攻撃の道筋の番号は、標準でたどれる
        ("a.md", "# 題\nAS-001・DS-001・TS-001・AP-001・RK-01\n"),
        # 分数と割合は、日付とみなさない
        ("a.c", HEAD + "/* 1/2 と 2/2 に分ける。分岐 38/38、条件 0/12 */\n"),
        ("a.c", HEAD + "\n".join([*LINES.splitlines()[:39], "/* 次 */", *LINES.splitlines()[:39]])),
        ("a.c", HEAD + "void f(void)\n{\n" + "    a = b; /* 1 */\n" * 38 + "}\n"),
        ("a.c", HEAD + "(void)Send(a); /* 送れなくても、次の周期でまた送る */\n"),
        ("a.c", HEAD + "/* 送れなくても、次の周期でまた送る */\n(void)Send(a);\n"),
        # 失敗を返さない関数は、捨てる理由がなくてよい
        ("a.c", HEAD + "int a;\n(void)memcpy(a, b, c);\n(void)memset(a, 0, c);\n"),
        ("a.c", HEAD + "int a;\n(void)memmove(a, b, c);\n(void)strncat(a, b, c);\n"),
        ("a.c", HEAD + "#define LIMIT (12U)\nif (a > 0U)\n"),
        ("a.py", '"""説明"""\ntry:\n    f()\nexcept OSError:\n    pass  # なくてもよい\n'),
        ("a.md", "# 題\n[x](https://example.com) `tools/judge.py`\n"),
    ],
)
def test_within_the_line_passes(name: str, text: str) -> None:
    assert found(name, text) == []


def test_same_ten_lines_in_two_files_are_found() -> None:
    text = HEAD + "".join(f"value{i} = other{i};\n" for i in range(10))
    assert {hit.point for hit in judge.repeats({"a.c": text, "b.c": text})} == {5}
    assert not judge.repeats({"a.c": text, "b.c": text.replace("value5", "value_five")})


def test_empty_else_is_not_a_repeat() -> None:
    """何もしない else は、必ず書く決まり。それだけで8行に届いた並びは、重なりに数えない。"""
    text = HEAD + "a = b;\n}\nelse\n{\n/* 何もしない */\n}\nc = d;\n}\nelse\n{\n/* 何もしない */\n}\n"
    assert not judge.repeats({"a.c": text, "b.c": text})
    busy = text.replace("/* 何もしない */", "e = f;")
    assert judge.repeats({"a.c": busy, "b.c": busy})


def test_long_repeat_is_counted_once() -> None:
    text = HEAD + "".join(f"value{i} = other{i};\n" for i in range(30))
    assert [(hit.file, hit.line) for hit in judge.repeats({"a.c": text, "b.c": text})] == [
        ("a.c", 2),
        ("b.c", 2),
    ]


@pytest.mark.parametrize(
    "name",
    ["private/a.txt", "local.txt", "docker/local", "tools/a.bin", "build/a.c", "tests/model/generated/a.c"],
)
def test_only_listed_places_and_kinds_are_opened(name: str) -> None:
    """公開しないものを、まちがって読まない。知らない場所・知らない種類は、名前だけで断る。"""
    assert not judge.is_target(name)


def test_no_tracked_file_is_missed() -> None:
    """Git にある、対象のファイルが、判定から抜けていない。"""
    done = subprocess.run(
        ["git", "ls-files", "-z"], cwd=ROOT, capture_output=True, text=True, encoding="utf-8"
    )
    if done.returncode != 0:
        pytest.skip("Git の記録がない所（イメージの中）では、比べられない")
    tracked = {
        name
        for name in done.stdout.split("\0")
        if name and not judge.OUTSIDE.match(name) and not judge.NOT_TEXT.search(name)
    }
    assert tracked - set(judge.targets()) == set()


def test_unfinished_c_rules_are_counted() -> None:
    """C の決まりの「まだ直していない数」が、そのまま ② の残りになる。"""
    remaining = judge.yaml.safe_load(judge.C_RULES.read_text(encoding="utf-8")).get("remaining") or {}
    assert len(judge.unfinished_c_rules()) == sum(
        count for rules in remaining.values() for count in rules.values()
    )


def test_every_file_belongs_to_one_pr() -> None:
    owners = {name: judge.owner(name) for name in judge.targets()}
    assert set(owners.values()) == set("①②③④")
    assert owners["tools/vecugen/model.py"] == "①"
    assert owners["bsw/secpdu/SecPdu.c"] == "②"
    assert owners["tests/fuzz/fuzz_rx.c"] == "③"
    assert owners["README.md"] == "④"


def test_all_combinations_are_planned() -> None:
    assert sum(len(set(points)) for points in judge.PLAN.values()) == COMBINATIONS


def test_comment_gap_is_not_counted_in_tests() -> None:
    assert found("tests/unit/a.c", HEAD + LINES) == []


def test_places_are_printed(capsys: pytest.CaptureFixture[str], monkeypatch: pytest.MonkeyPatch) -> None:
    monkeypatch.setattr(judge, "collect", lambda: {("②", 4): [judge.Hit("a.c", 7, 4, "関数が 41 行")]})
    assert judge.main(["②", "4"]) == 0
    assert capsys.readouterr().out == "a.c:7 関数が 41 行\n残り 1\n"
    assert judge.main([]) == 0
    assert "| ② | 4 長さ | 1 | 数える |" in capsys.readouterr().out


def test_wrong_combination_is_not_zero(capsys: pytest.CaptureFixture[str]) -> None:
    """書きまちがいを「残り 0」と読ませない。"""
    assert judge.main(["①", "12"]) == 1
    assert judge.main(["5", "4"]) == 1
    assert "58個の中にない" in capsys.readouterr().err


def test_rule_name_is_the_same_as_c_rules() -> None:
    """名前が変わると、複雑さの残りを、ほかの観点に数えてしまう。"""
    source = (ROOT / "tools/c_rules.py").read_text(encoding="utf-8")
    assert f'BRANCH = "{judge.COMPLEX_RULE}"\n' in source


@pytest.mark.parametrize(("text", "expected"), [("int a;\n", [1]), ("{# 何を作るひな形か #}\nint a;\n", [])])
def test_template_needs_its_own_introduction(text: str, expected: list[int]) -> None:
    assert found("a.c.j2", text) == expected


def test_introduction_of_generated_file_is_not_enough_for_template() -> None:
    assert found("a.c.j2", "/* 生成したファイル。手で直さない */\nint a;\n") == [1]


def filled_in(line: str) -> str:
    """見本の課題番号・日付・PR の番号を入れる。そのまま書くと、この見本が「残り」に数えられる。"""
    return line.replace("@KEY", "ABC" + "-8").replace("@DAY", "2020-01" + "-31").replace("@PR", "PR" + " #7")


@pytest.mark.parametrize(
    "line",
    [
        'test("止める（@KEY）", () => {});',
        'describe("@DAY に見つけた形", () => {',
        "test(`@KEY の形：${c}`, () => run(c));",
        "// @PR で直した",
        'run("a"); // @KEY のあと',
    ],
)
def test_history_in_words_of_hook_tests_is_found(line: str) -> None:
    assert list(judge.traces("tests/hooks/a.test.mjs", f"// 説明\n{filled_in(line)}\n"))


@pytest.mark.parametrize(
    "line",
    [
        'test("番号のない題を止める", () => run("@KEY", "@DAY"));',
        'assert.equal(blocks("@PR https://github.com/o/r/pull/42"), true);',
        'const BRANCH = "feature/@KEY-x";',
    ],
)
def test_values_given_to_hooks_are_not_history(line: str) -> None:
    assert not list(judge.traces("tests/hooks/a.test.mjs", filled_in(line)))
    # Hook の本体や、ほかの道具では、値も数える
    assert list(judge.traces(".claude/hooks/a.mjs", filled_in(line)))


def test_matlab_introduction_is_below_the_function_line() -> None:
    """MATLAB の help は、function の行のすぐ下のコメントを出す。"""
    assert judge.has_introduction("a.m", "function a(b)\n% 何をするか\nb = 1;\n")
    assert judge.has_introduction("a.m", "% 何をするか\nb = 1;\n")
    assert not judge.has_introduction("a.m", "function a(b)\nb = 1;\n% 何をするか\n")
    assert not judge.has_introduction("a.c", "function a(b)\n% 何をするか\n")
