"""入出力の一覧表：今のシステムの信号の名前・値・番号・ECU が、正本の設定と同じか。"""

import re
from pathlib import Path
from typing import Any

import pytest
import yaml

ROOT = Path(__file__).resolve().parents[2]
LIST = ROOT / "docs/io-list.md"
CONFIG = ROOT / "config/system.yaml"
SIGNAL = re.compile(r"^\| `(\w+)` \| [^|]+ \| (ecu_\w) \| ([^|]+) \|", re.MULTILINE)
VALUE = re.compile(r"`(\w+)`=(\d+)")
RANGE = re.compile(r"(\d+)〜(\d+)")

Signal = tuple[str, str, dict[str, int], tuple[int, int] | None]


def written(text: str) -> dict[str, Signal]:
    """文書の2章。信号の名前 →（向き、ECU、値、数の範囲）。同じ名前の行が2つあれば落ちる。"""
    chapter = text.split("\n## 2. ")[1].split("\n## 3. ")[0]
    found: dict[str, Signal] = {}
    for direction, part in zip(("in", "out"), chapter.split("\n### ")[1:], strict=True):
        for name, ecu, cell in SIGNAL.findall(part):
            assert name not in found, f"{name} の行が2つある"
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


def test_finds_a_repeated_row() -> None:
    text = read_list()
    row = next(line for line in text.splitlines() if line.startswith("| `lock_state`"))
    with pytest.raises(AssertionError, match="lock_state の行が2つある"):
        written(text.replace(row, row.replace("`LOCKED`=0", "`LOCKED`=7") + "\n" + row))


def test_bad_number_becomes_unknown_where_config_has_unknown() -> None:
    """表にない数字を「分からない」にすると書いた入力は、設定に「分からない」の値がある入力と同じ。"""
    sentence = read_list().split("`key_input` は捨てる。")[1].split("は、**前の値を使い続けず")[0]
    unknown = {n for n, (way, _, values, _) in read_config().items() if way == "in" and "UNKNOWN" in values}
    assert set(re.findall(r"`(\w+)`", sentence)) == unknown
