"""Simulink のモデルの出力の記録を、要求の表・C の出力と比べる（DTE-21）。

Simulink は CI で動かせないので、手元で動かした出力を recorded/ に残し、C を毎回動かして比べる。
"""

import itertools
import os
import subprocess
from pathlib import Path

import pytest
from cases import CASES, HOLD, INIT, LOCKED, WAIT, In, Out, expected
from records import ALL_INPUTS, read_outputs, read_record

ROOT = Path(__file__).resolve().parents[2]
PROGRAM = Path(os.environ.get("VECU_BUILD_DIR", ROOT / "build/cmake")) / "smart_unlock_csv"


def first_difference(given: list[In], want: list[Out], got: list[Out]) -> str | None:
    if len(want) != len(got):
        return f"行の数が違う：{len(want)} と {len(got)}"
    for cycle, (i, w, g) in enumerate(zip(given, want, got, strict=True)):
        if w != g:
            return f"{cycle} 周期目、入力 {i}：{w} のはずが {g}"
    return None


def run_c(rows: list[In]) -> list[Out]:
    text = "\n".join([",".join(In._fields), *(",".join(map(str, r)) for r in rows)]) + "\n"
    done = subprocess.run([PROGRAM], input=text, capture_output=True, text=True, timeout=60, check=False)
    assert done.returncode == 0, done.stderr
    return read_outputs(done.stdout)


@pytest.mark.parametrize("name", ALL_INPUTS)
def test_record_uses_current_inputs(name: str) -> None:
    """入力の列を変えたのに、モデルを動かし直していない、を見つける。"""
    assert read_record(name)[0] == ALL_INPUTS[name]


@pytest.mark.parametrize("name", CASES)
def test_model_follows_requirements(name: str) -> None:
    given, got = read_record(name)
    assert first_difference(given, expected(name), got) is None


@pytest.mark.parametrize("name", ALL_INPUTS)
def test_c_matches_model(name: str) -> None:
    given, model = read_record(name)
    assert first_difference(given, model, run_c(given)) is None


def test_records_pass_every_transition() -> None:
    """要求の表の、状態が変わる矢印を全部通る（同じ状態に残る矢印は、手で書いた列が見る）。"""
    passed = set()
    for name in ALL_INPUTS:
        states = [INIT, *(row.state for row in read_record(name)[1])]
        passed |= {(a, b) for a, b in itertools.pairwise(states) if a != b}
    assert passed == {
        (INIT, LOCKED),
        (INIT, WAIT),
        (INIT, HOLD),
        (LOCKED, WAIT),
        (LOCKED, HOLD),
        (WAIT, LOCKED),
        (WAIT, HOLD),
        (HOLD, WAIT),
    }
