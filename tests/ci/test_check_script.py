"""tools/check.sh：本当の時計のテストが単独で流れることと、C の決まり・整形の検査の対象に抜けがないこと。

途中で止まった検査と、0件の単体テストを、合格に見せないことも見る。
"""

import os
import re
import subprocess
import sys
from pathlib import Path

import pytest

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


class Sandbox:
    """check.sh の写しを、偽の命令だけで動かす場所。本物のビルドと検査は流さない。"""

    def __init__(self, root: Path) -> None:
        self.root = root
        self.reports = root / "build/reports"
        self.reports.mkdir(parents=True)
        (root / "tools").mkdir()
        (root / "bin").mkdir()
        self.script = root / "tools/check.sh"
        self.script.write_text(SCRIPT.read_text(encoding="utf-8"), encoding="utf-8", newline="\n")
        for name in ("ip", "cmake", "ctest"):
            self.fake(name, "exit 0")

    def fake(self, name: str, body: str) -> None:
        path = self.root / "bin" / name
        path.write_text(f"#!/bin/sh\n{body}\n", encoding="utf-8", newline="\n")
        path.chmod(0o755)

    def check(self, *names: str) -> subprocess.CompletedProcess[str]:
        path = f"{self.root / 'bin'}:{os.environ['PATH']}"
        return subprocess.run(
            ["sh", str(self.script), *names],
            env={**os.environ, "PATH": path},
            capture_output=True,
            text=True,
            timeout=60,
            check=False,
        )


@pytest.fixture
def sandbox(tmp_path: Path) -> Sandbox:
    return Sandbox(tmp_path)


# 検査を動かしている殻ごと、強制で止める。メモリー不足で止められたときと同じで、終了コードを書けない
KILL_RUNNER = 'echo 途中の出力; kill -9 "$PPID"'
on_linux = pytest.mark.skipif(sys.platform != "linux", reason="偽の命令と flock は、Linux でだけ動く")


@on_linux
def test_killed_check_is_not_passed(sandbox: Sandbox) -> None:
    sandbox.fake("ctest", KILL_RUNNER)
    done = sandbox.check("unit")
    assert "NG unit：結果を残さずに止まった\n途中の出力\n" in done.stdout
    assert done.returncode == 1


@on_linux
def test_only_the_killed_check_fails(sandbox: Sandbox) -> None:
    sandbox.fake("ctest", f'case "$*" in *freertos*) exit 0 ;; esac; {KILL_RUNNER}')
    done = sandbox.check("unit", "unit-freertos")
    assert "NG unit：" in done.stdout
    assert "OK unit-freertos" in done.stdout
    assert done.returncode == 1


@on_linux
@pytest.mark.parametrize("name", ["unit", "unit-freertos"])
def test_no_unit_tests_is_an_error(tmp_path: Path, name: str) -> None:
    """本物の ctest を、check.sh に書いた引数のまま、テストのないフォルダで流す。"""
    (tmp_path / "CTestTestfile.cmake").write_text("")
    words = [str(tmp_path) if word.endswith('_DIR"') else word for word in command(name).split()[2:]]
    done = subprocess.run(words, capture_output=True, text=True, timeout=60, check=False)
    assert "No tests were found" in done.stdout + done.stderr
    assert done.returncode != 0


@on_linux
def test_all_passed_is_zero(sandbox: Sandbox) -> None:
    done = sandbox.check("unit", "unit-freertos")
    assert "NG" not in done.stdout
    assert done.returncode == 0


@on_linux
def test_failed_check_shows_its_output(sandbox: Sandbox) -> None:
    sandbox.fake("ctest", "echo 落ちた理由; exit 8")
    done = sandbox.check("unit")
    assert "NG unit\n落ちた理由\n" in done.stdout
    assert done.returncode == 1


@on_linux
def test_stops_when_result_cannot_be_written(sandbox: Sandbox) -> None:
    (sandbox.reports / "unit.code").mkdir()
    done = sandbox.check("unit", "unit-freertos")
    assert "NG unit：結果を書く場所がない" in done.stdout
    assert "unit-freertos" not in done.stdout
    assert done.returncode == 1


@on_linux
def test_result_of_last_time_is_not_used(sandbox: Sandbox) -> None:
    (sandbox.reports / "unit.code").write_text("0\n")
    sandbox.fake("ctest", KILL_RUNNER)
    done = sandbox.check("unit")
    assert "OK unit" not in done.stdout
    assert done.returncode == 1


@on_linux
def test_no_check_at_all_is_an_error(sandbox: Sandbox) -> None:
    text = sandbox.script.read_text(encoding="utf-8").replace("\\\n", " ")
    lines = [line for line in text.splitlines() if not line.startswith("run ")]
    sandbox.script.write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")
    done = sandbox.check()
    assert "NG 検査が1つも流れなかった" in done.stdout
    assert done.returncode == 1
