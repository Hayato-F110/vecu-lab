"""tools/check.sh：本当の時計を使うテストが、ほかの検査と同時に流れないこと。"""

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
