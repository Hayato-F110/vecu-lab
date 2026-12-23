"""通っていない行と分岐の一覧（tools/coverage_gaps.py）のテスト。一覧：docs/test-plans/DTE-36.md。

入力は gcovr の JSON（--json）と、仕分けの表（docs/coverage-gaps.md）。
"""

import json
import subprocess
import sys
from pathlib import Path
from typing import Any

import pytest

ROOT = Path(__file__).resolve().parents[2]
SOURCE = ["int a;", "  if (x)", "    y();", "/* 説明 */", "z();"]
TABLE = """| ファイル | 行の文 | 仕分け | 理由 |
| --- | --- | --- | --- |
"""


def line(number: int, count: int, branches: tuple[int, ...] = (), *, noncode: bool = False) -> dict[str, Any]:
    entry = {"line_number": number, "count": count, "branches": [{"count": n} for n in branches]}
    return {**entry, "gcovr/noncode": True} if noncode else entry


def report(
    tmp_path: Path, lines: list[dict[str, Any]] | str, table: str = ""
) -> subprocess.CompletedProcess[str]:
    """架空の1ファイルの結果を渡して流す。lines が文字なら、JSON の代わりにそのまま書く。"""
    (tmp_path / "bsw").mkdir()
    (tmp_path / "bsw/a.c").write_text("\n".join(SOURCE) + "\n", encoding="utf-8")
    data = lines if isinstance(lines, str) else json.dumps({"files": [{"file": "bsw/a.c", "lines": lines}]})
    (tmp_path / "raw.json").write_text(data, encoding="utf-8")
    (tmp_path / "table.md").write_text(TABLE + table, encoding="utf-8")
    command = [sys.executable, "-X", "utf8", str(ROOT / "tools/coverage_gaps.py"), "raw.json", "table.md"]
    return subprocess.run(command, cwd=tmp_path, capture_output=True, encoding="utf-8", check=False)


def test_lists_missed_lines_and_branches(tmp_path: Path) -> None:
    """通っていない行と、一部だけ通った分岐が、ファイル・行・数で並ぶ。"""
    result = report(tmp_path, [line(2, 5, (5, 0)), line(3, 0)])
    assert result.returncode == 0
    assert "| bsw/a.c:2 | `if (x)` | 分岐 1/2 | 未仕分け |" in result.stdout
    assert "| bsw/a.c:3 | `y();` | 行 | 未仕分け |" in result.stdout
    assert "未仕分け：2 件" in result.stdout


def test_skips_covered_and_noncode(tmp_path: Path) -> None:
    """全部通った行と、コードでない行は出ない。"""
    result = report(tmp_path, [line(2, 5, (4, 1)), line(4, 0, noncode=True), line(5, 1)])
    assert result.returncode == 0
    assert "bsw/a.c" not in result.stdout
    assert "未仕分け：0 件" in result.stdout


def test_marks_unsorted_and_stale(tmp_path: Path) -> None:
    """仕分けは行の番号でなく文で突き合わせる。もう通っている行の仕分けが残っていれば知らせる。"""
    table = (
        "| bsw/a.c | `y();` | 通らなくてよい | 外の部品の失敗 |\n"
        "| bsw/a.c | `z();` | テストを足す | 前は通っていなかった |\n"
    )
    result = report(tmp_path, [line(3, 0), line(5, 1)], table)
    assert result.returncode == 0
    assert "| bsw/a.c:3 | `y();` | 行 | 通らなくてよい |" in result.stdout
    assert "未仕分け：0 件" in result.stdout
    assert "もう通っている：bsw/a.c `z();`" in result.stdout


@pytest.mark.parametrize("data", ["", "{}", '{"files": []}', '{"files": [{"file": "bsw/a.c"}]}', "[]"])
def test_broken_input_fails(tmp_path: Path, data: str) -> None:
    """結果が空・形が違うときは、「0件」と言わずに失敗する。"""
    result = report(tmp_path, data)
    assert result.returncode != 0
    assert "can't open file" not in result.stderr  # 道具がなくて落ちたのではない
    assert "未仕分け：0 件" not in result.stdout
