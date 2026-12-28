"""処理時間の表（tools/timing_table.py）のテスト。一覧：docs/test-plans/DTE-40.md。

入力は、測る専用の ECU が終わるときに書く記録のファイル（tests/timing/timing.c）。
"""

import csv
import subprocess
import sys
from pathlib import Path

import pytest
import timing_table

ROOT = Path(__file__).resolve().parents[2]
MS = 1_000_000  # 1 ms をナノ秒で


def record(*lines: str, dropped: int = 0, count: int | None = None) -> str:
    """正しい形の記録。count を渡すと、終わりの行の件数だけを変える。"""
    end = len(lines) if count is None else count
    return "\n".join([f"timing 1 {dropped}", *lines, f"end {end}"]) + "\n"


def run(tmp_path: Path, text: str, *names: str) -> subprocess.CompletedProcess[str]:
    """記録を渡して、表と CSV を作る。"""
    (tmp_path / "record.txt").write_text(text, encoding="utf-8")
    command = [sys.executable, "-X", "utf8", str(ROOT / "tools/timing_table.py"), "record.txt", "out.csv"]
    return subprocess.run(
        [*command, *names], cwd=tmp_path, capture_output=True, encoding="utf-8", check=False
    )


# --- 1：計算


@pytest.mark.parametrize(
    ("values", "median", "p99", "largest"),
    [
        pytest.param([7], 7, 7, 7, id="1個"),
        pytest.param([4, 1, 3, 2], 2.5, 4, 4, id="偶数個は、真ん中の2つの平均"),
        pytest.param([5, 5, 5], 5, 5, 5, id="同じ値ばかり"),
        pytest.param(list(range(1, 101)), 50.5, 99, 100, id="100個なら、99% は99番目"),
        pytest.param(list(range(1, 102)), 51, 100, 101, id="101個なら、99% は100番目"),
    ],
)
def test_1_matches_the_values_calculated_by_hand(
    values: list[int], median: float, p99: int, largest: int
) -> None:
    result = timing_table.summarize(values)
    assert (result.count, result.median, result.p99, result.largest) == (len(values), median, p99, largest)


def test_1_share_is_the_ratio_to_the_10_ms_period(tmp_path: Path) -> None:
    result = run(tmp_path, record(f"rx {MS} 1", f"rx {5 * MS} 1"), "rx")
    assert result.returncode == 0, result.stderr
    assert "| rx | 仕事をした呼び出し | 2 | 3.0000 | 5.0000 | 5.0000 | 50.00% |" in result.stdout


def test_1_calls_with_work_are_separated_from_all_calls(tmp_path: Path) -> None:
    result = run(tmp_path, record(f"rx {4 * MS} 1", "rx 0 0", "rx 0 0"), "rx")
    assert "| rx | 全部の呼び出し | 3 | 0.0000 | 4.0000 | 4.0000 | 40.00% |" in result.stdout
    assert "| rx | 仕事をした呼び出し | 1 | 4.0000 | 4.0000 | 4.0000 | 40.00% |" in result.stdout


def test_1_csv_has_the_same_rows_as_the_table(tmp_path: Path) -> None:
    result = run(tmp_path, record(f"rx {4 * MS} 1", "os 0 0"), "rx", "os")
    with (tmp_path / "out.csv").open(encoding="utf-8", newline="") as file:
        rows = list(csv.reader(file))
    printed = [line.strip("| ").split(" | ") for line in result.stdout.splitlines() if line.startswith("| ")]
    assert [row for row in printed if "---" not in row[0]] == rows


# --- 2：測れなかったもの


def test_2_missing_record_is_not_written_as_0_ms(tmp_path: Path) -> None:
    result = run(tmp_path, record(f"rx {MS} 1"), "rx", "key")
    assert (
        "| key | 全部の呼び出し | 0 | 測れなかった | 測れなかった | 測れなかった | 測れなかった |"
        in result.stdout
    )
    assert result.returncode == 1
    assert "key" in result.stderr


def test_2_name_not_in_the_list_is_an_error(tmp_path: Path) -> None:
    result = run(tmp_path, record(f"rx {MS} 1", f"typo {MS} 1"), "rx")
    assert result.returncode == 1
    assert "typo" in result.stderr


# --- 3：壊れた記録


@pytest.mark.parametrize(
    ("text", "reason"),
    [
        pytest.param("", "始まりの行", id="空"),
        pytest.param(f"timing 2 0\nrx {MS} 1\nend 1\n", "始まりの行", id="知らない版"),
        pytest.param(f"timing 1 0\nrx {MS} 1\n", "終わりの行", id="終わりの行の前で切れた"),
        pytest.param(record(f"rx {MS} 1", count=2), "件数", id="途中の行が抜けた"),
        pytest.param(record(f"rx {MS} 1", dropped=3), "3件", id="配列があふれた"),
        pytest.param(record("rx -1 1"), "2行目", id="負の時間"),
        pytest.param(record(f"rx {MS}"), "2行目", id="欄が足りない"),
        pytest.param(record(f"rx {MS} 2"), "2行目", id="仕事の印が0と1でない"),
    ],
)
def test_3_broken_record_stops_with_the_reason(tmp_path: Path, text: str, reason: str) -> None:
    result = run(tmp_path, text, "rx")
    assert result.returncode == 1
    assert reason in result.stderr
    assert not (tmp_path / "out.csv").exists()


def test_3_record_is_accepted_again_when_it_is_not_broken(tmp_path: Path) -> None:
    result = run(tmp_path, record(f"rx {MS} 1"), "rx")
    assert (result.returncode, result.stderr) == (0, "")
