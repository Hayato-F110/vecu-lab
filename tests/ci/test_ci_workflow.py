"""ci.yml：仕事を分けても、検査が抜けず、どれか1つでも落ちたらマージできないこと。"""

from pathlib import Path
from typing import Any

import yaml

ROOT = Path(__file__).resolve().parents[2]
WORKFLOW = yaml.safe_load((ROOT / ".github/workflows/ci.yml").read_text(encoding="utf-8"))
JOBS: dict[str, dict[str, Any]] = WORKFLOW["jobs"]
GATE = "ci-ok"  # main を守るルールが見る、まとめの仕事


def commands(job: str) -> str:
    return "\n".join(step.get("run", "") for step in JOBS[job]["steps"])


def test_gate_waits_for_every_job() -> None:
    gate = JOBS[GATE]
    assert set(gate["needs"]) == set(JOBS) - {GATE}
    assert gate["if"] == "always()"  # 前の仕事が落ちても流れて、落ちたと知らせる
    wanted = " ".join(["success"] * len(gate["needs"]))
    assert f'test "$RESULTS" = "{wanted}"' in commands(GATE)


def test_checks_and_coverage_run_in_different_jobs() -> None:
    """続けて流すと、制限の時間を超える。"""
    assert "sh tools/check.sh" in commands("check")
    assert "tools/coverage.sh" not in commands("check")
    assert "sh tools/coverage.sh" in commands("coverage")
    assert 'coverage.md >> "$GITHUB_STEP_SUMMARY"' in commands("coverage")
    assert "needs" not in JOBS["coverage"]  # check を待たずに、同時に流れる


def test_no_job_may_fail_quietly() -> None:
    for name, job in JOBS.items():
        assert "timeout-minutes" in job, name
        assert "continue-on-error" not in job, name
        assert not any("continue-on-error" in step for step in job["steps"]), name
