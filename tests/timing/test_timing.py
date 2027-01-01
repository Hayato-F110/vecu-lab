"""処理時間を測る仕組み（timing.c・tools/timing.sh）のテスト。番号は docs/test-plans/DTE-40.md の一覧。

速さの良し悪しは見ない。動かす PC で毎回違い、誤って落ちると、結果を信じなくなるため。
"""

import csv
import hashlib
import os
import subprocess
import sys
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[2]
BUILD = ROOT / "build/timing"
MEMORY = "/dev/shm"  # noqa: S108  鍵とカウンターの置き場所。ディスクの遅さを、処理の遅さと取り違えない
ECUS = ("ecu_a", "ecu_b")
SLOW_MS = 3.0
ENOUGH_CALLS = 10  # これより少ないと、1回の割り込みだけで中央の値が動く。鍵の書き込みは3秒に1回しかない
WAITING = {"save_counter"}  # 返事を1周期に1回だけ見るので、遅い所がなくても約 10 ms になる
LEAST_ROWS = 22  # ecu_b の処理は11個。1つの処理に、数え方の違う2行がある

Rows = dict[tuple[str, str], dict[str, str]]  # （処理、数えた呼び出し）→ 表の1行


def run(*command: str, **env: str) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        command, cwd=ROOT, env={**os.environ, **env}, capture_output=True, encoding="utf-8", check=False
    )


def read(path: Path) -> Rows:
    with path.open(encoding="utf-8", newline="") as file:
        return {(row["処理"], row["数えた呼び出し"]): row for row in csv.DictReader(file)}


@pytest.fixture(scope="module")
def result(tmp_path_factory: pytest.TempPathFactory) -> Path:
    """3秒だけ測った結果のフォルダ。測れない処理が1つでもあれば、入口のスクリプトが 1 で終わる。"""
    out = tmp_path_factory.mktemp("timing")
    done = run("sh", "tools/timing.sh", "3", TIMING_OUT=str(out), TIMING_SAVES=MEMORY)
    assert done.returncode == 0, done.stdout + done.stderr
    return out


# --- 4・5：全部の処理を、2つの OS の版で測れる


@pytest.mark.parametrize("ecu", ECUS)
@pytest.mark.parametrize("os_name", ["own", "freertos"])
def test_4_5_every_process_is_measured(result: Path, os_name: str, ecu: str) -> None:
    rows = read(result / os_name / f"{ecu}.csv")
    missing = [name for (name, kind), row in rows.items() if kind == "全部の呼び出し" and row["回数"] == "0"]
    assert len(rows) >= LEAST_ROWS and not missing
    # 届いたフレームがない周期を、仕事をした呼び出しに数えない
    receive = [int(rows["receive", kind]["回数"]) for kind in ("全部の呼び出し", "仕事をした呼び出し")]
    assert receive[0] > receive[1] > 0
    # 問いのやり取りの受け渡しも、仕事に数える。鍵の書き込みだけを数えると、値が鍵の書き込みの時間になる
    deliver, write_key = (int(rows[name, "仕事をした呼び出し"]["回数"]) for name in ("deliver", "write_key"))
    assert deliver > write_key > 0


def test_build_folder_can_be_absolute(tmp_path: Path) -> None:
    """作る所まで進まないように、cmake を記録だけのものに替え、測る側に渡る場所を見る。"""
    seen = tmp_path / "seen.txt"
    for name in ("cmake", "python"):
        fake = tmp_path / "bin" / name
        fake.parent.mkdir(exist_ok=True)
        fake.write_text(f'#!/bin/sh\necho "{name} $*" >> "{seen}"\n', encoding="utf-8")
        fake.chmod(0o755)
    build = tmp_path / "build"
    path = f"{tmp_path / 'bin'}:{os.environ['PATH']}"
    done = run("sh", "tools/timing.sh", "3", TIMING_BUILD=str(build), PATH=path)
    assert done.returncode == 0, done.stdout + done.stderr
    measured = [
        line.split(" ")[2] for line in seen.read_text(encoding="utf-8").splitlines() if "measure.py" in line
    ]
    assert measured == [str(build / "own"), str(build / "freertos")]


# --- 6：遅くした処理と、それを含む行だけが遅くなる


def slow_names(rows: Rows) -> set[str]:
    """中央の値が遅い処理。回数が足りない行は、遅いとも速いとも言えないので見ない。待つ時間が主の行も見ない。"""
    enough = {
        name: row
        for (name, kind), row in rows.items()
        if kind == "仕事をした呼び出し" and int(row["回数"]) >= ENOUGH_CALLS and name not in WAITING
    }
    return {name for name, row in enough.items() if float(row["中央（ms）"]) >= SLOW_MS}


def test_late_call_and_waiting_are_not_slow_processes() -> None:
    kind = "仕事をした呼び出し"
    once = {"回数": "1", "中央（ms）": "5.0"}
    often = {"回数": str(ENOUGH_CALLS), "中央（ms）": "3.0"}
    fast = {"回数": str(ENOUGH_CALLS), "中央（ms）": "2.9"}
    rows = {
        ("write_key", kind): once,
        ("decrypt", kind): often,
        ("encrypt", kind): fast,
        ("save_counter", kind): often,
    }
    assert slow_names(rows) == {"decrypt"}


def test_6_slow_process_appears_only_where_it_belongs(result: Path, tmp_path: Path) -> None:
    script = [sys.executable, "tests/timing/measure.py", str(BUILD / "own"), "3", str(tmp_path), MEMORY]
    done = run(*script, VECU_TIMING_SLOW="decrypt")
    assert done.returncode == 0, done.stdout + done.stderr
    for ecu in ECUS:
        rows = read(tmp_path / f"{ecu}.csv")
        assert slow_names(rows) == {"decrypt", "frame", "receive"}
        # フレームが届かない周期が多いので、1周期の全体は、最大で見る
        assert float(rows["cycle", "仕事をした呼び出し"]["最大（ms）"]) >= SLOW_MS


# --- 7・8・9：ふだんの ECU は変わらない


def probes(path: Path) -> list[str]:
    done = run("nm", str(path))
    assert done.returncode == 0, done.stderr
    return [line for line in done.stdout.splitlines() if "__wrap_" in line or "MeasureEmpty" in line]


@pytest.mark.parametrize("ecu", ECUS)
def test_7_usual_ecu_has_no_probe(result: Path, ecu: str) -> None:
    usual = Path(os.environ.get("VECU_BUILD_DIR", ROOT / "build/cmake"))
    assert probes(usual / ecu) == []
    assert probes(BUILD / "own" / ecu) == []
    assert probes(BUILD / "own" / f"{ecu}_timing"), "見つける側が働いていない"


def test_8_usual_ecu_is_the_same_file_with_and_without_the_option() -> None:
    folder = BUILD / "same"

    def build(option: str, *targets: str) -> list[str]:
        options = ["-DVECU_SANITIZE=OFF", "-DCMAKE_C_FLAGS=-O2", f"-DVECU_TIMING={option}"]
        python = "-DPython3_EXECUTABLE=/opt/venv/bin/python"
        for command in (
            ["cmake", "-S", ".", "-B", str(folder), "-G", "Ninja", python, *options],
            ["cmake", "--build", str(folder), "--clean-first", "--target", *targets],
        ):
            done = run(*command)
            assert done.returncode == 0, done.stdout + done.stderr
        return [hashlib.sha256((folder / name).read_bytes()).hexdigest() for name in targets]

    without = build("OFF", *ECUS)
    both = build("ON", *ECUS, "ecu_a_timing", "ecu_b_timing")
    assert both[:2] == without
    assert not set(both[2:]) & set(without), "比べ方が働いていない"


@pytest.mark.parametrize("option", ["-DVECU_SANITIZE=ON", "-DCMAKE_C_FLAGS=-O0"])
def test_other_conditions_are_refused(tmp_path: Path, option: str) -> None:
    """メモリーの検査や最適化の条件が違う時間を、実機に近い値と取り違えない。"""
    options = ["-DVECU_SANITIZE=OFF", "-DCMAKE_C_FLAGS=-O2", "-DVECU_TIMING=ON", option]
    done = run("cmake", "-S", ".", "-B", str(tmp_path), "-G", "Ninja", *options)
    assert done.returncode != 0 and "VECU_TIMING は" in done.stderr


def test_9_measuring_ecu_behaves_the_same(result: Path) -> None:
    done = run(
        *(sys.executable, "-m", "pytest", "tests/integration/test_smart_unlock_e2e.py"),
        *("-q", "-p", "no:cacheprovider"),
        VECU_BUILD_DIR=str(BUILD / "own"),
        VECU_ECU_SUFFIX="_timing",
    )
    assert done.returncode == 0, done.stdout
