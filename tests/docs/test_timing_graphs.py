"""docs/timing.md のグラフの値が、同じ文書の表の値と同じか。"""

import re
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[2]
TEXT = (ROOT / "docs/timing.md").read_text(encoding="utf-8")
OWN_MEDIAN, OWN_MAX, RTOS_MEDIAN = 2, 4, 6  # 結果の表の列（0 は処理の名前）
DISK_MEDIAN, MEMORY_MEDIAN = 2, 4  # 置き場所を替えた表の列

# グラフの題名 → 棒の順に、（表の節、行の始まりの列、値の列）
KEY, SAVE = "（内訳）鍵の書き込み", "（裏）カウンターの保存"
CYCLE, FRAME, HANDOVER = "1周期の全体", "受信の1フレーム", "保存のあとの受け渡し"
PLACES = "## 重い処理の上位と理由"
CHARTS = {
    "最大の時間（ecu_a、自作の OS の版）": [
        ("### ecu_a", [name], OWN_MAX) for name in (FRAME, HANDOVER, KEY, CYCLE, SAVE)
    ],
    "1周期の全体の、中央の時間": [
        ("### ecu_a", [CYCLE], OWN_MEDIAN),
        ("### ecu_a", [CYCLE], RTOS_MEDIAN),
        ("### ecu_b", [CYCLE], OWN_MEDIAN),
        ("### ecu_b", [CYCLE], RTOS_MEDIAN),
    ],
    "鍵の書き込みの、中央の時間": [
        (PLACES, ["鍵の書き込み", "ecu_a"], DISK_MEDIAN),
        (PLACES, ["鍵の書き込み", "ecu_a"], MEMORY_MEDIAN),
        (PLACES, ["鍵の書き込み", "ecu_b"], DISK_MEDIAN),
        (PLACES, ["鍵の書き込み", "ecu_b"], MEMORY_MEDIAN),
    ],
}


def cell(heading: str, start: list[str], column: int) -> str:
    """見出しの節の表から、始まりの列が start の行の値を1つ取り出す。"""
    section = re.split(r"^##", TEXT.split(f"\n{heading}\n", 1)[1], maxsplit=1, flags=re.MULTILINE)[0]
    rows = [
        [c.strip() for c in line.strip("|").split("|")] for line in section.splitlines() if line[:1] == "|"
    ]
    found = [row for row in rows if row[: len(start)] == start]
    assert len(found) == 1, (heading, start)
    return found[0][column]


def chart(title: str) -> str:
    found = [b for b in re.findall(r"^```mermaid\n(.*?)^```$", TEXT, re.M | re.S) if f'title "{title}' in b]
    assert len(found) == 1, title
    return found[0]


@pytest.mark.parametrize("title", CHARTS)
def test_bars_match_the_table(title: str) -> None:
    bars = re.findall(r"^ *bar \[(.*)\]$", chart(title), re.MULTILINE)
    assert [bar.split(", ") for bar in bars] == [[cell(*place) for place in CHARTS[title]]]


def test_every_chart_is_compared() -> None:
    assert len(re.findall(r"^xychart-beta", TEXT, re.MULTILINE)) == len(CHARTS)
