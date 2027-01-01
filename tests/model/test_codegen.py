"""モデルから自動生成した C を、モデルの出力の記録・手書きの C・要求と比べる。"""

import re
import subprocess
from pathlib import Path

import pytest
from cases import CASES, expected
from codegen import FILES, GENERATED, HERE, scripts_hash
from records import ALL_INPUTS, read_record
from test_model import PROGRAM, first_difference, run_program

TYPES = HERE / "matlab_types"
BSW = HERE.parents[1] / "bsw/include"  # csv_row.c が使う Std_Types.h
CODEGEN = PROGRAM.with_name("codegen_csv")  # CMake が、手書きの C と同じ警告と検査を付けて作る
COMMENT_GAP = 40  # コメントのない行が続いてよい数
NAME_LENGTH = 31  # C11 が、外から見える名前の区別を保証する長さ


def build(source: Path, output: Path) -> Path:
    """わざと壊した C と、CSV を読み書きする入口をつなぐ。"""
    files = [
        *(HERE / name for name in ("codegen_csv.c", "csv_row.c")),
        *(source / name for name in ("smart_unlock_model.c", "smart_unlock_model_data.c")),
    ]
    command = [
        "gcc",
        "-std=c11",
        "-D_GNU_SOURCE",
        f"-I{source}",
        f"-I{TYPES}",
        f"-I{BSW}",
        "-o",
        output,
        *files,
    ]
    subprocess.run(command, check=True)
    return output


@pytest.mark.parametrize("name", ALL_INPUTS)
def test_generated_c_matches_model(name: str) -> None:
    given, model = read_record(name)
    assert first_difference(given, model, run_program(CODEGEN, given)) is None


@pytest.mark.parametrize("name", CASES)
def test_generated_c_follows_requirements(name: str) -> None:
    rows = ALL_INPUTS[name]
    assert first_difference(rows, expected(name), run_program(CODEGEN, rows)) is None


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


def test_comments_and_names_follow_c_rules() -> None:
    """Simulink Coder の設定で合わせられる決まりだけを見る（設定は generate_smart_unlock_c.m）。"""
    for name in (n for n in FILES if n.endswith((".c", ".h"))):
        text = (GENERATED / name).read_text(encoding="utf-8")
        assert text.startswith("/*"), f"{name}：先頭の説明がない"
        code = re.sub(r"/\*.*?\*/", lambda m: "@" + "\n" * m[0].count("\n"), text, flags=re.DOTALL)
        assert "//" not in code, f"{name}：/* */ でないコメント"
        without_comment = max(part.count("\n") for part in code.split("@"))
        assert without_comment < COMMENT_GAP, f"{name}：コメントなしで {without_comment} 行続く"
        # 2重の取り込みを防ぐ名前だけは、道具が決めた形で、上限が効かない
        names = {n for n in re.findall(r"\b[A-Za-z_]\w*", code) if not n.endswith("_COMMON_INCLUDES_")}
        assert max(map(len, names)) <= NAME_LENGTH, f"{name}：31文字を超える名前"
    chart = (GENERATED / "smart_unlock_model.c").read_text(encoding="utf-8")
    assert "/* Transition: " in chart, "状態遷移の、どの矢印から作られたかのコメントがない"


def test_tools_are_recorded() -> None:
    """使った道具の名前と版だけを残す。量産向けの Embedded Coder は使っていない。"""
    tools = (GENERATED / "tools.txt").read_text(encoding="utf-8").splitlines()
    assert [line.rsplit(" ", 2)[0] for line in tools] == ["MATLAB", "Simulink", "Stateflow", "Simulink Coder"]
