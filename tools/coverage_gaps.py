"""テストが通っていない行と分岐を、仕分けの表と突き合わせて Markdown で出す。

使い方：python tools/coverage_gaps.py <gcovr の JSON> <仕分けの表（docs/coverage-gaps.md）>
割合では落とさない。落とすのは、未仕分けが1件以上のとき（終了の番号 1）と、結果を読めないとき。
仕分けは、ファイル・関数・行の文で突き合わせる（行の番号は、関係のない変更でもずれるため）。
1つの仕分けは1か所にだけ効き、通っていない分岐が決めたときより増えたら「未仕分け」に戻る。
"""

import json
import re
import sys
from pathlib import Path
from typing import Any

SORTS = ("テストを足す", "通らなくてよい")


def cell(text: str) -> str:
    """表の1マスに入れる文。区切りの「|」と重ならないようにする。"""
    return "`" + text.strip().replace("|", "\\|") + "`"


def gap(line: dict[str, Any]) -> str:
    """通っていないものの種類。全部通っていれば空。"""
    missed = sum(branch["count"] == 0 for branch in line["branches"])
    if line["count"] == 0:
        return "行"
    return f"分岐 {missed}/{len(line['branches'])}" if missed else ""


def size(kind: str) -> float:
    """通っていないものの大きさ。行ごと通っていないときは、どの分岐よりも大きい。"""
    return float("inf") if kind == "行" else int(kind.removeprefix("分岐 ").split("/")[0])


Key = tuple[str, str, str]


def read_sorted(path: Path) -> dict[Key, list[tuple[str, str]]]:
    """仕分けの表の（ファイル、関数、行の文）→（通っていないもの、仕分け）の並び。"""
    rows = re.findall(
        rf"^\| (\S+) \| (\S+) \| (`.+?`) \| (行|分岐 \d+/\d+) \| ({'|'.join(SORTS)}) \| ",
        path.read_text(encoding="utf-8"),
        re.MULTILINE,
    )
    decided: dict[Key, list[tuple[str, str]]] = {}
    for file, function, text, kind, sort in rows:
        decided.setdefault((file, function, text), []).append((kind, sort))
    return decided


def main(report: Path, table: Path) -> int:
    files = json.loads(report.read_text(encoding="utf-8"))["files"]
    lines = [(f["file"], line) for f in files for line in f["lines"] if not line.get("gcovr/noncode")]
    if not lines:
        raise ValueError("測った行が1つもない")
    decided = read_sorted(table)
    output, unsorted = [], 0
    for file, line in lines:
        kind = gap(line)
        if kind:
            text = cell(Path(file).read_text(encoding="utf-8").splitlines()[line["line_number"] - 1])
            rows = decided.get((file, line.get("function_name", "-"), text), [])
            row = next((r for r in rows if size(kind) <= size(r[0])), None)
            if row:
                rows.remove(row)  # 1つの仕分けは、1か所にだけ効く
            sort = row[1] if row else "未仕分け"
            unsorted += row is None
            output.append(f"| {file}:{line['line_number']} | {text} | {kind} | {sort} |")
    print("\n## 通っていない行と分岐\n")
    print(f"未仕分け：{unsorted} 件（全部で {len(output)} 件）。仕分けの理由は {table.as_posix()}\n")
    print("| 場所 | 行の文 | 通っていないもの | 仕分け |\n| --- | --- | --- | --- |")
    print("\n".join(output))
    for (file, function, text), rows in decided.items():
        for kind, _ in rows:
            print(f"\nもう通っている：{file} {function} {text} {kind}（表から外す）")
    return int(unsorted > 0)


if __name__ == "__main__":
    sys.exit(main(Path(sys.argv[1]), Path(sys.argv[2])))
