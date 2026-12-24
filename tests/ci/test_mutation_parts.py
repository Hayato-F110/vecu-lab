"""守りを外す確かめ（tests/mutation/mutate.py）を CI で分けて流しても、1つも抜けないことを確かめる。"""

import importlib.util
from collections import Counter
from pathlib import Path
from typing import Any

import pytest
import yaml

ROOT = Path(__file__).resolve().parents[2]
SPEC = importlib.util.spec_from_file_location("mutate", ROOT / "tests/mutation/mutate.py")
assert SPEC and SPEC.loader
mutate = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(mutate)


def job() -> dict[str, Any]:
    workflow = yaml.safe_load((ROOT / ".github/workflows/ci.yml").read_text(encoding="utf-8"))
    found: dict[str, Any] = workflow["jobs"]["mutation"]
    return found


def pairs(argument: str) -> Counter[tuple[str, str]]:
    """流すもの（区分、壊し方の名前）。何も壊さない版は、名前が空。"""
    return Counter((group, name) for group, names in mutate.selected(argument).items() for name in names)


def test_no_argument_runs_everything() -> None:
    names = {
        "guard": ["", *mutate.MUTANTS],
        "gen": ["", *mutate.GEN_MUTANTS],
        "os": [*mutate.OS_MUTANTS],
        "audit": ["", *mutate.AUDIT_MUTANTS],
        "fuzz": [*mutate.FUZZ_MUTANTS],
    }
    assert mutate.selected("") == names


def test_ci_parts_cover_everything_once() -> None:
    parts = [pairs(part) for part in job()["strategy"]["matrix"]["part"]]
    total = sum(parts, Counter())
    assert set(total) == set(pairs(""))
    # 2回流してよいのは、何も壊さない版だけ。守りの確かめは、分けた全部で、先に「壊さなければ通る」を見る
    assert {pair for pair, count in total.items() if count > 1} == {("guard", "")}
    assert all(("guard", "") in part for part in parts)


def test_ci_gives_the_part_and_does_not_stop_early() -> None:
    assert job()["steps"][-1]["run"].endswith("tests/mutation/mutate.py ${{ matrix.part }}")
    assert job()["strategy"]["fail-fast"] is False


@pytest.mark.parametrize("argument", ["3/2", "0/2", "1/3", "all"])
def test_unknown_argument_is_rejected(argument: str) -> None:
    with pytest.raises(ValueError, match="知らない引数"):
        mutate.selected(argument)
