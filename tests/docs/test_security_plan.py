"""サイバーセキュリティの計画（標準の 08）の表に、抜けがないことを確かめる。"""

import re

import pytest
from test_project_tables import OUTSIDE, parts, section
from test_standard_mapping import STANDARD, is_there, table

PLAN = "08-security-plan.md"
OWN = "### 自分で作る部品"
BOUGHT = "### 外の部品"
ANSWERS = {"関わる", "関わらない"}
HEADS = {"部品", "活動", "---"}


def cells_of(title: str) -> list[list[str]]:
    found = [cells for cells in table(section(PLAN, title), r".+") if cells[0] not in HEADS]
    assert found, title
    return found


def outside_names() -> list[str]:
    """07 の「外の部品の一覧」の名前。かっこの前まで。版は上がるので外す。"""
    listed = section(*OUTSIDE).partition("\n### ")[0]
    rows = [cells[0] for cells in table(listed, r".+") if cells[0] not in HEADS]
    return [re.split(r"（| v?\d+\.", name, flags=re.IGNORECASE)[0].strip() for name in rows]


@pytest.mark.parametrize("title", [OWN, BOUGHT])
def test_every_part_is_judged(title: str) -> None:
    rows = cells_of(title)
    own = [re.split("（", cells[0])[0] for cells in parts()]
    assert [cells[0] for cells in rows] == (own if title == OWN else outside_names())
    for cells in rows:
        assert cells[1] in ANSWERS, cells[0]
        assert all(cells), cells[0]


def test_every_activity_is_planned() -> None:
    """どの活動にも、目的・責任者・人と道具・時期・成果物がある。"""
    title = "## 活動の計画"
    head = next(cells for cells in table(section(PLAN, title), r".+") if cells[0] == "活動")
    assert head == ["活動", "目的", "責任者", "使う人と道具", "時期", "成果物", "規格の章"]
    for cells in cells_of(title):
        assert len(cells) == len(head), cells[0]
        assert all(cells), cells[0]


def test_every_work_product_exists() -> None:
    places = re.findall(r"\]\(([^)]+)\)", section(PLAN, "## 活動の計画"))
    assert places
    paths = [(STANDARD / place.partition("#")[0]).resolve() for place in places if "://" not in place]
    assert [str(path) for path in paths if not path.exists()] == []


def test_policy_has_what_the_plan_refers_to() -> None:
    assert is_there("SECURITY.md#リスクを扱う方針")
