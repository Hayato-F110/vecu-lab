"""コミットの前の速い検査（tools/quick.py）：変えたファイルに合う検査を選び、名前が check.sh にあること。"""

import contextlib
import io
import re
import shutil
import subprocess
from pathlib import Path

import c_rules
import c_rules_files
import c_rules_flow
import mutants
import pytest
import quick
import test_mutation_texts

ROOT = Path(__file__).resolve().parents[2]
SCRIPT = ROOT / "tools/check.sh"
WRONG_USE = 2  # 使い方の誤りの終了コード。1 は検査の NG
NAMES = set(re.findall(r"^run ([\w-]+) ", SCRIPT.read_text(encoding="utf-8"), re.MULTILINE))


@pytest.mark.parametrize(
    ("file", "expected"),
    [
        ("bsw/platform/CanIf.c", {"unit", "c-rules", "misra-ecu_a", "misra-scope", "clang-tidy", "model"}),
        ("bsw/include/Bsw_Cfg.h", {"unit", "generator", "generated-code"}),
        ("CMakeLists.txt", {"unit", "generator", "checks"}),
        (".clang-format", {"clang-format", "generated-code"}),
        ("tests/unit/test_os.c", {"unit", "c-rules"}),
        ("tests/model/csv_row.c", {"model", "c-rules"}),
        (
            "tools/vecugen/templates/Rte.c.j2",
            {"generator", "generated-code", "c-rules", "unit", "misra-ecu_a"},
        ),
        ("config/system.yaml", {"generator", "c-rules", "unit"}),
        ("tools/static.sh", {"clang-tidy", "clang-tidy-freertos", "ci-config"}),
        ("tools/c_rules_flow.py", {"ci-config", "c-rules", "ruff", "mypy"}),
        ("config/c_rules.yaml", {"ci-config", "c-rules"}),
        ("tests/gen/test_vecugen.py", {"generator", "generated-code", "ruff"}),
        ("tests/integration/test_attacks.py", {"integration", "ruff"}),
        ("tests/mutation/mutants.py", {"ci-config", "ruff"}),
        ("tests/ci/test_misra_scope.py", {"ci-config", "misra-scope"}),
        ("docs/backlog.md", {"docs"}),
        ("README.md", {"docs"}),
        ("docs/standard/03-coding.md", {"ci-config"}),
        ("docs/standard/03-c-rules.md", {"ci-config"}),
        ("docs/standard/04-config-and-generator.md", {"generator"}),
        ("CLAUDE.md", {"ci-config"}),
        (".claude/skills/story/SKILL.md", {"ci-config"}),
        (".claude/hooks/link-paths.mjs", {"hooks"}),
    ],
)
def test_checks_follow_the_kind_of_file(file: str, expected: set[str]) -> None:
    chosen, unknown = quick.select([file])
    assert unknown == []
    assert expected <= chosen
    assert quick.ALWAYS <= chosen


@pytest.mark.parametrize(("folder", "check"), [("gen", "generator"), ("checks", "checks")])
def test_files_read_by_python_tests_choose_them(folder: str, check: str) -> None:
    """Python のテストが読む C・ビルドの設定を変えたら、そのテストも選ぶ。"""
    source = "".join(path.read_text(encoding="utf-8") for path in (ROOT / "tests" / folder).glob("*.py"))
    places = [ROOT / name for name in re.findall(r'ROOT / "((?:bsw|CMakeLists|\.clang)[^"]*)"', source)]
    files = {file for place in places for file in (place.rglob("*.[ch]") if place.is_dir() else [place])}
    assert files
    names = {file.relative_to(ROOT).as_posix() for file in files}
    assert {name for name in names if check not in quick.select([name])[0]} == set()


def test_always_covers_the_file_records() -> None:
    """ファイルを足す・名前を変えると落ちるのは、種類によらず、見直しの記録（tests/docs）と、元の文。"""
    assert quick.ALWAYS == {"docs", "mutation-texts"}


def test_documents_do_not_wait_for_c() -> None:
    assert quick.select(["docs/backlog.md"])[0] == {"docs", "mutation-texts"}


def test_long_checks_are_left_to_the_whole_run() -> None:
    """C を変えても、結合・ファジング・本当の時計のテストは選ばない。5分に収まらないため。"""
    chosen, _ = quick.select(["bsw/platform/CanIf.c", "config/system.yaml", "tools/c_rules.py"])
    assert not {"integration", "integration-realtime", "integration-freertos", "timing", "fuzz"} & chosen


@pytest.mark.parametrize(
    "file",
    [
        "docker/Dockerfile",
        "uv.lock",
        "pyproject.toml",
        "tools/fuzz.sh",
        "tests/rust/parse.rs",
        "new/part.xyz",
    ],
)
def test_unknown_kind_runs_everything(file: str) -> None:
    """ほかのファイルの種類が分かっていても、分からないものが1つあれば、名前を渡さずに全部を流す。"""
    chosen, unknown = quick.select(["docs/backlog.md", file])
    assert unknown == [file]
    commands = quick.commands(chosen, unknown)
    assert commands["check.sh"][-1] == "tools/check.sh"
    assert "hooks" in commands


def test_known_kind_passes_only_the_names() -> None:
    chosen, unknown = quick.select(["bsw/platform/CanIf.c"])
    command = quick.commands(chosen, unknown)["check.sh"]
    at = command.index("tools/check.sh")
    assert set(command[at + 1 :]) == chosen - quick.HOST.keys()


def test_every_name_is_in_the_script() -> None:
    chosen = set().union(quick.ALWAYS, *(checks for _, checks in quick.KINDS))
    assert chosen - quick.HOST.keys() <= NAMES


@pytest.mark.parametrize("folder", ["gen", "ci"])
def test_split_folders_run_every_file_once(folder: str) -> None:
    """時間のために名前を分けたフォルダでも、どのテストのファイルも、ちょうど1回流れる。"""
    text = SCRIPT.read_text(encoding="utf-8").replace("\\\n", " ")
    lines = [line for line in text.splitlines() if re.match(rf"run [\w-]+ .*pytest tests/{folder}\b", line)]
    names = {path.name for path in (ROOT / "tests" / folder).glob("test_*.py")}
    ran: list[str] = []
    for line in lines:
        ignored = set(re.findall(rf"--ignore=tests/{folder}/(\S+)", line))
        only = re.search(rf"pytest tests/{folder}/(\S+)", line)
        ran += [only[1]] if only else sorted(names - ignored)
    assert len(lines) > 1
    assert sorted(ran) == sorted(names)


def test_tools_without_a_kind_are_known() -> None:
    """tools/ のうち、変えると全部を流すもの。道具を足したら、種類の表に足すか、ここに足すかを決める。"""
    files = [path.relative_to(ROOT).as_posix() for path in ROOT.glob("tools/*") if path.is_file()]
    assert set(quick.select(files)[1]) == {
        "tools/audit_ignore.toml",
        "tools/audit_image.sh",
        "tools/coverage.sh",
        "tools/fuzz.sh",
        "tools/os_compare.sh",
        "tools/requirements_xlsx.py",
        "tools/requirements_xlsx.py.lock",
        "tools/timing.sh",
    }


def test_result_is_ng_when_one_check_falls(capsys: pytest.CaptureFixture[str]) -> None:
    """1つ落ちたら NG。残りの結果も出す。"""
    good = (quick.sys.executable, "-c", "print('fine')")
    bad = (quick.sys.executable, "-c", "print('broken'); raise SystemExit(3)")
    assert quick.run_all({"hooks": good})
    assert not quick.run_all({"docs": bad, "check.sh": good})
    output = capsys.readouterr().out
    assert "NG docs" in output
    assert "broken" in output
    assert "fine" in output


@pytest.mark.parametrize("encoding", ["cp932", "utf-8"])
def test_japanese_of_a_fallen_check_is_kept(monkeypatch: pytest.MonkeyPatch, encoding: str) -> None:
    """Windows の文字コードでも、落ちた検査の日本語が化けない。"""
    monkeypatch.setenv("PYTHONIOENCODING", encoding)
    assert quick.run((quick.sys.executable, "-c", "print('検査が落ちた')")) == (0, "検査が落ちた")


def test_odd_letters_do_not_stop_the_result() -> None:
    """ファイルに書くときの文字コード 932 にない字があっても、結果を最後まで出す。"""
    written = io.BytesIO()
    stream = io.TextIOWrapper(written, encoding="cp932")
    quick.keep_writing(stream)
    stream.write("\u2716 NG docs")
    stream.flush()
    assert written.getvalue() == rb"\u2716 NG docs"


def test_audit_mutations_do_not_fall_by_the_text_check() -> None:
    """元の文の確かめを呼ぶテストは、壊しただけで落ちる。脆弱性の検査の外し方では、どれも除く。"""
    mutate = (ROOT / "tests/mutation/mutate.py").read_text(encoding="utf-8")
    callers = {
        path.name
        for path in (ROOT / "tests/ci").glob("*.py")
        if "test_every_original_text_is_in_the_code" in path.read_text(encoding="utf-8")
    }
    assert len(callers) > 1
    assert callers <= set(re.findall(r'"--ignore=tests/ci/([\w.]+)"', mutate))


# ここから、スプリント5で約20分の全体の検査まで気づかなかった NG。同じ変更で、選んだ検査が落ちること
def check_rules(folder: Path, source: str) -> int:
    (folder / "part.c").write_text(source, encoding="utf-8")
    (folder / "rules.yaml").write_text("{}", encoding="utf-8")
    return c_rules.main([f"--config={folder / 'rules.yaml'}", str(folder / "part.c")])


HEAD = "#include <stddef.h>\n#include <stdint.h>\n#include <stdlib.h>\n\n#define CLEARED (0U)\n\n"
CLEAR = """static void Clear(uint8_t *value);

static uint8_t Kept;

static void Clear(uint8_t *value)
{
    if (value != NULL)
    {
        *value = CLEARED;
    }
    else
    {
        /* 消すものがない */
    }
}
"""
NO_CHECK = """static void Clear(uint8_t *value);

static uint8_t Kept;

static void Clear(uint8_t *value)
{
    *value = CLEARED;
}
"""
MAIN = """
int main(void)
{
    int code;

    Clear(&Kept);
    code = EXIT_SUCCESS;
    return code;
}
"""


@pytest.mark.only_in_image
@pytest.mark.parametrize(
    ("source", "problem"),
    [
        pytest.param(HEAD + CLEAR + MAIN + "\n" * 500, c_rules_files.LONG_FILE, id="500行の上限"),
        pytest.param(HEAD + NO_CHECK + MAIN, c_rules_flow.NULL, id="NULL の確かめ"),
        pytest.param(
            HEAD + CLEAR.replace("static ", "") + MAIN,
            c_rules_files.STATIC_FUNCTION,
            id="static の付け忘れ",
        ),
    ],
)
def test_broken_c_rules_fall(
    tmp_path: Path, capsys: pytest.CaptureFixture[str], source: str, problem: str
) -> None:
    assert "c-rules" in quick.select(["bsw/platform/NvM.c"])[0]
    code = check_rules(tmp_path, HEAD + CLEAR + MAIN)
    assert code == 0, capsys.readouterr().out
    assert check_rules(tmp_path, source) == 1
    assert problem in capsys.readouterr().out


def test_stale_original_text_falls(tmp_path: Path, monkeypatch: pytest.MonkeyPatch) -> None:
    """C の書き方を変え、守りを外す確かめの「元の文」が古くなった。"""
    for name in {change[0] for _, change in test_mutation_texts.changes()}:
        (tmp_path / name).parent.mkdir(parents=True, exist_ok=True)
        shutil.copy(ROOT / name, tmp_path / name)
    monkeypatch.setattr(test_mutation_texts, "ROOT", tmp_path)
    test_mutation_texts.test_every_original_text_is_in_the_code()

    file, old, *_ = mutants.MUTANTS["C08-02 口の名前の長さをずらす"]
    text = (tmp_path / file).read_text(encoding="utf-8")
    (tmp_path / file).write_text(text.replace(old, old.replace("16U", "0x10U")), encoding="utf-8")
    with pytest.raises(AssertionError, match="口の名前の長さ"):
        test_mutation_texts.test_every_original_text_is_in_the_code()
    assert "mutation-texts" in quick.select([file])[0]


@pytest.mark.only_in_image
def test_undeclared_function_falls(tmp_path: Path) -> None:
    """比べ用の C が、宣言の見えない関数を使い、モデルとの比べでビルドできない。"""
    source = tmp_path / "row.c"
    source.write_text(
        "#include <string.h>\n\nvoid Row_Clear(char *row)\n{\n    explicit_bzero(row, 1U);\n}\n",
        encoding="utf-8",
    )
    command = ["gcc", "-std=c11", "-c", "-o", tmp_path / "row.o", source]
    assert subprocess.run([*command, "-D_GNU_SOURCE"], capture_output=True).returncode == 0
    assert subprocess.run(command, capture_output=True).returncode != 0
    assert "model" in quick.select(["tests/model/csv_row.c"])[0]


@pytest.mark.only_in_image
@pytest.mark.parametrize("names", [["no-such"], ["unit", "units"], ["-h"]])
def test_unknown_name_stops_the_script(names: list[str]) -> None:
    """名前を間違えた検査を、飛ばして合格にしない。ビルドの前に止まる。"""
    result = subprocess.run(["sh", SCRIPT, *names], capture_output=True, text=True, timeout=30)
    assert result.returncode == WRONG_USE
    assert "知らない検査" in result.stdout
    assert "OK" not in result.stdout


@pytest.mark.only_in_image
def test_second_run_in_the_same_place_stops() -> None:
    """同じ作業場所で2つ目を流すと、先の結果を消してしまう。始める前に止まる。"""
    import fcntl  # Windows にはない

    (ROOT / "build").mkdir(exist_ok=True)
    with (ROOT / "build/check.lock").open("w") as lock:
        # 全体の検査の中でこのテストが流れているときは、外側がもう持っている
        with contextlib.suppress(BlockingIOError):
            fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        result = subprocess.run(["sh", SCRIPT, "ruff"], capture_output=True, text=True, timeout=30)
    assert result.returncode == WRONG_USE
    assert "ほかの検査が動いている" in result.stdout
    assert "OK" not in result.stdout


def test_command_is_written_where_people_look() -> None:
    for file in ("CLAUDE.md", ".claude/skills/story/SKILL.md"):
        path = ROOT / file
        if path.exists():  # 守りを外す確かめの写しには、.claude/ がない
            assert "uv run python tools/quick.py" in path.read_text(encoding="utf-8"), file
