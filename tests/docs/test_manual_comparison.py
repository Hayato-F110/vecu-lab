"""取扱説明書との突き合わせ：場面の抜けと、根拠のない判定がないか。

説明書の原文とは比べられない（著作権があり、リポジトリに置かないため）。
"""

import re
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SCENARIOS = ROOT / "docs/driver-scenarios.md"
COMPARISON = ROOT / "docs/manual-comparison.md"
RESULTS = {"同じ", "一部違う", "違う", "記載なし", "対象の外", "確かめられなかった"}
# 説明書の動きと比べた判定。どのページで比べたかが要る
NEEDS_SOURCE = {"同じ", "一部違う", "違う"}
SCENE = re.compile(r"^\| ([LNMDKFABS]\d+[ab]?) \|", re.MULTILINE)
ROW = re.compile(r"^\| ([LNMDKFABS]\d+[ab]?) \| ([^|]+) \| ([^|]+) \|", re.MULTILINE)
SOURCE = re.compile(r"^\| (R\d+) \|", re.MULTILINE)


def read(path: Path) -> str:
    return path.read_text(encoding="utf-8")


def row_problems(rows: list[tuple[str, str, str]], sources: set[str]) -> list[str]:
    """判定の言葉と、根拠の番号の誤り。"""
    found = []
    for scene, result, reason in rows:
        used = set(re.findall(r"R\d+", reason))
        if result not in RESULTS:
            found.append(f"{scene}：決めていない判定「{result}」")
        if result in NEEDS_SOURCE and not used:
            found.append(f"{scene}：根拠の番号がない")
        found += [f"{scene}：{r} が根拠の表にない" for r in sorted(used - sources)]
    return found


def count_problems(rows: list[tuple[str, str, str]], comparison: str) -> list[str]:
    """文書の先頭に書いた数と、表の数の食い違い。"""
    written = re.search(r"場面(\d+)個", comparison)
    found = []
    if written is None or int(written[1]) != len(rows):
        found.append(f"書いた場面の数が、{len(rows)} 個と違う")
    for result in sorted(RESULTS):
        total = re.search(rf"^\| {result} \| (\d+) \|", comparison, re.MULTILINE)
        actual = sum(r == result for _, r, _ in rows)
        if total is None or int(total[1]) != actual:
            found.append(f"「{result}」の数が、表の {actual} 個と違う")
    return found


def problems(scenarios: str, comparison: str) -> list[str]:
    """場面の一覧・判定・根拠の番号・数の食い違い。"""
    scenes = set(SCENE.findall(scenarios))
    rows = ROW.findall(comparison)
    counts = Counter(scene for scene, _, _ in rows)
    found = [f"{s}：判定がない" for s in sorted(scenes - counts.keys())]
    found += [f"{s}：もとの場面がない" for s in sorted(counts.keys() - scenes)]
    found += [f"{s}：判定が {n} 回ある" for s, n in counts.items() if n > 1]
    return found + row_problems(rows, set(SOURCE.findall(comparison))) + count_problems(rows, comparison)


def with_n1(line: str) -> str:
    """N1 の行を、別の行に替えた文書。"""
    text, replaced = re.subn(r"^\| N1 \|.*\n", line, read(COMPARISON), flags=re.MULTILINE)
    assert replaced == 1
    return text


def test_every_scene_has_a_result() -> None:
    assert problems(read(SCENARIOS), read(COMPARISON)) == []


def test_finds_a_missing_scene() -> None:
    assert "N1：判定がない" in problems(read(SCENARIOS), with_n1(""))


def test_finds_a_result_without_source() -> None:
    text = with_n1("| N1 | 同じ | 根拠を書き忘れた |\n")
    assert "N1：根拠の番号がない" in problems(read(SCENARIOS), text)


def test_finds_an_unknown_source() -> None:
    assert "N1：R99 が根拠の表にない" in problems(read(SCENARIOS), with_n1("| N1 | 同じ | R99 |\n"))


def test_finds_an_undefined_result() -> None:
    assert "N1：決めていない判定「たぶん同じ」" in problems(
        read(SCENARIOS), with_n1("| N1 | たぶん同じ | R1 |\n")
    )
