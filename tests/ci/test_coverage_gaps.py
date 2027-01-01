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
TABLE = """| ファイル | 関数 | 行の文 | 通っていないもの | 仕分け | 理由 |
| --- | --- | --- | --- | --- | --- |
"""


def line(
    number: int, count: int, branches: tuple[int, ...] = (), *, noncode: bool = False, function: str = "f"
) -> dict[str, Any]:
    entry = {"line_number": number, "count": count, "branches": [{"count": n} for n in branches]}
    entry["function_name"] = function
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
    assert result.returncode == 1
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
        "| bsw/a.c | f | `y();` | 行 | 通らなくてよい | 外の部品の失敗 |\n"
        "| bsw/a.c | f | `z();` | 行 | テストを足す | 前は通っていなかった |\n"
    )
    result = report(tmp_path, [line(3, 0), line(5, 1)], table)
    assert result.returncode == 0
    assert "| bsw/a.c:3 | `y();` | 行 | 通らなくてよい |" in result.stdout
    assert "未仕分け：0 件" in result.stdout
    assert "もう通っている：bsw/a.c f `z();` 行" in result.stdout


@pytest.mark.parametrize(
    ("lines", "unsorted"),
    [
        ([line(2, 5, (5, 0))], 0),
        ([line(2, 5, (0, 5))], 0),  # 数で比べる。どちらの向きかは、行の文と理由で読む
        ([line(2, 5, (0, 0))], 1),  # 認めたより多くの分岐
        ([line(2, 0, (0, 0))], 1),  # 行ごと通っていない
        ([line(2, 5, (5, 0), function="g")], 1),  # 同じ文だが、別の関数
        ([line(2, 5, (5, 0)), line(3, 5, (5, 0))], 1),  # 文が違う行は、別に決める
    ],
)
def test_sort_covers_only_the_decided_gap(tmp_path: Path, lines: list[dict[str, Any]], unsorted: int) -> None:
    """仕分けは、決めたときの関数・通っていない数にだけ効く。広がったら「未仕分け」に戻る。"""
    result = report(tmp_path, lines, "| bsw/a.c | f | `if (x)` | 分岐 1/2 | 通らなくてよい | 二重の守り |\n")
    assert result.returncode == min(unsorted, 1)  # 仕分けていない所があれば、検査を落とす
    assert f"未仕分け：{unsorted} 件" in result.stdout


def test_one_row_covers_one_place(tmp_path: Path) -> None:
    """同じ関数に同じ文が2か所あるとき、1つの仕分けは1か所にだけ効く。"""
    row = "| bsw/a.c | f | `if (x)` | 分岐 1/2 | 通らなくてよい | 二重の守り |\n"
    lines = [line(2, 5, (5, 0)), line(2, 5, (5, 0))]
    for count, unsorted in ((1, 1), (2, 0)):
        folder = tmp_path / str(count)
        folder.mkdir()
        assert f"未仕分け：{unsorted} 件" in report(folder, lines, row * count).stdout


def test_list_is_shown_even_when_check_fails() -> None:
    """落ちるときも、一覧を画面に出してから落ちる。CI では、そのステップのログで見る。"""
    script = (ROOT / "tools/coverage.sh").read_text(encoding="utf-8")
    order = ["|| result=$?", 'cat "$CMAKE_DIR/gaps.md"\n', '>> "$CMAKE_DIR/coverage.md"', 'exit "$result"']
    places = [script.find(words) for words in order]
    assert -1 not in places
    assert places == sorted(places)


@pytest.mark.parametrize("data", ["", "{}", '{"files": []}', '{"files": [{"file": "bsw/a.c"}]}', "[]"])
def test_broken_input_fails(tmp_path: Path, data: str) -> None:
    """結果が空・形が違うときは、「0件」と言わずに失敗する。"""
    result = report(tmp_path, data)
    assert result.returncode != 0
    assert "can't open file" not in result.stderr  # 道具がなくて落ちたのではない
    assert "未仕分け：0 件" not in result.stdout
