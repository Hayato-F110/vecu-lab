"""Simulink のモデルの出力の記録を、要求の表・C の出力と比べる。

Simulink は CI で動かせないので、手元で動かした出力を recorded/ に残し、C を毎回動かして比べる。
"""

import itertools
import os
import shutil
import subprocess
from pathlib import Path

import pytest
import records
from cases import CASES, HOLD, INIT, LOCKED, WAIT, In, Out, expected
from records import ALL_INPUTS, MODEL_FILES, model_hash, read_outputs, read_record

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
PROGRAM = Path(os.environ.get("VECU_BUILD_DIR", ROOT / "build/cmake")) / "smart_unlock_csv"


def first_difference(given: list[In], want: list[Out], got: list[Out]) -> str | None:
    if len(want) != len(got):
        return f"行の数が違う：{len(want)} と {len(got)}"
    for cycle, (i, w, g) in enumerate(zip(given, want, got, strict=True)):
        if w != g:
            return f"{cycle} 周期目、入力 {i}：{w} のはずが {g}"
    return None


def run_c(rows: list[In]) -> list[Out]:
    return run_program(PROGRAM, rows)


def run_program(program: Path, rows: list[In]) -> list[Out]:
    text = "\n".join([",".join(In._fields), *(",".join(map(str, r)) for r in rows)]) + "\n"
    done = subprocess.run([program], input=text, capture_output=True, text=True, timeout=60, check=False)
    assert done.returncode == 0, done.stderr
    return read_outputs(done.stdout)


@pytest.mark.parametrize("name", ALL_INPUTS)
def test_record_uses_current_inputs(name: str) -> None:
    """入力の列を変えたのに、モデルを動かし直していない、を見つける。"""
    assert read_record(name)[0] == ALL_INPUTS[name]


@pytest.mark.parametrize("name", CASES)
def test_model_follows_requirements(name: str) -> None:
    given, got = read_record(name)
    assert first_difference(given, expected(name), got) is None


@pytest.mark.parametrize("name", ALL_INPUTS)
def test_c_matches_model(name: str) -> None:
    given, model = read_record(name)
    assert first_difference(given, model, run_c(given)) is None


def test_record_uses_current_model() -> None:
    """モデルを作るスクリプトを変えたのに、記録を作り直していない、を見つける。"""
    assert (records.RECORDED / "model.sha256").read_text(encoding="ascii") == model_hash(records.HERE) + "\n"


@pytest.fixture
def ran(tmp_path: Path, monkeypatch: pytest.MonkeyPatch) -> Path:
    """Simulink を動かしたあとのフォルダの代わり。記録は、一時の場所に書く。"""
    folder = tmp_path / "run"
    records.main("inputs", folder)
    for name in ALL_INPUTS:
        text = "\n".join([",".join(Out._fields), *(",".join(map(str, r)) for r in read_record(name)[1])])
        (folder / f"{name}.out.csv").write_text(text + "\n", encoding="ascii")
    for name in MODEL_FILES:
        shutil.copy(records.HERE / name, folder)
    monkeypatch.setattr(records, "RECORDED", tmp_path / "recorded")
    return folder


def test_collect_makes_the_same_records(ran: Path, tmp_path: Path) -> None:
    kept = Path(__file__).parent / "recorded"
    records.main("collect", ran)
    made = tmp_path / "recorded"
    assert {p.name: p.read_text() for p in made.iterdir()} == {p.name: p.read_text() for p in kept.iterdir()}


def test_collect_stops_when_the_model_got_other_inputs(ran: Path, tmp_path: Path) -> None:
    given = ran / "random_00.csv"
    lines = given.read_text(encoding="ascii").splitlines()
    lines[1] = "0,1,250" if lines[1] != "0,1,250" else "0,1,249"
    given.write_text("\n".join(lines) + "\n", encoding="ascii")
    with pytest.raises(ValueError, match="random_00"):
        records.main("collect", ran)
    assert not (tmp_path / "recorded").exists()  # 途中まで書いた記録を残さない


# ドアの故障を出す所だけ。車速の故障も、同じ形の行で出す
DOOR_FAULT = "(door == DOORSTATE_UNKNOWN)\n    {\n        now = FAULTSTATE_ACTIVE;"


@pytest.mark.parametrize(
    ("old", "new"),
    [
        pytest.param("", "", id="変えない"),
        pytest.param("command = LOCKCOMMAND_UNLOCK;", "command = (LockCommand_t)9;", id="錠"),
        pytest.param(DOOR_FAULT, DOOR_FAULT.replace("FAULTSTATE_ACTIVE", "(FaultState_t)9"), id="故障"),
        pytest.param("(UNLOCKDENIED_MOVING)", "((UnlockDenied_t)9)", id="断った理由"),
        pytest.param("VehicleMotion(motion)", "VehicleMotion((VehicleMotion_t)9)", id="車の状態"),
        pytest.param("{\n        Current = STATE_HOLD;\n", "{\n        Current = (State)9;\n", id="中の状態"),
    ],
)
def test_undefined_value_is_not_compared(tmp_path: Path, old: str, new: str) -> None:
    """C が決まりにない値を出したら、近い値に読み替えて比べずに止める。"""
    sources = {
        n: (ROOT / "ecu_b/swc" / n).read_text(encoding="utf-8") for n in ("SmartUnlock.c", "LockCheck.c")
    }
    if old:
        assert sum(source.count(old) for source in sources.values()) == 1
    for name, source in sources.items():
        (tmp_path / name).write_text(source.replace(old, new) if old else source, encoding="utf-8")
    includes = [tmp_path, PROGRAM.parent / "generated/ecu_b", ROOT / "bsw/include", ROOT / "ecu_b/swc"]
    program = tmp_path / "smart_unlock_csv"
    subprocess.run(
        [
            "gcc",
            "-std=c11",
            "-D_GNU_SOURCE",  # CMake のビルドと同じ。csv_row.c の explicit_bzero に要る
            *(f"-I{p}" for p in includes),
            "-o",
            program,
            HERE / "smart_unlock_csv.c",
            HERE / "csv_row.c",
            tmp_path / "LockCheck.c",
        ],
        check=True,
    )
    # 閉で施錠 → 走行中の要求を断る → ドアが分からず故障 → 開で解錠
    text = "request,door,speed\n0,1,0\n1,1,50\n0,0,0\n1,2,0\n"
    done = subprocess.run([program], input=text, capture_output=True, text=True, timeout=60, check=False)
    assert done.returncode == (2 if old else 0), done.stdout + done.stderr


def test_records_pass_every_transition() -> None:
    """要求の表の、状態が変わる矢印を全部通る（同じ状態に残る矢印は、手で書いた列が見る）。"""
    passed = set()
    for name in ALL_INPUTS:
        states = [INIT, *(row.state for row in read_record(name)[1])]
        passed |= {(a, b) for a, b in itertools.pairwise(states) if a != b}
    assert passed == {
        (INIT, LOCKED),
        (INIT, WAIT),
        (INIT, HOLD),
        (LOCKED, WAIT),
        (LOCKED, HOLD),
        (WAIT, LOCKED),
        (WAIT, HOLD),
        (HOLD, WAIT),
    }
