"""条件と動きの表：値の全部の組み合わせが、ちょうど1行に当てはまるか。"""

import re
from itertools import product
from pathlib import Path

TABLE = Path(__file__).resolve().parents[2] / "docs/behavior-table.md"
ANY = "どれでも"
SWITCH = ["OFF", "ACC・ON", "分からない"]
SPEED = ["5 km/h 未満", "5 km/h 以上", "分からない"]
DOOR = ["閉", "開", "分からない"]
# 章の番号 → 条件の列ごとの、取り得る値
CONDITIONS = {
    "2": [SWITCH, SPEED, ["はい", "いいえ"]],
    "3": [SWITCH, SPEED, DOOR],
    "4": [DOOR, SWITCH, ["まだ", "たった"]],
    "5": [
        ["ロック", "アンロック", "分からない"],
        ["15 km/h 未満", "15 km/h 以上", "分からない"],
        DOOR,
        ["なし", "あり"],
    ],
    "6": [["ACC・ON", "分からない"], SPEED],
    "7": [["なし", "感じた", "分からない"], SWITCH, ["まだ", "たった"], SPEED],
}


def rules(text: str, chapter: str) -> dict[str, list[str]]:
    """章の表の、決まりの番号 → 条件の列。"""
    body = text.split(f"\n## {chapter}. ")[1].split("\n## ")[0]
    rows = re.findall(r"^\| ([A-Z]\d+) \| (.+) \|$", body, re.MULTILINE)
    return {name: cells.split(" | ")[: len(CONDITIONS[chapter])] for name, cells in rows}


def problems(text: str) -> list[str]:
    """知らない値と、当てはまる行が1つでない組み合わせ。"""
    found = []
    for chapter, columns in CONDITIONS.items():
        table = rules(text, chapter)
        for name, cells in table.items():
            for cell, values in zip(cells, columns, strict=True):
                found += [f"{name}：知らない値「{v}」" for v in cell.split("／") if v not in [*values, ANY]]
        for case in product(*columns):
            hits = [
                name
                for name, cells in table.items()
                if all(
                    ANY == cell or value in cell.split("／") for cell, value in zip(cells, case, strict=True)
                )
            ]
            if len(hits) != 1:
                found.append(f"{chapter}章の{case}：当てはまる行が {hits}")
    return found


def changed(old: str, new: str) -> list[str]:
    text = TABLE.read_text(encoding="utf-8")
    assert text.count(old) == 1
    return problems(text.replace(old, new))


def test_every_case_has_one_rule() -> None:
    assert problems(TABLE.read_text(encoding="utf-8")) == []


def test_finds_a_missing_case() -> None:
    assert changed(
        "| L2 | OFF | 5 km/h 未満／分からない | 開／分からない |",
        "| L2 | OFF | 5 km/h 未満／分からない | 開 |",
    )


def test_finds_an_overlap() -> None:
    assert changed("| E2 | ACC・ON | 5 km/h 以上 |", "| E2 | ACC・ON | どれでも |")


def test_finds_an_unknown_value() -> None:
    assert "U4：知らない値「ON」" in changed("| U4 | ACC・ON |", "| U4 | ON |")
