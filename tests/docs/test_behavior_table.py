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
        ["ロック", "待ち", "アンロックのまま"],
        ["15 km/h 未満", "15 km/h 以上", "分からない"],
        DOOR,
        ["なし", "あり"],
        ["はい", "いいえ"],
    ],
    "6": [["ACC・ON", "分からない"], SPEED],
    "7": [["なし", "あり"], SWITCH, ["はい", "いいえ"], ["まだ", "たった"], SPEED],
}


def rows(text: str, chapter: str) -> list[tuple[str, list[str]]]:
    """章の表の、決まりの番号と、残りの全部の列。同じ番号の行も、1つずつ返す。"""
    body = text.split(f"\n## {chapter}. ")[1].split("\n## ")[0]
    found = re.findall(r"^\| ([A-Z]\d+) \| (.+) \|$", body, re.MULTILINE)
    return [(name, cells.split(" | ")) for name, cells in found]


def rules(text: str, chapter: str) -> list[tuple[str, list[str]]]:
    """決まりの番号と、条件の列だけ。"""
    return [(name, cells[: len(CONDITIONS[chapter])]) for name, cells in rows(text, chapter)]


def outcome(text: str, chapter: str) -> list[tuple[str, str, str]]:
    """決まりの番号と、動きと、次の状態。"""
    width = len(CONDITIONS[chapter])
    return [(name, cells[width], cells[width + 1]) for name, cells in rows(text, chapter)]


def problems(text: str) -> list[str]:
    """知らない値と、当てはまる行が1つでない組み合わせ。"""
    found = []
    for chapter, columns in CONDITIONS.items():
        table = rules(text, chapter)
        names = [name for name, _ in table]
        found += [f"{name}：同じ番号の行が2つある" for name in {*names} if names.count(name) > 1]
        for name, cells in table:
            for cell, values in zip(cells, columns, strict=True):
                found += [f"{name}：知らない値「{v}」" for v in cell.split("／") if v not in [*values, ANY]]
        for case in product(*columns):
            hits = [
                name
                for name, cells in table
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


def test_finds_a_repeated_row() -> None:
    row = "| U1 | ACC・ON | どれでも | どれでも | アンロックする | 待ち | — | 決定 |\n"
    assert "U1：同じ番号の行が2つある" in changed("| U1 | OFF |", row + "| U1 | OFF |")


def unsafe(text: str) -> list[str]:
    """安全の目標に反する決まり。走行中と分かるのに開ける、閉まっていると分からないドアをロックする。"""
    found = []
    for chapter, columns in CONDITIONS.items():
        for (name, cells), (_, action, _) in zip(rules(text, chapter), outcome(text, chapter), strict=True):
            for cell, values in zip(cells, columns, strict=True):
                moving = values is SPEED and not {"5 km/h 以上", ANY}.isdisjoint(cell.split("／"))
                if action.startswith("アンロックする") and moving:
                    found.append(f"{name}：走行中に開ける")
                if action.startswith("ロックする") and values is DOOR and cell != "閉":
                    found.append(f"{name}：閉と分からないドアをロックする")
            if chapter == "2" and action.startswith("アンロックする") and cells[0] != "OFF":
                found.append(f"{name}：OFF でないのに、キーで開ける")
    return found


def test_actions_keep_safety_goals() -> None:
    assert unsafe(TABLE.read_text(encoding="utf-8")) == []


def test_finds_unsafe_actions() -> None:
    text = TABLE.read_text(encoding="utf-8")
    changes = [
        ("| U4 | ACC・ON | どれでも | どれでも |", "断る", "アンロックする"),
        ("| E2 | ACC・ON | 5 km/h 以上 |", "しない", "アンロックする"),
        ("| 開／分からない |", "断る", "ロックする"),
    ]
    for row, old, new in changes:
        assert text.count(f"{row} {old} |") == 1
        assert unsafe(text.replace(f"{row} {old} |", f"{row} {new} |"))


# 図の状態の名前 → 表の「次の状態」の書き方
STATES = {"Hold": "アンロックのまま", "Locked": "ロック", "Wait": "待ち"}


def arrows(text: str) -> tuple[set[tuple[str, str]], set[tuple[str, str]]]:
    """図の矢印と、表の動きから決まる矢印。「待ち」の章だけは、待ちから移る。"""
    drawn = set(re.findall(r"^    (\w+) --> (\w+):", text, re.MULTILINE))
    needed = set()
    for chapter in CONDITIONS:
        for _, _, after in outcome(text, chapter):
            for state, name in STATES.items():
                if name in after.split("。")[0]:
                    sources = ["Wait"] if chapter == "4" else STATES
                    needed |= {(source, state) for source in sources if source != state}
    return drawn, needed


def test_diagram_has_every_arrow() -> None:
    drawn, needed = arrows(TABLE.read_text(encoding="utf-8"))
    assert drawn == needed


def test_finds_a_missing_arrow() -> None:
    text = TABLE.read_text(encoding="utf-8").replace("    Locked --> Hold:", "    Locked --> Locked:")
    drawn, needed = arrows(text)
    assert drawn != needed


def test_every_command_says_when_to_stop_trying() -> None:
    """錠へ指示を出す決まりの全部に、出し直しをやめる条件がある。"""
    text = TABLE.read_text(encoding="utf-8")
    table = text.split("\n### 出し直し\n")[1].split("\n## ")[0]
    written = {
        name for cell in re.findall(r"^\| ([A-Z]\d.*?) \|", table, re.MULTILINE) for name in cell.split("・")
    }
    commands = {
        name
        for chapter in CONDITIONS
        for name, action, _ in outcome(text, chapter)
        if action.startswith(("アンロックする", "ロックする"))
    }
    assert written == commands
