"""tools/check.sh：本当の時計のテストが単独で流れることと、C の決まり・整形の検査の対象に抜けがないこと。"""

import re
from pathlib import Path

SCRIPT = Path(__file__).resolve().parents[2] / "tools/check.sh"


def groups() -> list[str]:
    """同時に流れる検査のまとまり。wait の行で区切る。"""
    return re.split(r"^wait$", SCRIPT.read_text(encoding="utf-8"), flags=re.MULTILINE)


def integration_runs(group: str) -> list[str]:
    commands = group.replace("\\\n", " ").splitlines()
    return [line for line in commands if line.startswith("run ") and "tests/integration" in line]


def test_real_clock_tests_run_alone() -> None:
    first, *others = groups()
    assert [' -m "not realtime"' in run for run in integration_runs(first)] == [True]
    alone = [group for group in others if integration_runs(group)]
    assert len(alone) == 2  # 自作の OS の版の本当の時計と、FreeRTOS の版の全部
    assert " -m realtime" in integration_runs(alone[0])[0]
    assert "VECU_OS=freertos" in integration_runs(alone[1])[0]
    for group in alone:
        assert len(re.findall(r"^run ", group, re.MULTILINE)) == 1


def command(name: str) -> str:
    """check.sh の「run 名前 …」の1つを、続きの行もつないで返す。"""
    text = SCRIPT.read_text(encoding="utf-8").replace("\\\n", " ")
    found = [line for line in text.splitlines() if line.startswith(f"run {name} ")]
    assert len(found) == 1, f"run {name} が {len(found)}個"
    return " ".join(found[0].split())


def test_c_rules_are_checked_for_all_code() -> None:
    run = command("c-rules")
    assert "python tools/c_rules.py" in run
    assert '--generated "$CMAKE_DIR/generated"' in run
    # 見ないのは、Simulink が生成した C だけ（手で直さないため）
    assert (
        """$(find bsw ecu_a ecu_b tests "$CMAKE_DIR/generated" -path tests/model/generated -prune -o""" in run
    )
    assert run.count("-prune") == 1


def test_c_includes_are_checked_for_written_and_generated_code() -> None:
    expected = 'run c-includes python tools/c_includes.py --generated "$CMAKE_DIR/generated"'
    assert command("c-includes") == expected


def test_format_is_checked_for_written_code() -> None:
    run = command("clang-format")
    # 見ないのは、Simulink が生成した C だけ（手で直さないため）
    assert "find bsw ecu_a ecu_b tests -path tests/model/generated -prune -o -name" in run
    assert run.count("-prune") == 1
    assert "--style=file:.clang-format" in run


def test_generated_code_format_ignores_only_the_line_length() -> None:
    """行の長さは、設定に書いた名前の長さで変わり、設定を書く人には直せない。"""
    run = command("clang-format-generated")
    assert "s/^ColumnLimit:.*/ColumnLimit: 0/" in run
    assert "find build/cmake/generated -name" in run
    assert "--dry-run --Werror" in run


def test_checks_named_apart_do_not_run_twice() -> None:
    """tests/ci のうち、名前を分けて流すものは、ci-config から外す。"""
    apart = {"mutation-texts": "test_mutation_texts.py", "misra-scope": "test_misra_scope.py"}
    for check, file in apart.items():
        assert f"pytest tests/ci/{file} " in command(check)
    ignored = re.findall(r"--ignore=tests/ci/(\S+)", command("ci-config"))
    assert ignored == [*apart.values()]
