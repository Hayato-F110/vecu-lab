"""市販車の一覧：車種の抜け・ページの書き忘れ・数の誤りと、今のシステムの入出力との食い違い。

説明書の原文とは比べられない（著作権があり、リポジトリに置かないため）。
"""

import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
LIST = ROOT / "docs/vehicle-functions.md"
CONFIG = ROOT / "config/system.yaml"
# 表の先頭の列：メーカー・車種・年式の目安
HEAD = 3
# 説明書の版の表が1つと、入力・出力・機能の表が8つ
TABLES = 9
NOT_FOUND = "—"
PAGE = re.compile(r"（\d+")

Table = list[list[str]]


def read(path: Path) -> str:
    return path.read_text(encoding="utf-8")


def tables(text: str) -> list[Table]:
    """「メーカー」で始まる表。区切りの行は除く。"""
    blocks = re.findall(r"^\| メーカー \|.*\n(?:\|.*\n)+", text, re.MULTILINE)
    rows = [[line.strip("|").split("|") for line in block.splitlines()] for block in blocks]
    return [[[cell.strip() for cell in row] for row in table if "---" not in row[0]] for table in rows]


def table_problems(table: Table, cars: Table) -> list[str]:
    """1つの表の、車種・ページ・数の誤り。"""
    title, *body = table
    rows, count = body[:-2], body[-1]
    found = [] if [row[:HEAD] for row in rows] == cars else [f"{title[HEAD]}：車種か年式が、2章の表と違う"]
    for column in range(HEAD, len(title)):
        cells = [row[column] for row in rows]
        found += [
            f"{title[column]}：ページがない「{c}」" for c in cells if c != NOT_FOUND and not PAGE.search(c)
        ]
        if count[column] != str(sum(c != NOT_FOUND for c in cells)):
            found.append(f"{title[column]}：車種の数が違う")
    return found


def problems(text: str, config: str) -> list[str]:
    source, *lists = tables(text)
    cars = [row[:HEAD] for row in source[1:]]
    found = [p for table in lists for p in table_problems(table, cars)]
    names = set(re.findall(r"\bio: (\w+)", config))
    written = set(re.findall(r"`([a-z]+_[a-z_]+)`", text))
    found += [f"{n}：一覧にない入出力" for n in sorted(names - written)]
    return found + [f"{n}：設定にない入出力" for n in sorted(written - names)]


def changed(old: str, new: str) -> list[str]:
    """一覧の1か所を書き替えたときに見つかる誤り。"""
    text = read(LIST)
    assert old in text
    return problems(text.replace(old, new, 1), read(CONFIG))


def test_list_is_consistent() -> None:
    assert len(tables(read(LIST))) == TABLES
    assert problems(read(LIST), read(CONFIG)) == []


def test_finds_a_missing_page() -> None:
    assert "機械の鍵：ページがない「○」" in changed("○（146）", "○")


def test_finds_a_wrong_count() -> None:
    assert "機械の鍵：車種の数が違う" in changed("○（146）", NOT_FOUND)


def test_finds_a_different_model_year() -> None:
    row = "| ホンダ | ACCORD | 2026年1月 | ○（145）"
    assert changed(row, row.replace("1月", "2月")) == ["キーのボタン：車種か年式が、2章の表と違う"]


def test_finds_a_renamed_signal() -> None:
    assert changed("`door_state`", "`door_states`") == [
        "door_state：一覧にない入出力",
        "door_states：設定にない入出力",
    ]
