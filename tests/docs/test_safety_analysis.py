"""部品ごとの故障の分析（docs/design/safety-analysis.md）に、抜けと、行き先のない故障がないことを確かめる。

原因・影響が正しいかは、テストでは分からない（レビューで、コードと突き合わせる）。
"""

import re

import pytest
from test_project_tables import numbers, parts
from test_safety_goals import highest, requirements
from test_standard_mapping import ROOT, STANDARD, table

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


def test_part_has_the_highest_asil_of_its_requirements() -> None:
    """受け持つ要求から決まる ASIL と、区切りがないので全部を高いほうにそろえた ASIL。"""
    text = ANALYSIS.read_text(encoding="utf-8").partition("\n## 部品の ASIL\n")[2].partition("\n## ")[0]
    written = {cells[0]: cells[1:] for cells in table(text, r".+") if cells[0] not in ("部品", "---")}
    wanted = {}
    for name, cells in ecu_parts().items():
        levels = [requirements()[number][4] for number in numbers(cells[2]) if number in requirements()]
        wanted[name] = highest([level for level in levels if level != "—"] or ["QM"])
    assert {name: cells[0] for name, cells in written.items()} == wanted
    assert {cells[1] for cells in written.values()} == {highest(list(wanted.values()))}


def test_part_has_grounds_for_its_asil() -> None:
    """扱う ASIL の根拠が、その部品の要求と故障を指す。要求から B にならない部品は、共有で説明する。"""
    text = ANALYSIS.read_text(encoding="utf-8").partition("\n## 部品の ASIL\n")[2].partition("\n## ")[0]
    written = {cells[0]: cells[1:] for cells in table(text, r".+") if cells[0] not in ("部品", "---")}
    owned = {name: numbers(cells[2]) for name, cells in ecu_parts().items()}
    failed = failures()
    for name, (level, _, grounds) in written.items():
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
