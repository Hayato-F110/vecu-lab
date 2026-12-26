"""モデルから自動生成した C を、モデルの出力の記録・手書きの C・要求と比べる。"""

import subprocess
from pathlib import Path

import pytest
from cases import CASES, expected
from codegen import FILES, GENERATED, HERE, scripts_hash
from records import ALL_INPUTS, read_record
from test_model import first_difference, run_program

TYPES = HERE / "matlab_types"


def build(source: Path, output: Path) -> Path:
    """生成した C と、CSV を読み書きする入口をつなぐ。警告は見ない（生成した C は直せないため）。"""
    files = [HERE / "codegen_csv.c", source / "smart_unlock_model.c", source / "smart_unlock_model_data.c"]
    command = ["gcc", "-std=c11", f"-I{source}", f"-I{TYPES}", "-o", output, *files]
    subprocess.run(command, check=True)
    return output


@pytest.fixture(scope="module")
def program(tmp_path_factory: pytest.TempPathFactory) -> Path:
    return build(GENERATED, tmp_path_factory.mktemp("codegen") / "codegen_csv")


@pytest.mark.parametrize("name", ALL_INPUTS)
def test_generated_c_matches_model(name: str, program: Path) -> None:
    given, model = read_record(name)
    assert first_difference(given, model, run_program(program, given)) is None


@pytest.mark.parametrize("name", CASES)
def test_generated_c_follows_requirements(name: str, program: Path) -> None:
    rows = ALL_INPUTS[name]
    assert first_difference(rows, expected(name), run_program(program, rows)) is None


@pytest.mark.parametrize(
    ("file", "old", "new"),
    [
        pytest.param("smart_unlock_model_data.c", "1000U", "999U", id="10秒より1周期早い"),
        pytest.param(
            "smart_unlock_model.c",
            "_CLOSED      ((uint8_T)1U)",
            "_CLOSED      ((uint8_T)0U)",
            id="分からないドアで施錠",
        ),
    ],
)
def test_broken_generated_c_is_found(tmp_path: Path, file: str, old: str, new: str) -> None:
    """生成した C を1か所壊すと、違いが出る（比べる仕組みが働いている証拠）。"""
    for name in FILES:
        text = (GENERATED / name).read_text(encoding="utf-8")
        if name == file:
            assert text.count(old) == 1
            text = text.replace(old, new)
        (tmp_path / name).write_text(text, encoding="utf-8")
    program = build(tmp_path, tmp_path / "codegen_csv")
    different = [
        name
        for name in ALL_INPUTS
        if first_difference(*read_record(name), run_program(program, ALL_INPUTS[name])) is not None
    ]
    assert different


def test_generated_c_is_from_current_scripts() -> None:
    """モデルか生成の設定を変えたのに、生成し直していない、を見つける。"""
    assert (GENERATED / "scripts.sha256").read_text(encoding="ascii") == scripts_hash(HERE) + "\n"


def test_tools_are_recorded() -> None:
    """使った道具の名前と版だけを残す。量産向けの Embedded Coder は使っていない。"""
    tools = (GENERATED / "tools.txt").read_text(encoding="utf-8").splitlines()
    assert [line.rsplit(" ", 2)[0] for line in tools] == ["MATLAB", "Simulink", "Stateflow", "Simulink Coder"]
