"""危険の分析（標準の 06）の値と、安全の目標 → 要求（02）→ テストのつながりを確かめる。

S・E・C の値が場面に合うかは、テストでは分からない（オーナーが確かめる）。
"""

import re

import pytest
from test_project_tables import numbers
from test_standard_mapping import STANDARD, ids, table, tara

# ISO 26262-3:2018 の表4。Ansys の手引き・NHTSA の報告書・Jama Software の解説の36マスが、どれも同じ。
# S → E → C1・C2・C3 の順
ASIL_TABLE = {
    "S1": {"E1": "QM QM QM", "E2": "QM QM QM", "E3": "QM QM A", "E4": "QM A B"},
    "S2": {"E1": "QM QM QM", "E2": "QM QM A", "E3": "QM A B", "E4": "A B C"},
    "S3": {"E1": "QM QM A", "E2": "QM A B", "E3": "A B C", "E4": "B C D"},
}
LEVELS = ["QM", "A", "B", "C", "D"]
NO_INJURY = "S0"  # けががないので、E・C・ASIL を決めない
NOTHING = ("", "—")
# 表の列。先頭の番号の列は除く
EVENT_COLUMNS = ("場面", "誤った動き", "けが", "S", "E", "C", "ASIL", "安全の目標")
REASON_COLUMNS = ("S の理由", "E の理由", "C の理由")
REQUIREMENT_COLUMNS = ("要求", "上位", "テスト", "安全の目標", "ASIL")


def events() -> dict[str, list[str]]:
    """列は EVENT_COLUMNS。"""
    return tara("危険な出来事", r"HE-\d{3}")


def reasons() -> dict[str, list[str]]:
    """列は REASON_COLUMNS。"""
    return tara("値の理由", r"HE-\d{3}")


def goals() -> dict[str, list[str]]:
    """目標・ASIL・ASIL の決め方・安全な状態。"""
    return tara("安全の目標", r"SG-\d{3}")


def chains() -> dict[str, list[str]]:
    """検知のしかた・反応・許される時間・今の作りの時間・要求。"""
    return tara("目標から要求とテストまで", r"SG-\d{3}")


def requirements() -> dict[str, list[str]]:
    """02 の、廃止していないソフトウェアの要求。列は REQUIREMENT_COLUMNS。"""
    text = (STANDARD / "02-requirements.md").read_text(encoding="utf-8")
    rows = {cells[0]: cells[1:] for cells in table(text, r"SWR-\d{3}")}
    return {number: cells for number, cells in rows.items() if not cells[0].startswith("廃止")}


def highest(levels: list[str]) -> str:
    return max(levels, key=LEVELS.index)


def seconds(cell: str) -> float:
    found = re.search(r"(\d+(?:\.\d+)?) 秒", cell)
    assert found, cell
    return float(found[1])


def broken_links(
    goal_rows: dict[str, list[str]], requirement_rows: dict[str, list[str]]
) -> set[tuple[str, str]]:
    """目標の側と要求の側の、片方にしか書いていないつながり。"""
    down = {(goal, number) for goal, cells in goal_rows.items() for number in numbers(cells[4])}
    up = {(goal, number) for number, cells in requirement_rows.items() for goal in ids(cells[3], "SG")}
    return down ^ up


def test_every_event_has_values_and_reasons() -> None:
    assert reasons().keys() == events().keys()
    for number, cells in events().items():
        assert len(cells) == len(EVENT_COLUMNS), number
        needed = cells[:4] + cells[7:] if cells[3] == NO_INJURY else cells
        assert [cell for cell in needed if cell in NOTHING] == [], number
    for number, cells in reasons().items():
        assert len(cells) == len(REASON_COLUMNS), number
        assert [cell for cell in cells if cell in NOTHING] == [], number


def test_asil_follows_severity_exposure_controllability() -> None:
    for number, (_, _, _, severity, exposure, control, asil, _) in events().items():
        if severity == NO_INJURY:
            assert [exposure, control, asil] == ["—"] * 3, number
            continue
        column = ["C1", "C2", "C3"].index(control)
        assert asil == ASIL_TABLE[severity][exposure].split()[column], number


def test_goals_and_events_are_linked() -> None:
    linked = [ids(cells[7], "SG") for cells in events().values()]
    assert all(linked)
    assert set().union(*linked) == goals().keys() == chains().keys()


def test_goal_has_the_highest_asil_of_its_events() -> None:
    """ほかの目標から引き継ぐ目標は、引き継ぐ元の番号を書き、その高いほうにする。"""
    for goal, (_, asil, basis, state) in goals().items():
        rated = [cells for cells in events().values() if cells[3] != NO_INJURY]
        mine = [cells[6] for cells in rated if goal in ids(cells[7], "SG")]
        inherited = [goals()[other][1] for other in ids(basis, "SG") - {goal}]
        assert asil == highest(mine + inherited), goal
        assert basis not in NOTHING, goal
        assert state not in NOTHING, goal


def test_goals_and_requirements_are_linked_both_ways() -> None:
    assert broken_links(chains(), requirements()) == set()


@pytest.mark.parametrize("lost", ["down", "up"])
def test_lost_link_is_found(lost: str) -> None:
    """つながりを1つ消すと、上の確かめが見つける。"""
    goal_rows, rows = chains(), requirements()
    goal, number = "SG-001", "SWR-006"
    if lost == "down":
        goal_rows[goal] = [cell.replace(number, "") for cell in goal_rows[goal]]
    else:
        rows[number] = [cell.replace(goal, "") for cell in rows[number]]
    assert broken_links(goal_rows, rows) == {(goal, number)}


def test_goal_without_requirement_says_why() -> None:
    """要求がない目標は、果たせないと書き、減らす手の採否（標準の 11）へつなぐ。"""
    for goal, cells in chains().items():
        assert numbers(cells[4]) or ("果たせない" in cells[4] and "#守りのない目標" in cells[4]), goal


def test_requirement_has_the_highest_asil_of_its_goals() -> None:
    for number, cells in requirements().items():
        assert len(cells) == len(REQUIREMENT_COLUMNS), number
        levels = [goals()[goal][1] for goal in ids(cells[3], "SG")]
        assert cells[4] == (highest(levels) if levels else "—"), number


def test_safety_requirement_has_a_test() -> None:
    """テストの名前が本当にあることは、test_standard_mapping.py が確かめる。"""
    for number, cells in requirements().items():
        if ids(cells[3], "SG"):
            assert re.search(r"`(test_|SWR\d{3}_)", cells[2]), number


def test_reaction_is_within_the_allowed_time() -> None:
    timed = {goal: cells for goal, cells in chains().items() if "秒" in cells[2]}
    assert {"SG-001", "SG-004"} <= timed.keys()
    for goal, cells in timed.items():
        assert seconds(cells[3]) <= seconds(cells[2]), goal
