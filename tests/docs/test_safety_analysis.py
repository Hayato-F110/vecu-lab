"""部品ごとの故障の分析（docs/design/safety-analysis.md）に、抜けと、行き先のない故障がないことを確かめる。

原因・影響が正しいかは、テストでは分からない（レビューで、コードと突き合わせる）。
"""

import re

import pytest
from test_project_tables import numbers, parts
from test_safety_goals import ASIL_TABLE, NO_INJURY, events, goals, highest, requirements
from test_standard_mapping import ROOT, STANDARD, ids, table

ANALYSIS = ROOT / "docs/design/safety-analysis.md"
MODES = {"出ない", "誤る", "遅れる", "余分に出る"}
# ISO 26262-9 の附属書 C の分け方。買った本文では確かめていない
CAUSES = {"共有の資源", "共有の入力", "通信", "同じ作り", "環境", "思わぬ干渉"}
COLUMNS = 7  # 2つの表のどちらも、番号のほかの欄の数
SAFE = "安全に影響しない"
COVERED = "対策あり"
RESIDUAL = re.compile(r"残るリスク「(.+)」")
TEST_NAME = re.compile(r"`(test_\w+|SWR\d{3}_\w+)(\.c|\.py)?`")


def rows(first: str) -> dict[str, list[str]]:
    found = table(ANALYSIS.read_text(encoding="utf-8"), first)
    assert found, first
    assert len({cells[0] for cells in found}) == len(found), "番号の重なり"
    return {cells[0]: cells[1:] for cells in found}


def failures() -> dict[str, list[str]]:
    """部品・故障の型・原因の例・影響・気づき方と対策・テスト・扱い。"""
    return rows(r"SA-\d{3}")


def common_causes() -> dict[str, list[str]]:
    """きっかけ・共有するもの・一緒に失うもの・起こりうるかと理由・対策・テスト・扱い。"""
    return rows(r"DF-\d{3}")


def ecu_parts() -> dict[str, list[str]]:
    """ECU の中の部品（名前 → 02 の表の欄）。名前は、かっこの前まで。"""
    return {re.split("（", cells[0])[0]: cells for cells in parts() if "ECU の外" not in cells[0]}


def risks() -> list[str]:
    """標準の 06 の、残るリスクの1つ目の欄。"""
    text = (STANDARD / "06-safety-and-security.md").read_text(encoding="utf-8")
    listed = text.partition("\n## 残るリスク\n")[2].partition("\n## ")[0]
    return [cells[0] for cells in table(listed, r".+") if cells[0] not in ("リスク", "---")]


def missing_modes(found: dict[str, list[str]]) -> set[tuple[str, str]]:
    written = {(cells[0], cells[1]) for cells in found.values()}
    return {(part, mode) for part in ecu_parts() for mode in MODES} ^ written


def problem(cells: list[str]) -> str:
    """行き先の書き方の誤り。なければ空。cells の最後は、テスト・扱い。"""
    tests, verdict = cells[-2:]
    found = RESIDUAL.fullmatch(verdict)
    if found:
        matches = [risk for risk in risks() if risk.startswith(found[1])]
        return "" if len(matches) == 1 else f"残るリスクの行が {len(matches)} 個"
    if verdict == COVERED:
        return "" if TEST_NAME.search(tests) else "対策を確かめるテストがない"
    return "" if verdict == SAFE else f"決めていない扱い：{verdict}"


def test_every_part_has_every_failure_mode() -> None:
    assert missing_modes(failures()) == set()


def test_lost_row_is_found() -> None:
    """1行消すと、上の確かめが見つける。"""
    found = failures()
    part, mode = found.pop(next(iter(found)))[:2]
    assert missing_modes(found) == {(part, mode)}


def test_every_cell_is_written() -> None:
    for number, cells in [*failures().items(), *common_causes().items()]:
        assert len(cells) == COLUMNS, number
        assert "" not in cells, number


def test_every_failure_has_a_destination() -> None:
    both = {**failures(), **common_causes()}
    assert {number: text for number, cells in both.items() if (text := problem(cells))} == {}


def judged(goal: str) -> set[str]:
    """目標ごとの判断の「守れない場合」に書いた、故障の番号。"""
    cells = rows(r"SG-\d{3} .+")
    found = next(line for name, line in cells.items() if name.startswith(goal))
    return set(re.findall(r"(?:SA|DF)-\d{3}", found[-1]))


def test_remaining_failures_are_in_the_judgement_of_each_goal() -> None:
    """残るリスクになる故障が破る目標の、「守れない場合」に、その故障が出ている。"""
    for goal in goals():
        both = {**failures(), **common_causes()}
        left = {
            number
            for number, cells in both.items()
            if RESIDUAL.fullmatch(cells[-1]) and goal in ids(" ".join(cells[2:4]), "SG")
        }
        assert left - judged(goal) == set(), goal


@pytest.mark.parametrize(
    "tests, verdict",
    [("—", COVERED), ("—", "残るリスク「書いていないリスク」"), ("—", "未定"), ("—", "残るリスク「」")],
)
def test_failure_without_destination_is_found(tests: str, verdict: str) -> None:
    assert problem([tests, verdict])


def test_named_tests_exist() -> None:
    sources = [path for path in (ROOT / "tests").rglob("*") if path.suffix in (".c", ".py")]
    names = {path.name for path in sources}
    for path in sources:
        names |= set(re.findall(r"\b(?:test_|SWR\d{3}_)\w+(?=\()", path.read_text(encoding="utf-8")))
    wanted = {"".join(found) for found in TEST_NAME.findall(ANALYSIS.read_text(encoding="utf-8"))}
    assert wanted
    assert wanted - names == set()


def asil_section() -> str:
    text = ANALYSIS.read_text(encoding="utf-8")
    return text.partition("\n## 部品の ASIL\n")[2].partition("\n## ")[0]


def asil_parts() -> dict[str, list[str]]:
    """部品 → 要求から決まる ASIL・扱う ASIL・計算・根拠。"""
    rows = {cells[0]: cells[1:] for cells in table(asil_section(), r".+")}
    return {name: rows[name] for name in ecu_parts()}


def total(severity: str, exposure: str, control: str) -> int:
    return sum(int(value[1]) for value in (severity, exposure, control))


def level_of(points: int) -> str:
    return {7: "A", 8: "B", 9: "C", 10: "D"}.get(points, "QM")


def test_sum_gives_the_same_asil_as_the_table() -> None:
    """文書の「足して決める」説明が、S・E・C から ASIL を決める表の36マスと合う。"""
    for severity, by_exposure in ASIL_TABLE.items():
        for exposure, levels in by_exposure.items():
            for control, level in zip(("C1", "C2", "C3"), levels.split(), strict=True):
                assert level_of(total(severity, exposure, control)) == level, (severity, exposure, control)


def test_asil_of_every_event_is_calculated() -> None:
    """計算の式が、危険の分析（標準の 06）の値と合う。"""
    written = {cells[0]: cells[1:] for cells in table(asil_section(), r"HE-\d{3}")}
    rated = {number: cells for number, cells in events().items() if cells[3] != NO_INJURY}
    assert written.keys() == rated.keys()
    for number, (*_, severity, exposure, control, asil, goal) in rated.items():
        points = total(severity, exposure, control)
        formula = f"{severity[1]} ＋ {exposure[1]} ＋ {control[1]} ＝ {points}"
        assert written[number] == [severity, exposure, control, formula, asil, goal], number


def test_part_shows_how_its_asil_is_calculated() -> None:
    """危険 → 目標 → 要求 → 部品のつながりと、それぞれの ASIL が、元の表と合う。"""
    chain = re.compile(r"(HE-\d{3}) (\w+) → (SG-\d{3}) (\w+) → (SWR-\d{3}) (\w+)")
    owned = {name: numbers(cells[2]) for name, cells in ecu_parts().items()}
    for name, (level, _, calculation, _) in asil_parts().items():
        steps = chain.findall(calculation)
        if level == "QM":
            assert not steps, name
            assert calculation == "目標につながる要求がない → QM", name
            continue
        assert steps, name
        assert "・".join(" → ".join((f"{a} {b}", f"{c} {d}", f"{e} {f}")) for a, b, c, d, e, f in steps) == (
            calculation
        ), name
        for event, event_level, goal, goal_level, number, number_level in steps:
            assert events()[event][6] == event_level, name
            assert goal in ids(events()[event][7], "SG"), name
            assert goals()[goal][1] == goal_level, name
            assert goal in ids(requirements()[number][3], "SG"), name
            assert requirements()[number][4] == number_level, name
            assert number in owned[name], name
        assert highest([step[1] for step in steps]) == level, name


def test_part_has_the_highest_asil_of_its_requirements() -> None:
    """受け持つ要求から決まる ASIL と、区切りがないので全部を高いほうにそろえた ASIL。"""
    written = asil_parts()
    wanted = {}
    for name, cells in ecu_parts().items():
        levels = [requirements()[number][4] for number in numbers(cells[2]) if number in requirements()]
        wanted[name] = highest([level for level in levels if level != "—"] or ["QM"])
    assert {name: cells[0] for name, cells in written.items()} == wanted
    assert {cells[1] for cells in written.values()} == {highest(list(wanted.values()))}


def test_part_has_grounds_for_its_asil() -> None:
    """扱う ASIL の根拠が、その部品の要求と故障を指す。要求から B にならない部品は、共有で説明する。"""
    owned = {name: numbers(cells[2]) for name, cells in ecu_parts().items()}
    failed = failures()
    for name, (level, _, _, grounds) in asil_parts().items():
        cited = re.findall(r"SA-\d{3}", grounds)
        assert cited and {failed[number][0] for number in cited} == {name}, name
        assert re.search(r"SG-\d{3}", grounds), name
        wanted = set(re.findall(r"SWR-\d{3}", grounds))
        assert wanted <= set(owned[name]), name
        if level == "QM":
            assert "同じプロセス" in grounds, name
        else:
            assert wanted and {requirements()[number][4] for number in wanted} == {level}, name


def test_every_kind_of_common_cause_is_considered() -> None:
    assert {cells[0] for cells in common_causes().values()} == CAUSES
