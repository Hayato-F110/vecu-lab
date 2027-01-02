"""守りを外す確かめ（tests/mutation/mutate.py）を CI で分けて流しても、1つも抜けないことを確かめる。"""

from collections import Counter
from pathlib import Path
from typing import Any

import mutate
import pytest
import yaml

ROOT = Path(__file__).resolve().parents[2]
PART_COUNT = 6  # CI で同時に流す組の数
GUARD_PART_COUNT = 5  # そのうち、守りの確かめを分けた組の数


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
    # 2回流してよいのは、何も壊さない版だけ
    assert {pair for pair, count in total.items() if count > 1} == {("guard", "")}


def test_every_part_first_runs_the_unbroken_version() -> None:
    # 「壊さなければ通る」を見ないと、いつも落ちるテストでも合格になる
    for part in job()["strategy"]["matrix"]["part"]:
        group, names = next(iter(mutate.selected(part).items()))
        assert group in ("guard", "gen"), part
        assert names[0] == "", part


def test_generator_part_has_no_guards() -> None:
    # 生成器の確かめは長い。守りの確かめと同じ組に入れると、その組だけが20分に近づく
    parts = [[*mutate.selected(part)] for part in job()["strategy"]["matrix"]["part"]]
    assert len(parts) == PART_COUNT
    # 短い区分は、生成器の組に集める。守りの組に足すと、20分を超えて打ち切られた
    assert parts.count(["gen", "os", "audit", "fuzz"]) == 1
    assert sum("guard" in groups for groups in parts) == GUARD_PART_COUNT


def test_ci_gives_the_part_and_does_not_stop_early() -> None:
    assert job()["steps"][-1]["run"].endswith("tests/mutation/mutate.py ${{ matrix.part }}")
    assert job()["strategy"]["fail-fast"] is False


@pytest.mark.parametrize("argument", ["7/6", "0/6", "1/4", "all"])
def test_unknown_argument_is_rejected(argument: str) -> None:
    with pytest.raises(ValueError, match="知らない引数"):
        mutate.selected(argument)
