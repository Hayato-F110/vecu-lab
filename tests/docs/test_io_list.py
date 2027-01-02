"""入出力の一覧表：今のシステムの信号の名前・値・番号・ECU が、正本の設定と同じか。"""

import re
from pathlib import Path
from typing import Any

import yaml

ROOT = Path(__file__).resolve().parents[2]
LIST = ROOT / "docs/io-list.md"
CONFIG = ROOT / "config/system.yaml"
SIGNAL = re.compile(r"^\| `(\w+)` \| [^|]+ \| (ecu_\w) \| ([^|]+) \|", re.MULTILINE)
VALUE = re.compile(r"`(\w+)`=(\d+)")
RANGE = re.compile(r"(\d+)〜(\d+)")

Signal = tuple[str, str, dict[str, int], tuple[int, int] | None]


def written(text: str) -> dict[str, Signal]:
    """文書の2章。信号の名前 →（向き、ECU、値、数の範囲）。"""
    chapter = text.split("\n## 2. ")[1].split("\n## 3. ")[0]
    found: dict[str, Signal] = {}
    for direction, part in zip(("in", "out"), chapter.split("\n### ")[1:], strict=True):
        for name, ecu, cell in SIGNAL.findall(part):
            limits = RANGE.search(cell)
            values = {key: int(number) for key, number in VALUE.findall(cell)}
            found[name] = (direction, ecu, values, (int(limits[1]), int(limits[2])) if limits else None)
    return found


def configured(system: dict[str, Any]) -> dict[str, Signal]:
    """正本の設定の、外とつながる信号。"""
    types = {t["name"]: t for t in system["types"]}
    found: dict[str, Signal] = {}
    for ecu, body in system["ecus"].items():
        for port in [p for swc in body["swcs"] for p in swc["ports"] if "io" in p]:
            kind = types[port["type"]]
            limits = (kind["range"]["min"], kind["range"]["max"]) if "range" in kind else None
            found[port["io"]] = (port["direction"], ecu, kind["values"], limits)
    return found


def read_list() -> str:
    return LIST.read_text(encoding="utf-8")


def read_config() -> dict[str, Signal]:
    return configured(yaml.safe_load(CONFIG.read_text(encoding="utf-8")))


def test_list_matches_config() -> None:
    assert written(read_list()) == read_config()


def test_finds_every_kind_of_difference() -> None:
    """名前・番号・範囲・ECU・行の抜けの、どれを変えても見つかる。"""
    text = read_list()
    row = next(line for line in text.splitlines() if line.startswith("| `lock_state`"))
    changes = [
        ("`door_state` |", "`door_states` |"),
        ("`OPEN`=1", "`OPEN`=2"),
        ("0〜250", "0〜251"),
        ("施錠されている・解錠されている | ecu_b", "施錠されている・解錠されている | ecu_a"),
        (row + "\n", ""),
    ]
    for old, new in changes:
        assert text.count(old) == 1
        assert written(text.replace(old, new)) != read_config()
