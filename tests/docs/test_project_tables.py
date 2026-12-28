"""部品と要求の対応・外の部品の選定・プロジェクトのリスクの表に、抜けと、合わない数がないことを確かめる。"""

import re

import pytest
from test_standard_mapping import ROOT, STANDARD, table

LEVELS = {"低": 1, "中": 2, "高": 3}
PARTS = "02-requirements.md", "### 部品と要求とテストの対応"
OUTSIDE = "07-code-origin.md", "## 外の部品の一覧"
CHOSEN = "07-code-origin.md", "### 選んだ理由と、使い道に合うかの確かめ"
RISKS = "docs/project-risks.md"


def section(name: str, title: str) -> str:
    """見出しから、次の同じ深さか浅い見出しまで。"""
    depth = title.index(" ")
    _, _, rest = (STANDARD / name).read_text(encoding="utf-8").partition(f"\n{title}\n")
    assert rest, title
    return re.split(rf"^#{{1,{depth}}} ", rest, maxsplit=1, flags=re.MULTILINE)[0]


def parts() -> list[list[str]]:
    rows = [cells for cells in table(section(*PARTS), r".+") if cells[0] not in ("部品", "---")]
    assert rows
    return rows


def numbers(text: str) -> set[str]:
    """要求の番号。「SWR-002〜006」の形も、1つずつに開く。"""
    found = set()
    for first, last in re.findall(r"SWR-(\d{3})(?:〜(\d{3}))?", text):
        found |= {f"SWR-{n:03}" for n in range(int(first), int(last or first) + 1)}
    return found


def test_every_requirement_has_a_part() -> None:
    text = (STANDARD / "02-requirements.md").read_text(encoding="utf-8")
    wanted = {cells[0] for cells in table(text, r"SWR-\d{3}") if not cells[1].startswith("廃止")}
    assert set().union(*(numbers(cells[2]) for cells in parts())) == wanted


def test_every_source_belongs_to_a_part() -> None:
    """手書きの ECU の C が、どれかの部品に入っている。書いた場所は、どれもある。"""
    places = [word for cells in parts() for word in re.findall(r"`([^`]+)`", cells[1])]
    assert [place for place in places if not any(ROOT.glob(f"{place}*"))] == []
    sources = [
        path.relative_to(ROOT).as_posix()
        for folder in ("bsw", "ecu_a", "ecu_b")
        for path in sorted((ROOT / folder).rglob("*.c"))
    ]
    assert sources
    assert [name for name in sources if not name.startswith(tuple(places))] == []


def test_every_unit_test_belongs_to_a_part() -> None:
    written = {word for cells in parts() for word in re.findall(r"`(test_\w+\.c)`", cells[3])}
    assert written == {path.name for path in (ROOT / "tests/unit").glob("test_*.c")}
    found = {word for cells in parts() for word in re.findall(r"`(test_\w+\.py)`", cells[4])}
    assert found
    assert found <= {path.name for path in (ROOT / "tests").rglob("test_*.py")}


def test_every_outside_part_has_a_reason() -> None:
    def names(place: tuple[str, str]) -> list[str]:
        rows = table(section(*place).partition("\n**")[0], r".+")
        return [re.split(r"[（ ]", cells[0])[0] for cells in rows if cells[0] not in ("部品", "---")]

    listed = section(*OUTSIDE).partition("\n### ")[0]
    wanted = [
        re.split(r"[（ ]", cells[0])[0] for cells in table(listed, r".+") if cells[0] not in ("部品", "---")
    ]
    assert wanted
    assert names(CHOSEN) == wanted


def test_project_risk_values_and_choices() -> None:
    text = (ROOT / RISKS).read_text(encoding="utf-8")
    rows = table(text, r"RK-\d{2}")
    assert rows
    assert len({cells[0] for cells in rows}) == len(rows)
    for number, event, chance, effect, value, choice, action, sign in rows:
        assert int(value) == LEVELS[chance] * LEVELS[effect], number
        assert choice in ["避ける", "減らす", "移す", "受け入れる"], number
        assert event, number
        assert action, number
        assert sign, number


@pytest.mark.parametrize("skill", ["start-day", "retro"])
def test_project_risks_are_reviewed_regularly(skill: str) -> None:
    text = (ROOT / f".claude/skills/{skill}/SKILL.md").read_text(encoding="utf-8")
    assert RISKS in text
