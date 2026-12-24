"""リファクタリングの結果の表（docs/refactoring-*.md）に、抜けと、進み具合の表との食い違いがないことを確かめる。"""

import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PAGE = next((ROOT / "docs").glob("refactoring-*.md"))
CERT = (
    "ARR30 ARR38 INT30 INT31 INT32 INT34 ERR33 ERR34 POS54 EXP33 EXP34 MSC06 STR31 STR32 FIO47 FIO42".split()
)


def section(title: str) -> str:
    """見出しの下の文。次の、同じ深さか、より浅い見出しで終わる。"""
    text = PAGE.read_text(encoding="utf-8")
    level = title.split(" ")[0]
    start = re.search(rf"^{re.escape(title)}.*$", text, re.MULTILINE)
    assert start, f"見出しがない：{title}"
    rest = text[start.end() :]
    end = re.search(rf"^#{{1,{len(level)}}} ", rest, re.MULTILINE)
    return rest[: end.start()] if end else rest


def rows(text: str) -> list[list[str]]:
    """表の行。見出しと区切りの行も入る。"""
    lines = [line for line in text.splitlines() if line.startswith("|")]
    return [[cell.strip() for cell in line.strip("|").split("|")] for line in lines]


def planned() -> set[tuple[str, str]]:
    """必ず見る組み合わせ（PR、観点の番号）。"""
    return {
        (pr, row[0].split()[0])
        for row in rows(section("## PR と観点の組み合わせ"))
        if re.match(r"[0-9]", row[0])
        for pr, mark in zip("①②③④", row[1:5], strict=True)
        if mark == "○"
    }


def progress() -> dict[tuple[str, str], str]:
    """進み具合の表の印。"""
    return {
        (row[0], number): mark
        for row in rows(section("## 進み具合"))
        if row[0] in tuple("①②③④")
        for number, mark in re.findall(r"(\d+)([✅△✗])", row[3])
    }


def test_progress_covers_every_combination() -> None:
    assert len(planned()) == 58
    assert set(progress()) == planned()


def test_progress_counts_are_right() -> None:
    marks = progress()
    for row in rows(section("## 進み具合")):
        if row[0] in tuple("①②③④"):
            own = [mark for (pr, _), mark in marks.items() if pr == row[0]]
            assert row[4].startswith(f"{own.count('✅')}/{len(own)}（")
    done = [*marks.values()].count("✅")
    assert f"**{done}/{len(marks)}（" in section("## 進み具合")


def test_finished_combinations_have_one_result() -> None:
    found = [(row[0], row[1].split()[0]) for row in rows(section("## 結果")) if row[0] in tuple("①②③④")]
    assert len(found) == len(set(found)), "同じ組み合わせの行が2つある"
    assert set(found) == {pair for pair, mark in progress().items() if mark == "✅"}
    for row in rows(section("## 結果")):
        assert all(row), f"空の欄がある：{row}"


def test_cert_c_rules_are_all_checked_for_generated_code() -> None:
    table = rows(section("### CERT C の16個（生成した C）"))[2:]
    assert [row[0] for row in table] == [f"{name}-C" for name in CERT]
    assert all(len(row) == 4 and all(row) for row in table)
