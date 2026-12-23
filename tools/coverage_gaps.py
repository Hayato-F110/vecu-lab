"""テストが通っていない行と分岐を、仕分けの表と突き合わせて Markdown で出す（DTE-36）。

使い方：python tools/coverage_gaps.py <gcovr の JSON> <仕分けの表（docs/coverage-gaps.md）>
割合や未仕分けの数では落とさない。落とすのは、結果を読めないときだけ。
仕分けは、ファイルと行の文で突き合わせる（行の番号は、関係のない変更でもずれるため）。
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


def read_sorted(path: Path) -> dict[tuple[str, str], str]:
    """仕分けの表の（ファイル、行の文）→ 仕分け。"""
    rows = re.findall(
        rf"^\| (\S+) \| (`.+?`) \| ({'|'.join(SORTS)}) \| ", path.read_text(encoding="utf-8"), re.MULTILINE
    )
    return {(file, text): sort for file, text, sort in rows}


def main(report: Path, table: Path) -> int:
    files = json.loads(report.read_text(encoding="utf-8"))["files"]
    lines = [(f["file"], line) for f in files for line in f["lines"] if not line.get("gcovr/noncode")]
    if not lines:
        raise ValueError("測った行が1つもない")
    decided = read_sorted(table)
    used, output, unsorted = set(), [], 0
    for file, line in lines:
        kind = gap(line)
        if kind:
            text = cell(Path(file).read_text(encoding="utf-8").splitlines()[line["line_number"] - 1])
            sort = decided.get((file, text), "未仕分け")
            used.add((file, text))
            unsorted += sort == "未仕分け"
            output.append(f"| {file}:{line['line_number']} | {text} | {kind} | {sort} |")
    print("\n## 通っていない行と分岐\n")
    print(f"未仕分け：{unsorted} 件（全部で {len(output)} 件）。仕分けの理由は {table.as_posix()}\n")
    print("| 場所 | 行の文 | 通っていないもの | 仕分け |\n| --- | --- | --- | --- |")
    print("\n".join(output))
    for file, text in decided.keys() - used:
        print(f"\nもう通っている：{file} {text}（表から外す）")
    return 0


if __name__ == "__main__":
    sys.exit(main(Path(sys.argv[1]), Path(sys.argv[2])))
