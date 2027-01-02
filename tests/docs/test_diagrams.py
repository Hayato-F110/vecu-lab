"""文書の図のテスト：図の写しどうし、図と状態の表が、食い違っていないか。

正本は文書の中の図。docs/diagrams/ は、ほかの資料で使うための写し。
"""

import re
from collections import Counter
from collections.abc import Callable, Mapping, MutableMapping
from functools import cache
from pathlib import Path
from types import MappingProxyType

import pytest

ROOT = Path(__file__).resolve().parents[2]
DIAGRAMS = ROOT / "docs/diagrams"
INDEX = DIAGRAMS / "README.md"
REQUIREMENTS = ROOT / "docs/standard/02-requirements.md"
SAFETY_PLAN = ROOT / "docs/standard/09-safety-plan.md"

# 状態の表にあるが、図ではわざと省くもの。（今の状態、起きたこと、次の状態）→ 省く理由
DOOR_OPEN = "解錠の要求（ドアが開）"
OMITTED = {
    ("起動", "ドアが開・不明", "起動"): "状態が変わらない（待ち続けるだけ）",
    ("起動", DOOR_OPEN, "解錠のまま"): "図のすぐ上の文で「開のときは解錠のままになる」と説明している",
    ("施錠", DOOR_OPEN, "解錠のまま"): "同上",
    ("待ち", DOOR_OPEN, "解錠のまま"): "同上",
    ("解錠のまま", DOOR_OPEN, "解錠のまま"): "同上（状態も変わらない）",
}

Move = tuple[str, str, str]
# 図の始まり。電源を入れたら「起動」の状態になる（SWR-002）
START: Move = ("[*]", "", "起動")
# 図の状態の名前（かっこの補足まで）。10秒は SWR-003
STATE_NAMES = ["起動（待つ）", "施錠", "待ち（10秒を数える）", "解錠のまま"]


def read(path: Path) -> str:
    return path.read_text(encoding="utf-8")


# 文書と図は、1回の実行で1度だけ読む（1件ごとに読み直すと、共有フォルダごしで数分かかる）。
# ほかのテストに影響しないように、書き換えられない形で返す
@cache
def documents() -> Mapping[str, str]:
    paths = [*ROOT.glob("*.md"), *(ROOT / "docs").rglob("*.md")]
    return MappingProxyType({p.relative_to(ROOT).as_posix(): read(p) for p in paths})


@cache
def copies() -> Mapping[str, str]:
    return MappingProxyType({p.name: read(p) for p in DIAGRAMS.glob("*.mmd")})


def blocks(text: str) -> list[str]:
    return re.findall(r"^```mermaid\n(.*?)^```$", text, re.MULTILINE | re.DOTALL)


def openings(text: str) -> int:
    """図の始まりの行の数。blocks が読めない書き方（字下げ・箇条書きの中・行末の空白・波線）も数える。"""
    in_list = r"(?:(?:[-*+>]|\d+[.)])[ \t]+)*"
    return len(re.findall(rf"^[ \t]*{in_list}(?:`{{3,}}|~{{3,}})[ \t]*mermaid\b", text, re.MULTILINE))


def listed(index: str) -> list[tuple[str, str]]:
    """一覧の表の、（図のファイル、載せている文書）。"""
    rows = re.findall(r"^\| \[([\w-]+\.mmd)\]\(\1\) \|.*\| \[[^\]]+\]\(([^)]+)\) \|$", index, re.MULTILINE)
    return [(name, (DIAGRAMS / link).resolve().relative_to(ROOT).as_posix()) for name, link in rows]


def copy_problems(docs: Mapping[str, str], files: Mapping[str, str], index: str) -> list[str]:
    """文書の図・写し・一覧の食い違い。"""
    rows = listed(index)
    problems = [f"{name}：一覧に {n} 回ある" for name, n in Counter(r[0] for r in rows).items() if n > 1]
    names = {name for name, _ in rows}
    problems += [f"{name}：ファイルがあるのに、一覧にない" for name in files.keys() - names]
    problems += [f"{name}：一覧にあるのに、ファイルがない" for name in names - files.keys()]
    for doc in docs.keys() | {doc for _, doc in rows}:
        text = docs.get(doc, "")
        drawn = blocks(text)
        if openings(text) != len(drawn):
            problems.append(f"{doc}：読めない書き方の図がある（行の先頭から ```mermaid だけを書く）")
        # 一覧は、文書に出てくる順に書く。順番で1つずつ比べるので、写しどうしの入れ替わりにも気づける
        copied = [(name, files[name]) for name, d in rows if d == doc and name in files]
        if len(drawn) != len(copied):
            problems.append(f"{doc}：図が {len(drawn)} 個、写しが {len(copied)} 個")
        problems += [
            f"{doc}：{n} 個目の図と {name} が違う"
            for n, (block, (name, copy)) in enumerate(zip(drawn, copied, strict=False), 1)
            if block != copy
        ]
    total = re.search(r"図(\d+)個", index)
    if total is None or int(total[1]) != len(rows):
        problems.append(f"一覧の説明の図の数が、表の {len(rows)} 個と違う")
    return problems


def plain(text: str) -> str:
    """かっこの補足を除く。例：「待ち（0秒から）」→「待ち」"""
    return re.sub(r"（[^）]*）", "", text).strip()


def details(text: str) -> set[str]:
    """かっこの補足。例：「解錠の要求（ドアが開）」→ {"ドアが開"}"""
    return set(re.findall(r"（([^）]*)）", text))


def table_moves(text: str) -> list[Move]:
    """状態の表の行（次の状態は、かっこの補足も残す）。「どの状態でも」は、全部の状態に開く。"""
    table = re.search(r"^\| 今の状態 \|.*\n\|[- |]+\|\n((?:\|.*\n)+)", text, re.MULTILINE)
    assert table is not None, "状態の表が見つからない"
    rows = [[c.strip() for c in line.strip("|").split("|")] for line in table[1].splitlines()]
    every = "どの状態でも"
    states = list(dict.fromkeys(plain(s) for r in rows for s in (r[0], r[2]) if s != every))
    return [
        (state, row[1], row[2]) for row in rows for state in (states if row[0] == every else [plain(row[0])])
    ]


def state_names(diagram: str) -> dict[str, str]:
    """図の中の短い名前 → 画面に出る名前。"""
    return {i: n for n, i in re.findall(r'^\s*state "([^"]+)" as (\w+)$', diagram, re.MULTILINE)}


def diagram_moves(diagram: str) -> list[Move]:
    """図の矢印を全部返す。説明のない矢印は「起きたこと」が空、始まりの印は [*] のまま。"""
    names = {i: plain(n) for i, n in state_names(diagram).items()}
    moves = []
    for line in diagram.splitlines():
        if "-->" in line:
            arrow, _, event = line.partition(":")
            start, _, end = (part.strip() for part in arrow.partition("-->"))
            moves.append((names.get(start, start), event.strip(), names.get(end, end)))
    return moves


def same(row: Move, arrow: Move) -> bool:
    """表の行と図の矢印が同じか。図の補足は省いてよいが、書くなら、表のその行にあるものだけ。"""
    return (row[0], plain(row[1]), plain(row[2])) == (arrow[0], plain(arrow[1]), arrow[2]) and details(
        arrow[1]
    ) <= details(row[1]) | details(row[2])


def state_problems(table: list[Move], diagram: list[Move], omitted: dict[Move, str]) -> list[str]:
    """状態の表と図の食い違い。"""
    arrows = [m for m in diagram if m != START]
    problems = [] if diagram.count(START) == 1 else ["図の始まりの矢印が、「起動」への1本でない"]
    problems += [f"図にない：{r}" for r in table if r not in omitted and not any(same(r, a) for a in arrows)]
    problems += [f"表にない矢印が図にある：{a}" for a in arrows if not any(same(r, a) for r in table)]
    problems += [f"省くと書いたのに、表にない：{r}" for r in omitted if r not in table]
    problems += [f"省くと書いたのに、図にある：{r}" for r in omitted if any(same(r, a) for a in arrows)]
    problems += [f"省く理由がない：{r}" for r, reason in omitted.items() if not reason.strip()]
    return problems


def lock_states() -> str:
    return next(b for b in blocks(read(REQUIREMENTS)) if b.startswith("stateDiagram"))


def test_diagrams_match_copies_and_index() -> None:
    assert copy_problems(documents(), copies(), read(INDEX)) == []


def lock_problems(diagram: str) -> list[str]:
    wrong = [] if list(state_names(diagram).values()) == STATE_NAMES else ["図の状態の名前が違う"]
    return wrong + state_problems(table_moves(read(REQUIREMENTS)), diagram_moves(diagram), OMITTED)


def test_lock_state_diagram_matches_table() -> None:
    assert lock_problems(lock_states()) == []


# ---- 安全の活動の図と、計画の表 ----


def activity_table(text: str) -> dict[str, tuple[set[str], str]]:
    """活動 → （先に要るもの、図の色）。"""
    table = re.search(r"^\| 活動 \| 目的 \|.*\n\|[- |]+\|\n((?:\|.*\n)+)", text, re.MULTILINE)
    assert table is not None, "活動の表が見つからない"
    found = {}
    for line in table[1].splitlines():
        cells = [c.strip() for c in line.strip("|").split("|")]
        needs = set() if cells[2] == "なし" else set(cells[2].split("・"))
        color = "ng" if "**まだない**" in cells[6] else "warn" if cells[6].startswith("一部だけ") else "ok"
        found[cells[0]] = (needs, color)
    return found


def activity_diagram(diagram: str) -> dict[str, tuple[set[str], str]]:
    nodes = {i: (name, color) for i, name, color in re.findall(r'(\w+)\["([^"]+)"\]:::(\w+)', diagram)}
    found: dict[str, tuple[set[str], str]] = {name: (set(), color) for name, color in nodes.values()}
    for start, end in re.findall(r"^ *(\w+) --> (\w+)$", diagram, re.MULTILINE):
        found[nodes[end][0]][0].add(nodes[start][0])
    return found


def before(plan: dict[str, tuple[set[str], str]], name: str) -> set[str]:
    """その活動より先に終える活動の全部。図は、たどれば分かる矢印を省くので、たどった結果で比べる。"""
    needs = plan[name][0]
    return needs.union(*(before(plan, n) for n in needs))


def activity_problems(table: dict[str, tuple[set[str], str]], diagram: str) -> list[str]:
    drawn = activity_diagram(diagram)
    if table.keys() != drawn.keys():
        return [f"表と図の活動が違う：{sorted(table.keys() ^ drawn.keys())}"]
    problems = [f"{n}：先に要るものが違う" for n in table if before(table, n) != before(drawn, n)]
    return problems + [f"{n}：あるかないかの色が違う" for n in table if table[n][1] != drawn[n][1]]


def activities() -> tuple[dict[str, tuple[set[str], str]], str]:
    return activity_table(read(SAFETY_PLAN)), read(DIAGRAMS / "safety-activities.mmd")


def test_activity_diagram_matches_table() -> None:
    assert activity_problems(*activities()) == []


def activity_lines() -> list[str]:
    return [line for line in activities()[1].splitlines() if "-->" in line or ":::" in line]


@pytest.mark.parametrize("line", activity_lines())
def test_finds_every_removed_line_of_activities(line: str) -> None:
    table, diagram = activities()
    if "-->" in line:
        assert activity_problems(table, diagram.replace(line + "\n", ""))
    else:
        assert activity_problems(table, diagram.replace(line, line.rpartition(":::")[0] + ":::base"))


# ---- 食い違いを、本当に見つけられるか（わざと壊して確かめる） ----


def arrow_lines() -> list[str]:
    return [line for line in lock_states().splitlines() if "-->" in line and "[*]" not in line]


@pytest.mark.parametrize("line", arrow_lines())
def test_finds_removed_arrow(line: str) -> None:
    broken = diagram_moves(lock_states().replace(line + "\n", ""))
    assert state_problems(table_moves(read(REQUIREMENTS)), broken, OMITTED)


def test_finds_wrong_arrow_and_stale_omission() -> None:
    table, diagram = table_moves(read(REQUIREMENTS)), diagram_moves(lock_states())
    assert state_problems(table, [*diagram, ("施錠", "10秒、ドアが不明", "待ち")], OMITTED)
    assert state_problems(table, diagram, {**OMITTED, ("施錠", "ない出来事", "待ち"): "理由"})
    assert state_problems(table, diagram, {**OMITTED, ("起動", "ドアが閉", "施錠"): "理由"})
    first = next(iter(OMITTED))
    assert state_problems(table, diagram, {**OMITTED, first: ""})
    assert state_problems(table, diagram, {k: v for k, v in OMITTED.items() if k != first})


@pytest.mark.parametrize("load", [documents, copies])
def test_reads_files_once_and_keeps_them_unchanged(load: Callable[[], Mapping[str, str]]) -> None:
    """1件ごとに読み直す形に戻ったとき（遅くなる）と、使い回す値を書き換えられる形のときに落ちる。"""
    files = load()
    assert files
    assert load() is files
    assert not isinstance(files, MutableMapping)


@pytest.mark.parametrize("name", sorted(copies()))
def test_finds_one_changed_character(name: str) -> None:
    files = dict(copies())
    files[name] = files[name][:-2] + "!" + files[name][-1:]
    assert copy_problems(documents(), files, read(INDEX))


def test_finds_unlisted_diagrams_and_wrong_count() -> None:
    docs, files, index = documents(), copies(), read(INDEX)
    row = next(line for line in index.splitlines() if line.startswith("| [lock-states.mmd]"))
    extra = "\n```mermaid\nflowchart LR\n    a --> b\n```\n"
    assert copy_problems({**docs, "docs/new.md": extra}, files, index)
    assert copy_problems(docs, {**files, "new.mmd": "flowchart LR\n"}, index)
    assert copy_problems(docs, {k: v for k, v in files.items() if k != "lock-states.mmd"}, index)
    assert copy_problems(docs, files, index.replace(row + "\n", ""))
    assert copy_problems(docs, files, index.replace(row, row + "\n" + row))
    assert copy_problems(docs, files, re.sub(r"図\d+個", "図99個", index))


@pytest.mark.parametrize(
    ("old", "new"),
    [
        ("Locked --> Wait: 解錠の要求", "Locked --> Wait: 解錠の要求（ドアが開）"),
        ("[*] --> Init", "[*] --> Locked"),
        ("待ち（10秒を数える）", "待ち（5秒を数える）"),
        ("[*] --> Init\n", ""),
        ("Hold --> Wait: 解錠の要求", "Hold --> Wait: 解錠の要求\n    Hold --> Locked"),
        ("Hold --> Wait: 解錠の要求", "Hold --> Wait: 解錠の要求\n    Hold --> [*]"),
        ("Hold --> Wait: 解錠の要求", "Hold --> Wait: 解錠の要求\n    Hold-->Locked: ドアが閉"),
    ],
)
def test_finds_wrong_condition_start_and_unlabeled_arrow(old: str, new: str) -> None:
    diagram = lock_states()
    assert diagram.count(old) == 1
    assert lock_problems(diagram.replace(old, new))


@pytest.mark.parametrize(
    "fence",
    [
        "  ```mermaid\n  a\n  ```\n",
        "```mermaid \na\n```\n",
        "- ```mermaid\n  a\n  ```\n",
        "~~~mermaid\na\n~~~\n",
    ],
)
def test_finds_diagram_written_in_unreadable_form(fence: str) -> None:
    assert copy_problems({**documents(), "docs/new.md": f"文\n\n{fence}"}, copies(), read(INDEX))


def test_finds_swapped_copies_of_one_document() -> None:
    files = copies()
    swapped = {
        **files,
        "lock-states.mmd": files["five-gates.mmd"],
        "five-gates.mmd": files["lock-states.mmd"],
    }
    assert copy_problems(documents(), swapped, read(INDEX))
