"""標準と規格の対応表（docs/standard-mapping/）に、抜け・切れた場所・合わない数がないことを確かめる。

判定そのものの正しさは、ここでは確かめられない（人が、書いた場所を読んで決める）。
"""

import csv
import re
from collections import Counter
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[2]
FOLDER = ROOT / "docs/standard-mapping"
LIST = ROOT / "docs/reference/requirements"
STANDARD = ROOT / "docs/standard"
NAMES = ["iso-sae-21434", "automotive-spice"]
VERDICTS = ["満たす", "一部", "足りない", "対象外"]
OUT = "対象外"
# 点数の合計 → 攻撃のしやすさ（この値より小さければ）。標準の 06 の表と同じ
EASE = [(14, "高"), (20, "中"), (25, "低"), (1000, "とても低い")]
IMPACT = ["無視できる", "中くらい", "大きい", "重大"]
RISK = {
    "無視できる": {"とても低い": 1, "低": 1, "中": 1, "高": 1},
    "中くらい": {"とても低い": 1, "低": 2, "中": 2, "高": 3},
    "大きい": {"とても低い": 1, "低": 2, "中": 3, "高": 4},
    "重大": {"とても低い": 2, "低": 3, "中": 4, "高": 5},
}


def read(path: Path) -> list[dict[str, str]]:
    with path.open(encoding="utf-8", newline="") as file:
        return list(csv.DictReader(file))


def anchors(path: Path) -> set[str]:
    """GitHub が見出しに付ける、リンクの名前。"""
    heads = re.findall(r"^#{1,6} (.+)$", path.read_text(encoding="utf-8"), re.MULTILINE)
    return {re.sub(r"[^\w\- ]", "", head.strip().lower()).replace(" ", "-") for head in heads}


def is_there(place: str) -> bool:
    name, _, anchor = place.partition("#")
    path = ROOT / name
    return path.is_file() and (not anchor or anchor in anchors(path))


def table(text: str, first: str) -> list[list[str]]:
    """1つ目の欄が first に合う、表の行。"""
    lines = [line.strip().strip("|").split("|") for line in text.splitlines() if line.startswith("| ")]
    return [cells for line in lines if re.fullmatch(first, (cells := [cell.strip() for cell in line])[0])]


@pytest.mark.parametrize("name", NAMES)
def test_every_requirement_has_one_row(name: str) -> None:
    wanted = [(row["番号"], row["内容"]) for row in read(LIST / f"{name}.csv")]
    assert wanted
    assert [(row["番号"], row["内容"]) for row in read(FOLDER / f"{name}.csv")] == wanted


@pytest.mark.parametrize("name", NAMES)
def test_every_row_has_verdict_place_and_reason(name: str) -> None:
    for row in read(FOLDER / f"{name}.csv"):
        assert row["判定"] in VERDICTS, row
        assert row["満たし方・理由"], row
        assert bool(row["標準の記載箇所"]) == (row["判定"] != OUT), row


@pytest.mark.parametrize("name", NAMES)
def test_every_place_exists(name: str) -> None:
    places = {row["標準の記載箇所"] for row in read(FOLDER / f"{name}.csv")} - {""}
    assert [place for place in sorted(places) if not is_there(place)] == []


def test_broken_place_is_found() -> None:
    """上のテストの、見つける側が働いていること。"""
    assert is_there("docs/standard/06-safety-and-security.md#残るリスク")
    assert not is_there("docs/standard/06-safety-and-security.md#ない見出し")
    assert not is_there("docs/standard/ないファイル.md")


@pytest.mark.parametrize("name", NAMES)
def test_counts_in_readme_are_the_real_ones(name: str) -> None:
    rows = read(FOLDER / f"{name}.csv")
    count = Counter(row["判定"] for row in rows)
    text = (FOLDER / "README.md").read_text(encoding="utf-8")
    (cells,) = table(text, rf"\[[^\]]+\]\({name}\.csv\)")
    assert [int(cell) for cell in cells[1:6]] == [len(rows), *(count[verdict] for verdict in VERDICTS)]


def test_what_is_missing_is_explained_in_readme() -> None:
    text = (FOLDER / "README.md").read_text(encoding="utf-8")
    missing = [
        row["番号"] for name in NAMES for row in read(FOLDER / f"{name}.csv") if row["判定"] == "足りない"
    ]
    assert [number for number in missing if number not in text] == []


def test_readme_says_it_is_a_self_assessment() -> None:
    text = (FOLDER / "README.md").read_text(encoding="utf-8")
    assert "自己評価" in text
    assert "準拠していることを意味しない" in text
    files = [text, *((FOLDER / f"{name}.csv").read_text(encoding="utf-8") for name in NAMES)]
    claims = re.compile(r"(?:準拠し(?:た|ている)|認証を(?:受けた|取得))(?!ことを意味しない|と|わけ)")
    assert [found for file in files for found in claims.findall(file)] == []


def test_test_names_in_the_standard_exist() -> None:
    """要求と脅威の表に書いたテストの名前が、本当にある（名前を変えたときの、書き忘れに気づく）。"""
    paths = [path for path in (ROOT / "tests").rglob("*") if path.suffix in (".py", ".c", ".h")]
    names = {path.name for path in paths} | {path.stem for path in paths}
    for path in paths:
        names |= set(re.findall(r"\b\w+", path.read_text(encoding="utf-8")))
    for name in ("02-requirements.md", "06-safety-and-security.md"):
        text = (STANDARD / name).read_text(encoding="utf-8")
        written = set(re.findall(r"`((?:test_|SWR\d{3}_)[\w.]*\*?)`", text))
        assert written
        lost = [
            word
            for word in sorted(written)
            if not (any(n.startswith(word[:-1]) for n in names) if word.endswith("*") else word in names)
        ]
        assert lost == [], name


def test_risk_values_follow_the_scores() -> None:
    """脅威ごとの、影響・攻撃のしやすさ・リスクの値が、点数と表から計算した値と同じ。"""
    text = (STANDARD / "06-safety-and-security.md").read_text(encoding="utf-8")
    threats = {cells[0] for cells in table(text, r"TS-\d{3}")}
    impacts = {cells[0]: cells[1:] for cells in table(text, r"TS-\d{3}") if cells[1] in IMPACT}
    scores = {cells[0]: cells[1:] for cells in table(text, r"TS-\d{3}") if cells[1].isdecimal()}
    assert threats == impacts.keys() == scores.keys()
    for threat, (*four, worst, _) in impacts.items():
        assert worst == max(four, key=IMPACT.index), threat
        *five, total, ease, risk = scores[threat][:8]
        assert int(total) == sum(map(int, five)), threat
        assert ease == next(name for limit, name in EASE if int(total) < limit), threat
        assert int(risk) == RISK[worst][ease], threat
