"""サイバーセキュリティの計画（標準の 08）の表に、抜けがないことを確かめる。"""

import re

import pytest
from test_project_tables import OUTSIDE, parts, section
from test_standard_mapping import ROOT, STANDARD, is_there, table

PLAN = "08-security-plan.md"
OWN = "### 自分で作る部品"
TOOLS = "### 作る道具と検査"
BOUGHT = "### 外の部品"
ANSWERS = {"関わる", "関わらない"}
HEADS = {"部品", "活動", "---"}
CHAPTERS = {5, 6, 8, 9, 10, 11, 13, 15}  # 計画に入れる、規格の章。12・14章は、行わない理由を別の表に書く


def cells_of(title: str) -> list[list[str]]:
    found = [cells for cells in table(section(PLAN, title), r".+") if cells[0] not in HEADS]
    assert found, title
    return found


def is_linked(place: str) -> bool:
    path = (STANDARD / place.partition("#")[0]).resolve()
    inside = path.relative_to(ROOT).as_posix()
    return path.is_dir() or is_there(inside + "".join(place.partition("#")[1:]))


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
    for name, answer, reason in [*rows, *cells_of(TOOLS)]:
        assert answer in ANSWERS, name
        assert (re.search("[①②③④]", reason) is not None) == (answer == "関わる") or "①〜③" in reason, name
        assert reason, name


def test_every_activity_is_planned() -> None:
    """どの活動にも、目的・責任者・人と道具・先に要るもの・時期・成果物がある。"""
    title = "## 活動の計画"
    head = next(cells for cells in table(section(PLAN, title), r".+") if cells[0] == "活動")
    assert head == ["活動", "目的", "責任者", "使う人と道具", "先に要るもの", "時期", "成果物", "規格の章"]
    for cells in cells_of(title):
        assert len(cells) == len(head), cells[0]
        assert all(cells), cells[0]
    written = " ".join(cells[-1] for cells in cells_of(title))
    assert {int(number) for number in re.findall(r"(\d+)章", written)} == CHAPTERS


@pytest.mark.parametrize(
    "path, wanted",
    [
        (".claude/skills/retro/SKILL.md", ["「残るリスク」", "「リスクを扱う方針」", "08-security-plan.md"]),
        (".claude/skills/story/SKILL.md", ["設計案の前に", "脅威の分析（TARA）"]),
        ("docs/standard/05-process.md", ["設計の前に [06 の脅威の分析]"]),
    ],
)
def test_promised_reviews_are_in_the_steps(path: str, wanted: list[str]) -> None:
    """計画で約束した見直しと脅威の分析が、ふだんの手順に入っている。"""
    text = (ROOT / path).read_text(encoding="utf-8")
    assert [words for words in wanted if words not in text] == []


def test_every_change_of_the_plan_has_its_approval() -> None:
    """計画を変えた日・中身・作業項目と、オーナーが承認した日（まだなら「まだ」）がある。"""
    rows = [cells for cells in table(section(PLAN, "## 計画の更新"), r"\d{4}-\d{2}-\d{2}")]
    assert rows
    for day, change, issue, approval in rows:
        assert change, day
        assert re.fullmatch(r"DTE-\d+", issue), day
        assert re.match(r"\d{4}-\d{2}-\d{2}|\*\*まだ\*\*", approval), day


def test_every_linked_work_product_exists() -> None:
    """リンクのある成果物が、見出しまで含めてある。リンクのないもの（PR・Jira）は見ない。"""
    places = re.findall(r"\]\(([^)]+)\)", section(PLAN, "## 活動の計画"))
    assert places
    assert [place for place in places if not is_linked(place)] == []


def test_policy_has_what_the_plan_refers_to() -> None:
    assert is_there("SECURITY.md#リスクを扱う方針")
