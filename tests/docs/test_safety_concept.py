"""2つの安全の構想（標準の 11）：目標 → 車の要求 → 部品の要求 → ソフトの要求のつながりと、時間、基準。

要求の中身が足りているかは、テストでは分からない（別の Claude の突き合わせと、オーナーが見る）。
"""

import re
from pathlib import Path

import pytest
import yaml
from test_project_tables import numbers
from test_safety_goals import chains, events, goals, highest, requirements
from test_standard_mapping import ROOT, STANDARD, ids, table

FILE = STANDARD / "11-safety-concept.md"
UNGUARDED = "守りなし"
OUTSIDE = "対象の外"
NO_TIME = "決められない"
EMPTY = ("", "—")
Rows = dict[str, list[str]]


def section(title: str) -> str:
    text = FILE.read_text(encoding="utf-8")
    found = re.search(rf"^## {title}$(.*?)(?=^## |\Z)", text, re.MULTILINE | re.DOTALL)
    assert found, title
    return found[1]


def rows(title: str, first: str) -> Rows:
    found = table(section(title), first)
    names = [cells[0] for cells in found]
    assert names, title
    assert len(names) == len(set(names)), title
    return {cells[0]: cells[1:] for cells in found}


def functional() -> Rows:
    """要求・目標・ASIL・気づき方・反応・許される時間・安全な状態・戻る条件・ぶつかる目標・受け持つもの・動作の状態。"""
    return rows("機能安全の構想", r"FSR-\d{3}")


def technical() -> Rows:
    """上位・部品・仕組み・時間・ソフトの要求。"""
    return rows("技術安全の構想", r"TSR-\d{3}")


def criteria() -> Rows:
    """場面・果たしたと言える基準・確かめるテスト・言えないこと。"""
    return rows("目標を果たしたと言える基準", r"SG-\d{3}")


def measures() -> Rows:
    """減る危険・困る点・採否・理由・だれがいつ決めたか。"""
    return rows("守りのない目標", r"M-\d{2}")


def parts() -> dict[str, set[str]]:
    """02 の表の、部品ごとの受け持つ要求。"""
    text = (STANDARD / "02-requirements.md").read_text(encoding="utf-8")
    body = text.split("### 部品と要求とテストの対応")[1].split("\n## ")[0]
    return {re.sub("（.*", "", cells[0]): set(numbers(cells[2])) for cells in table(body, r"[^-: ].*")}


def times() -> Rows:
    """時間の合計の表：内訳・合計・許される時間。"""
    return rows("技術安全の構想", r"FSR-\d{3}")


def milliseconds(cell: str) -> int:
    found = re.search(r"([\d,]+) ms", cell)
    return int(found[1].replace(",", "")) if found else 0


def problems(fsr: Rows, tsr: Rows) -> set[str]:
    """つながりと時間の、抜けと食い違い。"""
    return (
        car_problems(fsr, tsr) | part_problems(fsr, tsr) | time_problems(fsr, tsr) | goal_problems(fsr, tsr)
    )


def below(number: str, tsr: Rows) -> list[list[str]]:
    """車の要求 number の下にある、部品の要求。"""
    return [row for row in tsr.values() if number in ids(row[0], "FSR")]


def car_problems(fsr: Rows, tsr: Rows) -> set[str]:
    found = set()
    for number, cells in fsr.items():
        mine = below(number, tsr)
        inside = OUTSIDE not in cells[9] and UNGUARDED not in cells[9]
        if inside != bool(mine):
            found.add(f"{number}：部品の要求の有無が、受け持つものと合わない")
        if not milliseconds(cells[5]) and f"{NO_TIME}（" not in cells[5]:
            found.add(f"{number}：許される時間も、決められない理由もない")
        if inside and sum(milliseconds(row[3]) for row in mine) > milliseconds(cells[5]) > 0:
            found.add(f"{number}：部品の時間の合計が、許される時間を超える")
        if inside and cells[3].startswith("なし"):
            found.add(f"{number}：守りがあるのに、気づき方がない")
        if UNGUARDED in cells[9] and not re.search(r"M-\d{2}|DTE-\d+", cells[9]):
            found.add(f"{number}：守りを足す手か作業項目がない")
    return found


def part_problems(fsr: Rows, tsr: Rows) -> set[str]:
    found = set()
    for number, row in tsr.items():
        if not ids(row[0], "FSR") or ids(row[0], "FSR") - fsr.keys():
            found.add(f"{number}：上位の要求がない")
        if not re.match(r"[\d,]+ ms|時間に関わらない（.+）|TSR-\d{3} と同じ", row[3]):
            found.add(f"{number}：時間が読めない")
    return found


def time_problems(fsr: Rows, tsr: Rows) -> set[str]:
    found = set()
    for number, cells in times().items():
        total = sum(milliseconds(row[3]) for row in below(number, tsr))
        written = sum(milliseconds(part) for part in cells[0].split("＋"))
        if {total, written} != {milliseconds(cells[1])}:
            found.add(f"{number}：時間の合計が、部品の時間と合わない")
        if milliseconds(cells[2]) != milliseconds(fsr[number][5]):
            found.add(f"{number}：許される時間が、2つの表で違う")
    return found


def goal_problems(fsr: Rows, tsr: Rows) -> set[str]:
    found = set()
    for goal, cells in chains().items():
        above = [number for number, row in fsr.items() if goal in ids(row[1], "SG")]
        reached = {swr for number in above for row in below(number, tsr) for swr in numbers(row[4])}
        if not above:
            found.add(f"{goal}：車の要求がない")
        found |= {f"{goal}：{swr} が部品の要求にない" for swr in set(numbers(cells[4])) - reached}
        found |= {f"{goal}：{swr} が 06 の表にない" for swr in reached - set(numbers(cells[4]))}
    return found


def test_every_goal_reaches_parts_or_says_why() -> None:
    assert problems(functional(), technical()) == set()


def test_rows_are_filled() -> None:
    for columns, found in ((11, functional()), (5, technical()), (4, criteria()), (6, measures())):
        for number, cells in found.items():
            assert len(cells) == columns, number
            assert [cell for cell in cells if cell in EMPTY] == [], number


def table_widths(text: str) -> list[set[int]]:
    """表ごとの、見出し・区切り・中身の行の欄の数。違うと、GitHub は表として見せない。"""
    blocks = re.findall(r"(?:^\|.*\n)+", text + "\n", re.MULTILINE)
    return [{len(re.findall(r"(?<!\\)\|", line)) for line in block.splitlines()} for block in blocks]


@pytest.mark.parametrize("path", sorted(STANDARD.glob("*.md")), ids=lambda path: path.stem)
def test_tables_have_the_same_number_of_columns(path: Path) -> None:
    widths = table_widths(path.read_text(encoding="utf-8"))
    assert [index for index, found in enumerate(widths, 1) if len(found) != 1] == []


def test_broken_table_is_found() -> None:
    assert table_widths("| a | b c |\n| --- | --- | --- |\n") == [{3, 4}]


def test_part_is_responsible_for_the_requirement() -> None:
    """部品の要求に書いた SWR と、02 の表でその部品が受け持つ安全の要求が、同じ。"""
    known = parts()
    safety = {number for number, cells in requirements().items() if cells[3] != "—"}
    for part, swrs in known.items():
        written = {n for cells in technical().values() if cells[1] == part for n in numbers(cells[4])}
        assert written >= swrs & safety, part
    for number, cells in technical().items():
        assert cells[1] in known, number
        assert set(numbers(cells[4])) <= known[cells[1]], number


def test_asil_is_the_highest_of_its_goals() -> None:
    for number, cells in functional().items():
        assert cells[2] == highest([goals()[goal][1] for goal in ids(cells[1], "SG")]), number


@pytest.mark.parametrize("broken", ["要求", "上位", "時間", "ソフトの要求", "気づき方", "時間の書き方"])
def test_broken_concept_is_found(broken: str) -> None:
    fsr, tsr = functional(), technical()
    if broken == "要求":
        fsr = {number: cells for number, cells in fsr.items() if "SG-002" not in cells[1]}
    elif broken == "上位":
        tsr["TSR-001"][0] = ""
    elif broken == "時間":
        tsr["TSR-001"][3] = "9,000 ms"
    elif broken == "気づき方":
        fsr["FSR-001"][3] = "なし"
    elif broken == "時間の書き方":
        tsr["TSR-002"][3] = "0.2 秒"
    else:
        tsr["TSR-001"][4] = tsr["TSR-001"][4].replace("SWR-006", "")
        tsr = {
            n: [*c[:4], c[4].replace("SWR-006", "")] if c[1] == "SmartUnlock" else c for n, c in tsr.items()
        }
    assert problems(fsr, tsr)


def test_every_goal_has_criteria_and_real_tests() -> None:
    assert criteria().keys() == goals().keys()
    code = "".join(path.read_text(encoding="utf-8") for path in ROOT.glob("tests/integration/test_*.py"))
    for goal, cells in criteria().items():
        names = re.findall(r"`(test_\w+)`", cells[2])
        assert names or "果たせない" in cells[1], goal
        assert [name for name in names if f"def {name}(" not in code] == [], goal


def test_unguarded_goal_has_a_decision_for_every_measure() -> None:
    """守りのない目標は、減らす手ごとに、採否・理由・決めた日がある。守りが欠けた目標は、基準にもそう書く。"""
    unguarded = {
        goal for cells in functional().values() if UNGUARDED in cells[9] for goal in ids(cells[1], "SG")
    }
    assert "SG-002" in unguarded
    for goal in unguarded:
        assert "果たせない" in criteria()[goal][1], goal
    for number, cells in measures().items():
        assert re.match("採る|採らない|バックログ", cells[3]), number
        assert re.search(r"オーナー.*20\d\d-\d\d-\d\d", cells[5]), number


def test_diagram_has_the_same_links() -> None:
    """図の、目標と車の要求のつながりが、表と同じ。"""
    figure = section("機能安全の構想")
    boxes = dict(re.findall(r'^ +(\w+)\["((?:SG|FSR)-\d{3})', figure, re.MULTILINE))
    drawn = {(boxes[goal], boxes[number]) for goal, number in re.findall(r"(\w+) --> (\w+)", figure)}
    assert drawn == {(goal, number) for number, cells in functional().items() for goal in ids(cells[1], "SG")}


def test_diagram_colors_match_who_is_responsible() -> None:
    """図の色：青＝対象の中、灰＝対象の外、赤＝守りなし。"""
    for number, color in re.findall(r'"(FSR-\d{3})[^"]*"\]:::(\w+)', section("機能安全の構想")):
        owner = functional()[number][9]
        wanted = "ng" if UNGUARDED in owner else "base" if OUTSIDE in owner else "main"
        assert color == wanted, number


def test_times_match_goals_and_configuration() -> None:
    """06 の目標ごとの時間と、設定の期限が、この文書の数と同じ。"""
    for goal, number in (("SG-001", "FSR-002"), ("SG-004", "FSR-003")):
        allowed, now = (float(chains()[goal][column].split(" 秒")[0]) for column in (2, 3))
        assert allowed * 1000 == milliseconds(times()[number][2]), goal
        assert abs(now * 1000 - milliseconds(times()[number][1])) <= 10, goal
    text = (ROOT / "config/system.yaml").read_text(encoding="utf-8")
    assert yaml.safe_load(text)["tick_ms"] == milliseconds(technical()["TSR-001"][3])
    ages = {name: int(age) for name, age in re.findall(r"name: (\w+), .*max_age_ms: (\d+)", text)}
    written = {
        "DoorInput": "TSR-002",
        "LockInput": "TSR-036",
        "VehicleSpeed": "TSR-007",
        "SpeedInput": "TSR-029",
    }
    assert ages == {name: milliseconds(technical()[number][3]) for name, number in written.items()}
    waits = {int(wait) for wait in re.findall(r"timeout_ms: (\d+)", text)}
    assert waits == {milliseconds(technical()[number][3]) for number in ("TSR-005", "TSR-025")}


def test_nothing_is_left_for_this_issue() -> None:
    """構想を作る作業項目で決める、と書いたままの所がない。"""
    for path in STANDARD.glob("*.md"):
        text = path.read_text(encoding="utf-8")
        assert re.findall(r"DTE-81 で(?:決め|見直す|作る|行う)[^。|]*", text) == [], path.name


def test_residual_risks_leave_no_open_decision() -> None:
    """残るリスクに、「〜と一緒に決める」のような、決めていないままの文がない。"""
    text = (STANDARD / "06-safety-and-security.md").read_text(encoding="utf-8")
    assert re.findall(r"[^。|]*(?:一緒に|あとで|まだ)決め[^。|]*", text.split("## 残るリスク")[1]) == []


@pytest.mark.parametrize(
    ("goal", "issues"),
    [
        ("SG-001", {"DTE-88"}),
        ("SG-004", {"DTE-88"}),
    ],
)
def test_criteria_say_when_the_goal_is_not_met(goal: str, issues: set[str]) -> None:
    """出力の詰まり・入力の途切れ・大量のフレームを直すまで、基準に「果たせない」と書く。"""
    unmet = re.search(r"\*\*(.*?果たせない)\*\*", criteria()[goal][1])
    assert unmet, goal
    assert set(re.findall(r"DTE-\d+", unmet[1])) == issues


def test_hazard_named_in_a_requirement_reaches_its_goal() -> None:
    """車の要求に書いた危険な出来事（HE）の目標が、その要求の目標に入っている。"""
    wanted = {hazard: cells[-1] for hazard, cells in events().items()}
    found = [
        (number, hazard, wanted[hazard] in cells[1])
        for number, cells in functional().items()
        for hazard in re.findall(r"HE-\d{3}", cells[0])
    ]
    assert found
    assert [link for link in found if not link[2]] == []


def test_old_key_requirement_is_safety_related() -> None:
    """替える前の鍵を断る要求（SWR-033）が、それを守る2つの部品と、安全の目標につながっている。"""
    for number in ("TSR-009", "TSR-013"):
        assert "SWR-033" in ids(technical()[number][4], "SWR"), number
    assert ids(requirements()["SWR-033"][3], "SG") == ids(functional()["FSR-004"][1], "SG")


def test_second_request_is_described_as_the_code_does() -> None:
    """待っている間の2回目の要求でも、解錠を決める。「状態が変わるときだけ」と書くと、コードと違う。"""
    for text in (functional()["FSR-017"][4], technical()["TSR-027"][2]):
        assert "解錠を1つ決める" in text
        assert "状態が変わるときだけ" not in text


def test_no_claim_of_conformity() -> None:
    text = FILE.read_text(encoding="utf-8")
    assert re.findall("準拠(?:した|している|済み)(?!」)", text) == []
