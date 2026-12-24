"""リファクタリングのチェックリスト（docs/refactoring-*.md）に、抜けと、実際の残りとの食い違いがないことを確かめる。"""

import importlib.util
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PAGE = next((ROOT / "docs").glob("refactoring-*.md"))
SPEC = importlib.util.spec_from_file_location("judge", ROOT / "tools/judge.py")
assert SPEC and SPEC.loader
judge = importlib.util.module_from_spec(SPEC)
sys.modules["judge"] = judge
SPEC.loader.exec_module(judge)
CERT = (
    "ARR30 ARR38 INT30 INT31 INT32 INT34 ERR33 ERR34 POS54 EXP33 EXP34 MSC06 STR31 STR32 FIO47 FIO42".split()
)


def section(title: str) -> str:
    """見出しの下の文。次の、同じ深さか、より浅い見出しで終わる。"""
    text = PAGE.read_text(encoding="utf-8")
    level = title.split(" ")[0]
    start = re.search(rf"^{re.escape(title)}.*$", text, re.MULTILINE)
    assert start, f"見出しがない：{title}"
    rest = text[start.end() :]
    end = re.search(rf"^#{{1,{len(level)}}} ", rest, re.MULTILINE)
    return rest[: end.start()] if end else rest


def rows(text: str) -> list[list[str]]:
    """表の行。見出しと区切りの行も入る。"""
    lines = [line for line in text.splitlines() if line.startswith("|")]
    return [[cell.strip() for cell in line.strip("|").split("|")] for line in lines]


def checklist() -> dict[tuple[str, int], list[str]]:
    """チェックリストの行。（PR、観点の番号）→ 欄。"""
    found: dict[tuple[str, int], list[str]] = {}
    for pr in judge.PLAN:
        for row in rows(section(f"### PR {pr}："))[2:]:
            key = (pr, int(row[1].split()[0]))
            assert key not in found, f"同じ組み合わせの行が2つある：{key}"
            found[key] = row
    return found


def test_checklist_has_every_combination() -> None:
    planned = {(pr, point) for pr, points in judge.PLAN.items() for point in points}
    assert set(checklist()) == planned
    for (_, point), row in checklist().items():
        assert row[0] in ("☑", "☐")
        assert row[1] == f"{point} {judge.POINTS[point]}"
        assert len(row) == 4 and all(row), f"空の欄がある：{row}"
    done = sum(row[0] == "☑" for row in checklist().values())
    assert f"**済 {done}／{len(planned)}**" in section("## 2.")


def test_checked_rows_have_nothing_left() -> None:
    """☑ は、残りが 0 か、残す理由がある行だけ。書いた人の感想では付けられない。"""
    hits = judge.collect()
    for key, row in checklist().items():
        if row[0] == "☑":
            assert not hits.get(key) or "残すもの：" in row[3], f"{key} は、まだ {len(hits[key])} 残っている"
            assert "判定待ち" not in row[3], f"{key} は、まだ読まれていない"


def test_every_point_has_a_line() -> None:
    lines = {row[0]: row[4] for row in rows(section("## 3.")) if row[0].isdigit()}
    assert [*lines] == [str(point) for point in judge.POINTS]
    assert all(lines.values())


def test_every_file_of_started_pr_is_recorded() -> None:
    """1つでも ☑ がある PR では、見たファイルが1つも抜けていない。"""
    for pr in {pr for (pr, _), row in checklist().items() if row[0] == "☑"}:
        listed = [row[0].strip("`") for row in rows(section(f"### PR {pr} のファイル"))[2:]]
        # 道具が中を読まない、図の画像とファジングの入力も、抜けなく書く
        folders = (ROOT / "docs/images", ROOT / "tests/fuzz/regressions")
        unread = {path.relative_to(ROOT).as_posix() for folder in folders for path in folder.iterdir()}
        names = {*judge.targets(), *unread}
        assert sorted(listed) == sorted(name for name in names if judge.owner(name) == pr)


def test_cert_c_rules_are_all_checked_for_generated_code() -> None:
    table = rows(section("### PR ① の CERT C の16個"))[2:]
    assert [row[0] for row in table] == [f"{name}-C" for name in CERT]
    assert all(len(row) == 4 and all(row) for row in table)


def test_limits_match_the_lines() -> None:
    """文書に書いた線と、道具が数える線が同じ。片方だけ変えると、古い線で「残り 0」になる。"""
    lines = section("## 3. 観点と達成の線")
    for sentence in (
        f"コメントなしで{judge.COMMENT_GAP}行以上続く所が 0",
        f"{judge.MAX_FILE_LINES}行を超えるファイルと、{judge.MAX_FUNCTION_LINES}行を超える関数が 0",
        f"{judge.SAME_LINES}行以上同じ並びが 0",
    ):
        assert sentence in lines
