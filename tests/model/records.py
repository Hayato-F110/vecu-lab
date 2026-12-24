"""入力の列の CSV と、モデルの出力の記録を読み書きする（DTE-21）。

使い方（Simulink を動かす前と後に、手元で流す）：
  python tests/model/records.py inputs  <フォルダ>  入力の CSV を書く
  python tests/model/records.py collect <フォルダ>  モデルの出力（*.out.csv）を recorded/ にまとめる
"""

import csv
import itertools
import sys
from pathlib import Path

from cases import CASES, RANDOM_SEEDS, In, Out, inputs, random_inputs

RECORDED = Path(__file__).parent / "recorded"
HEADER = ["cycles", *In._fields, *Out._fields]

ALL_INPUTS = {name: inputs(name) for name in CASES} | {
    f"random_{seed:02d}": random_inputs(seed) for seed in RANDOM_SEEDS
}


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


def main(command: str, folder: Path) -> None:
    if command == "inputs":
        folder.mkdir(parents=True)  # 前の結果と混ざらないよう、あるフォルダには書かない
        for name, rows in ALL_INPUTS.items():
            write_inputs(folder / f"{name}.csv", rows)
    elif command == "collect":
        RECORDED.mkdir(exist_ok=True)
        for name, rows in ALL_INPUTS.items():
            text = (folder / f"{name}.out.csv").read_text(encoding="ascii")
            write_record(name, rows, read_outputs(text))
    else:
        raise SystemExit(__doc__)


if __name__ == "__main__":
    main(sys.argv[1], Path(sys.argv[2]))
