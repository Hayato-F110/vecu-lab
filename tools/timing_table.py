"""ECU の処理時間の記録から、表と CSV を作る。使い方：timing_table.py <記録> <CSV> <処理の名前>...

記録は、測る専用の ECU（tests/timing/timing.c）が終わるときに書く。1行目は「timing 1 <あふれた件数>」、
次から「<処理の名前> <ナノ秒> <仕事をしたら1>」、最後は「end <件数>」。
途中で切れた記録から表を作ると、正しい結果に見えてしまうので、形が違えば何も書かずに止まる。
"""

import csv
import math
import statistics
import sys
from pathlib import Path
from typing import NamedTuple

PERIOD_NS = 10_000_000  # ECU の1周期（10 ms）
NS_PER_MS = 1_000_000
FIELDS = 3  # 記録の1行の語の数。始まりの行も同じ
NOT_MEASURED = "測れなかった"
HEADER = [
    "処理",
    "数えた呼び出し",
    "回数",
    "中央（ms）",
    "99%（ms）",
    "最大（ms）",
    "最大の、10 ms に対する割合",
]


class RecordError(Exception):
    """記録の形が違う。"""


class Call(NamedTuple):
    name: str
    nanoseconds: int
    worked: bool


class Summary(NamedTuple):
    count: int
    median: float
    p99: int
    largest: int


def summarize(values: list[int]) -> Summary:
    """99% の値は、小さい順に並べて、全体の99%が入る最初の値。間の値は作らない。"""
    ordered = sorted(values)
    rank = math.ceil(len(ordered) * 99 / 100)
    return Summary(len(ordered), statistics.median(ordered), ordered[rank - 1], ordered[-1])


def parse_call(number: int, line: str) -> Call:
    fields = line.split(" ")
    if len(fields) != FIELDS or not fields[1].isdecimal() or fields[2] not in ("0", "1"):
        raise RecordError(f"{number}行目の形が違う：{line}")
    return Call(fields[0], int(fields[1]), fields[2] == "1")


def parse_record(text: str) -> list[Call]:
    lines = text.splitlines()
    start = lines[0].split(" ") if lines else []
    if len(start) != FIELDS or start[:2] != ["timing", "1"] or not start[2].isdecimal():
        raise RecordError("始まりの行がない")
    if start[2] != "0":
        raise RecordError(f"記録の配列があふれて、{start[2]}件を捨てている。測る時間を短くする")
    if not lines[-1].startswith("end "):
        raise RecordError("終わりの行がない。書いている途中で切れた")
    calls = [parse_call(number, line) for number, line in enumerate(lines[1:-1], start=2)]
    if lines[-1] != f"end {len(calls)}":
        raise RecordError(f"件数が合わない：読めたのは {len(calls)}件、終わりの行は「{lines[-1]}」")
    return calls


def make_row(name: str, kind: str, values: list[int]) -> list[str]:
    if not values:
        return [name, kind, "0", *[NOT_MEASURED] * 4]
    result = summarize(values)
    times = [f"{value / NS_PER_MS:.4f}" for value in (result.median, result.p99, result.largest)]
    return [name, kind, str(result.count), *times, f"{result.largest / PERIOD_NS:.2%}"]


# 仕事のない呼び出し（フレームのない周期など）が多い。まとめると、中央の値が空の処理の時間になる
def make_rows(calls: list[Call], names: list[str]) -> list[list[str]]:
    rows = []
    for name in names:
        own = [call for call in calls if call.name == name]
        rows.append(make_row(name, "全部の呼び出し", [call.nanoseconds for call in own]))
        rows.append(make_row(name, "仕事をした呼び出し", [call.nanoseconds for call in own if call.worked]))
    return rows


def print_table(rows: list[list[str]]) -> None:
    for row in [HEADER, ["---"] * len(HEADER), *rows]:
        print("| " + " | ".join(row) + " |")


def write_csv(path: Path, rows: list[list[str]]) -> None:
    with path.open("w", encoding="utf-8", newline="") as file:
        csv.writer(file, lineterminator="\n").writerows([HEADER, *rows])


def main(record: str, output: str, *names: str) -> int:
    try:
        calls = parse_record(Path(record).read_text(encoding="utf-8"))
    except RecordError as error:
        print(f"NG 記録：{error}", file=sys.stderr)
        return 1
    rows = make_rows(calls, list(names))
    print_table(rows)
    write_csv(Path(output), rows)
    measured = {call.name for call in calls}
    problems = [f"NG {name}：記録が1件もない" for name in names if name not in measured]
    problems += [f"NG {name}：一覧にない名前の記録がある" for name in sorted(measured - set(names))]
    for problem in problems:
        print(problem, file=sys.stderr)
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main(*sys.argv[1:]))
