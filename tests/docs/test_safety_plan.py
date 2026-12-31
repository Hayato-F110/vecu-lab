"""安全計画（標準の 09）の表に、抜けと、達成したと読める書き方がないことを確かめる。"""

import re

import pytest
from test_project_tables import section
from test_standard_mapping import ROOT, STANDARD, is_there, read, table

PLAN = "09-safety-plan.md"
ACTIVITIES = "## 活動の計画"
CONFIRM = "## 証拠が足りるかの確かめ（確証方策）"
STAGES = "## 次の段階へ進む条件"
TAILORED = "## 省いた・変えた活動と、その理由"
EARLIER = "## 計画より前に行った活動"
REVIEWED = "### 確証レビューの対象"
HEADS = {
    "## 役割と、要る力": ["役割", "する人", "責任", "要る力", "足りているかの見方"],
    ACTIVITIES: ["活動", "目的", "先に要るもの", "責任者", "使う人と道具", "時期", "成果物", "規格の部"],
    CONFIRM: ["確かめ", "見るもの", "代わりにすること", "時期", "要求を満たすか", "残ること"],
    REVIEWED: ["成果物", "見る人", "いつ", "今"],
    STAGES: ["段階", "進む条件", "今"],
    TAILORED: ["活動", "どうするか", "理由", "残ること"],
    EARLIER: ["活動", "行った日", "計画の順番との違い", "扱い"],
}
PARTS = {2, 3, 4, 6, 8, 9}  # 計画に入れる、規格の部。5・7部は、行わない理由を別の表に書く


def rows(title: str) -> list[list[str]]:
    """見出しの下の1つ目の表。1行目は列の名前、2行目は区切り。"""
    found = table(section(PLAN, title).partition("\n### ")[0], r".+")
    assert found[0] == HEADS[title], title
    return found[2:]


@pytest.mark.parametrize("title", HEADS)
def test_every_table_is_filled(title: str) -> None:
    assert rows(title)
    for cells in rows(title):
        assert len(cells) == len(HEADS[title]), cells[0]
        assert all(cells), cells[0]


def test_every_part_of_the_standard_is_planned_or_explained() -> None:
    planned = " ".join(cells[-1] for cells in rows(ACTIVITIES))
    assert {int(number) for number in re.findall(r"(\d+)部", planned)} == PARTS
    explained = " ".join(cells[0] for cells in rows(TAILORED))
    assert "5部" in explained
    assert "7部" in explained


def test_what_comes_first_is_an_activity_in_an_earlier_row() -> None:
    """「先に要るもの」は、上の行の活動の名前。順番が逆の計画を通さない。"""
    done: set[str] = set()
    for cells in rows(ACTIVITIES):
        if cells[2] != "なし":
            assert set(cells[2].split("・")) <= done, cells[0]
        done.add(cells[0])


def test_every_missing_work_product_has_an_issue() -> None:
    for cells in rows(ACTIVITIES):
        if "](" not in cells[6]:
            assert re.search(r"まだない.*DTE-\d+", cells[6]), cells[0]


def test_every_link_is_there() -> None:
    text = (STANDARD / PLAN).read_text(encoding="utf-8")
    places = [place for place in re.findall(r"\]\(([^)]+)\)", text) if not place.startswith("http")]
    assert places
    for place in places:
        name, mark, anchor = place.partition("#")
        path = (STANDARD / (name or PLAN)).resolve()
        assert path.is_dir() or is_there(path.relative_to(ROOT).as_posix() + mark + anchor), place


def test_confirmation_without_an_independent_person_is_not_met() -> None:
    """確証方策は、独立した人がいない間は、計画でも対応表でも「満たす」にしない。"""
    assert {cells[0] for cells in rows(CONFIRM)} >= {"確証レビュー", "機能安全の監査", "機能安全の評価"}
    for cells in rows(CONFIRM):
        assert cells[4].startswith("満たさない"), cells[0]
    verdicts = {row["番号"]: row["判定"] for row in read(ROOT / "docs/standard-mapping/iso-26262.csv")}
    wanted = re.compile(r"2-6\.4\.(9|10|11|12)(\.\d+)?")
    assert [
        number for number, verdict in verdicts.items() if wanted.fullmatch(number) and verdict == "満たす"
    ] == []
    # 確証方策の全体・確証レビュー・監査は、ASIL B でも要る。人がいないことを「対象外」の理由にしない
    assert {verdicts[number] for number in ("2-6.4.9", "2-6.4.10", "2-6.4.11", "2-6.4.11.1")} == {"足りない"}


def test_every_reviewed_work_product_has_a_person_and_a_state() -> None:
    names = " ".join(cells[0] for cells in rows(REVIEWED))
    for name in ("安全計画", "危険の分析", "機能安全の構想", "技術安全の構想", "安全分析", "安全の論証"):
        assert name in names
    for cells in rows(REVIEWED):
        assert re.match(r"(行った|まだ)", cells[3]), cells[0]


def test_plan_does_not_claim_to_have_reached_safety() -> None:
    text = (STANDARD / PLAN).read_text(encoding="utf-8")
    for words in ("準拠", "機能安全を達成"):
        for line in text.splitlines():
            assert words not in line or "言わない" in line, line


def test_plan_is_reachable_and_reviewed_every_sprint() -> None:
    places = [
        "README.md",
        "docs/backlog.md",
        *(f"docs/standard/{name}" for name in ("README.md", "05-process.md", "08-security-plan.md")),
    ]
    for name in places:
        assert PLAN in (ROOT / name).read_text(encoding="utf-8"), name
    retro = (ROOT / ".claude/skills/retro/SKILL.md").read_text(encoding="utf-8")
    assert f"docs/standard/{PLAN}" in retro
