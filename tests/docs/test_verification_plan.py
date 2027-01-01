"""検証の計画（docs/standard/12-verification.md）・要求の分析・状態の表に、抜けと食い違いがないことを確かめる。"""

import re

from test_project_tables import numbers, section
from test_standard_mapping import ROOT, STANDARD, table

PLAN = "12-verification.md", "## 段階ごとの計画"
GROUPS = "02-requirements.md", "### 要求の分析"
STATES = "02-requirements.md", "### 状態の図と表（Challenge・NvM・BswM）"
# tools/check.sh の外で、CI が流すもの
OUTSIDE = {
    "tests/hooks/",
    "audit.yml",
    "versions.yml",
    "tests/mutation/mutate.py",
    "tools/coverage.sh",
}
# 状態の表の部品 → 値があるはずのファイル
SOURCES = {
    "Challenge 受け手": ["bsw/challenge/Challenge.c"],
    "Challenge 送り手": ["bsw/challenge/Challenge.c"],
    "NvM": ["bsw/platform/NvM.c", "bsw/include/NvM.h"],
    "BswM": ["bsw/bswm/BswM.c"],
}


def stages() -> dict[str, list[str]]:
    return {cells[0]: cells for cells in table(section(*PLAN), r"V\d")}


def words(cell: str) -> set[str]:
    return set(re.findall(r"`([^`]+)`", cell))


def test_every_check_has_a_stage() -> None:
    """tools/check.sh の全部の検査と、CI だけで流す検査が、どれかの段階に載っている。"""
    script = (ROOT / "tools/check.sh").read_text(encoding="utf-8")
    names = set(re.findall(r"^run ([a-z_-]+) ", script, re.MULTILINE))
    assert names
    assert set().union(*(words(cells[2]) for cells in stages().values())) == names | OUTSIDE | {"build"}


def test_every_ci_command_has_a_stage() -> None:
    """CI に新しい検査を足して、段階に書き忘れたら落ちる。"""
    known = {"tools/check.sh", "tests/hooks/*.test.mjs", "tests/mutation/mutate.py", "tools/coverage.sh"}
    text = (ROOT / ".github/workflows/ci.yml").read_text(encoding="utf-8")
    found = set(re.findall(r"(?:sh|python|node --test) ((?:tools|tests)/\S+)", text))
    assert found == known
    files = {path.name for path in (ROOT / ".github/workflows").glob("*.yml")} - {"ci.yml"}
    assert files == {name for name in OUTSIDE if name.endswith(".yml")}


def test_every_stage_has_method_and_pass_criteria() -> None:
    assert [*stages()] == [f"V{number}" for number in range(9)]
    for name, cells in stages().items():
        assert len(cells) == 4, name
        assert all(cells), name


def test_every_integration_file_has_a_stage() -> None:
    """V4〜V6 は同じ検査で流れるので、落ちたファイルから段階を引けるようにする。"""
    rows = table(section(PLAN[0], "### V4〜V6 の見分け方"), r"V\d|混ざる")
    written = [name for cells in rows for name in re.findall(r"`([^`]+)`", cells[1])]
    assert sorted(written) == sorted(path.name for path in (ROOT / "tests/integration").glob("test_*.py"))


def test_limits_are_the_decided_ones() -> None:
    """オーナーが決めた上限。「仮」は、測って決め直すまで消さない。"""
    rows = table(section("12-verification.md", "## 時間・メモリー・通信の量の上限"), r".+")
    limits = [cells[1] for cells in rows if cells[0] not in ("何", "---")]
    wanted = ["10 ms", "100 ms 未満", "64 KB（仮）", "16 KB（仮）", "30%（仮）", "50%（仮）"]
    assert limits == wanted


def goals() -> dict[str, bool]:
    """要求の番号 → 安全かサイバーセキュリティの目標につながるか。"""
    text = (STANDARD / "02-requirements.md").read_text(encoding="utf-8")
    threats = (STANDARD / "06-safety-and-security.md").read_text(encoding="utf-8")
    linked = {number for cells in table(threats, r"CG-\d{3}") for number in numbers(cells[3])}
    return {
        cells[0]: "SG-" in cells[4] or cells[0] in linked
        for cells in table(text, r"SWR-\d{3}")
        if not cells[1].startswith("廃止")
    }


def test_priority_follows_goals() -> None:
    """要求が、どれか1つのまとまりに1回だけ入り、優先度が式のとおり。"""
    linked = goals()
    assert set(linked.values()) == {True, False}
    rows = [cells for cells in table(section(*GROUPS), r".+") if cells[0] not in ("まとまり", "---")]
    seen: list[str] = []
    for name, covered, priority, reason, effect in rows:
        group = sorted(numbers(covered))
        seen += group
        assert priority == ("高" if any(linked[number] for number in group) else "中"), name
        assert reason, name
        assert effect, name
    assert sorted(seen) == sorted(linked)


def test_state_tables_match_code() -> None:
    """状態の表の値がコードにあり、移り方ごとのテストが実在する。"""
    rows = [cells for cells in table(section(*STATES), r".+") if cells[0] not in ("部品", "---")]
    assert {cells[0] for cells in rows} == SOURCES.keys()
    tests = "".join(path.read_text(encoding="utf-8") for path in (ROOT / "tests/unit").glob("test_*.c"))
    for part, _, values, event, after, names in rows:
        code = "".join((ROOT / file).read_text(encoding="utf-8") for file in SOURCES[part])
        assert words(values), event
        assert [value for value in words(values) if not re.search(rf"\b{value}\b", code)] == [], event
        assert after, event
        assert words(names), event
        assert [name for name in words(names) if f"RUN_TEST({name});" not in tests] == [], event


def test_every_value_of_status_is_in_the_table() -> None:
    """NvM の列挙と BswM の定数に値を足して、表に書き忘れたら落ちる。"""
    header = (ROOT / "bsw/include/NvM.h").read_text(encoding="utf-8")
    values = set(re.findall(r"\b(NVM_[A-Z]+)\b(?= =|,|\n\})", header))
    motion = (ROOT / "bsw/include/BswM.h").read_text(encoding="utf-8")
    values |= set(re.findall(r"#define (BSWM_MOTION_\w+)", motion))
    assert len(values) == 6
    written = [value for cells in table(section(*STATES), r".+") for value in words(" ".join(cells))]
    assert values <= set(written)
