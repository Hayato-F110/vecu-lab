"""入力の列の CSV と、モデルの出力の記録を読み書きする。

使い方（Simulink を動かす前と後に、手元で流す）：
  python tests/model/records.py inputs  <フォルダ>  入力の CSV を書く
  python tests/model/records.py collect <フォルダ>  モデルの出力（*.out.csv）を recorded/ にまとめる
<フォルダ> は、毎回新しい名前にする
"""

import csv
import hashlib
import itertools
import sys
from pathlib import Path

from cases import CASES, RANDOM_SEEDS, In, Out, inputs, random_inputs

HERE = Path(__file__).resolve().parent
RECORDED = HERE / "recorded"
# モデルの動きを決めるスクリプト。run_all_records.m が、流したときのものを <フォルダ> に写す
MODEL_FILES = ["build_smart_unlock_model.m", "run_smart_unlock_model.m"]
HEADER = ["cycles", *In._fields, *Out._fields]

ALL_INPUTS = {name: inputs(name) for name in CASES} | {
    f"random_{seed:02d}": random_inputs(seed) for seed in RANDOM_SEEDS
}


def model_hash(folder: Path) -> str:
    """スクリプトの中身のハッシュ。改行の違い（Windows と Linux）は、変更とみなさない。"""
    text = "".join((folder / name).read_text(encoding="utf-8") for name in MODEL_FILES)
    return hashlib.sha256(text.encode("utf-8")).hexdigest()


def write_inputs(path: Path, rows: list[In]) -> None:
    with path.open("w", encoding="ascii", newline="\n") as f:
        writer = csv.writer(f, lineterminator="\n")
        writer.writerow(In._fields)
        writer.writerows(rows)


def read_outputs(text: str) -> list[Out]:
    lines = text.splitlines()
    if lines[0] != ",".join(Out._fields):
        raise ValueError(f"見出しが違う：{lines[0]}")
    return [Out(*map(int, line.split(","))) for line in lines[1:]]


def read_inputs(path: Path) -> list[In]:
    lines = path.read_text(encoding="ascii").splitlines()
    if lines[0] != ",".join(In._fields):
        raise ValueError(f"見出しが違う：{path.name}")
    return [In(*map(int, line.split(","))) for line in lines[1:]]


def write_record(name: str, given: list[In], got: list[Out]) -> None:
    """同じ行が続くところは、1行目の列に回数を書いてまとめる（ファイルを小さくするため）。"""
    rows = [(*i, *o) for i, o in zip(given, got, strict=True)]
    with (RECORDED / f"{name}.csv").open("w", encoding="ascii", newline="\n") as f:
        writer = csv.writer(f, lineterminator="\n")
        writer.writerow(HEADER)
        writer.writerows((len(list(same)), *row) for row, same in itertools.groupby(rows))


def read_record(name: str) -> tuple[list[In], list[Out]]:
    given: list[In] = []
    got: list[Out] = []
    with (RECORDED / f"{name}.csv").open(encoding="ascii", newline="") as f:
        reader = csv.reader(f)
        if next(reader) != HEADER:
            raise ValueError(f"{name}：見出しが違う")
        for line in reader:
            cycles, *values = map(int, line)
            given += [In(*values[:3])] * cycles
            got += [Out(*values[3:])] * cycles
    return given, got


def main(command: str = "", folder: Path | None = None) -> None:
    if folder is None:
        raise SystemExit(__doc__)
    if command == "inputs":
        folder.mkdir(parents=True)  # 前の結果と混ざらないよう、あるフォルダには書かない
        for name, rows in ALL_INPUTS.items():
            write_inputs(folder / f"{name}.csv", rows)
    elif command == "collect":
        # 記録を書く前に、モデルに実際に入れた入力が、今の入力と同じことを確かめる
        for name, rows in ALL_INPUTS.items():
            if read_inputs(folder / f"{name}.csv") != rows:
                raise ValueError(f"{name}：入力が、モデルを動かしたあとに変わった。初めから流し直す")
        RECORDED.mkdir(exist_ok=True)
        for name, rows in ALL_INPUTS.items():
            text = (folder / f"{name}.out.csv").read_text(encoding="ascii")
            write_record(name, rows, read_outputs(text))
        (RECORDED / "model.sha256").write_text(model_hash(folder) + "\n", encoding="ascii", newline="\n")
    else:
        raise SystemExit(__doc__)


if __name__ == "__main__":
    main(*sys.argv[1:2], *map(Path, sys.argv[2:]))
