"""コードの先頭に説明があり、流用した先で意味の通じない番号・日付が残っていないことを確かめる。

見る場所は CHECKED。読みやすく直した所から足し、戻らないようにする。
見分け方は、tools/judge.py のものを使う。
"""

from pathlib import Path

import judge
import pytest

ROOT = Path(__file__).resolve().parents[2]
CHECKED = ("config", "tests/gen", "tools/c_rules.py", "tools/check.sh", "tools/vecugen")
SUFFIXES = {".c", ".h", ".j2", ".json", ".py", ".sh", ".txt", ".yaml"}


def sources() -> list[Path]:
    found = []
    for name in CHECKED:
        path = ROOT / name
        found += [path] if path.is_file() else [p for p in path.rglob("*") if p.suffix in SUFFIXES]
    return sorted(p for p in found if "__pycache__" not in p.parts)


def test_sources_are_found() -> None:
    names = {p.relative_to(ROOT).as_posix() for p in sources()}
    assert {"config/system.yaml", "tools/vecugen/generate.py", "tools/vecugen/templates/Rte.c.j2"} <= names


@pytest.mark.parametrize("path", sources(), ids=lambda p: p.relative_to(ROOT).as_posix())
def test_source_can_be_reused(path: Path) -> None:
    text = path.read_text(encoding="utf-8")
    assert judge.has_introduction(path.name, text), "先頭に、何をするファイルかの説明がない"
    assert list(judge.traces(path.name, text)) == []


@pytest.mark.parametrize(
    ("name", "text"),
    [
        ("a.py", "import os\n"),
        ("a.py", '"""   """\nimport os\n'),
        ("a.c", '#include "Rte.h"\n/* 説明 */\n'),
        ("a.c", "/* */\n"),
        ("a.sh", "#!/bin/sh\nset -u\n"),
        ("a.yaml", "a: 1\n"),
        ("a.json", '{"$schema": "x", "type": "object"}'),
        ("a.py", ""),
    ],
)
def test_missing_introduction_is_found(name: str, text: str) -> None:
    assert not judge.has_introduction(name, text)


@pytest.mark.parametrize(
    ("name", "text"),
    [
        ("a.py", '"""設定を読む。"""\n'),
        ("a.c", "/* 時計 */\n"),
        ("a.sh", "#!/bin/sh\n# 検査を流す\n"),
        ("a.json", '{"$schema": "x", "title": "設定の形"}'),
    ],
)
def test_introduction_is_accepted(name: str, text: str) -> None:
    assert judge.has_introduction(name, text)


@pytest.mark.parametrize(
    "line",
    [
        "# ABC-12 で直した",
        "/* PR #7 の指摘 */",
        "# 指摘 3 の直し",
        "# ABC-12で直した",
        "# 前はABC-12の形",
        "# 2020-01-31に変えた",
        "# 2020-01-31 に変えた",
        "# 期限 2020-01-31（ABC-12）",
    ],
)
def test_work_history_is_found(line: str) -> None:
    assert list(judge.traces("a.py", f"x\n{line}\n")) == [(2, line)]


@pytest.mark.parametrize(
    "line",
    [
        "/* SWR-012 再送を断る */",
        "# DEV-001",
        "/* 規約の C08-02 */",
        "# 出典：公式の一覧（2020-01-31）",
        'expires = "2020-01-31"',
        "# AES-128 の鍵",
        "# 鍵はAES-128で作る",
        "# 出典は2020-01-31に確かめた",
        "# docs/refactoring-2020-01-31.md を見る",
    ],
)
def test_lasting_references_are_kept(line: str) -> None:
    assert list(judge.traces("a.py", line)) == []
