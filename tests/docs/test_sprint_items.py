"""スプリントの中の日程の図（docs/backlog.md）：作業項目の顔ぶれと期間が、同じ文書の表と食い違っていないか。

開始日と期限の正本は Jira。ここでは、Jira とは比べられない（テストから Jira を読まないため）。
"""

import re
from datetime import date, timedelta
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
BACKLOG = ROOT / "docs/backlog.md"
# 図の1本の帯。例：「DTE-97 コミットの前の速い検査 :active, 2027-01-01, 2d」
BAR = re.compile(r"^ +DTE-(\d+) [^:\n]+ :(?:(?:active|done|crit), )*(\d{4}-\d\d-\d\d), (\d+)d$", re.MULTILINE)


def keys(text: str) -> set[int]:
    """「DTE-84〜DTE-92・DTE-94」→ 84 から 92 までと 94。"""
    found = set()
    for first, last in re.findall(r"DTE-(\d+)(?:〜DTE-(\d+))?", text):
        found |= set(range(int(first), int(last or first) + 1))
    return found


def row(text: str, sprint: int) -> list[str]:
    """表の、そのスプリントの行。欄は、スプリント・期間・ゴール・作業項目・ポイント。"""
    found = re.search(rf"^\| {sprint} \|.*$", text, re.MULTILINE)
    assert found is not None, f"スプリント{sprint}の行が表にない"
    return [cell.strip() for cell in found[0].strip("|").split("|")]


def period(cell: str) -> tuple[date, date]:
    """「2027-01-01〜01-07（…）」→ 始まりの日と終わりの日。"""
    found = re.match(r"(\d{4})-(\d\d)-(\d\d)〜(?:(\d{4})-)?(\d\d)-(\d\d)", cell)
    assert found is not None, f"期間が読めない：{cell}"
    year, month, day, end_year, end_month, end_day = found.groups()
    return date(int(year), int(month), int(day)), date(int(end_year or year), int(end_month), int(end_day))


def problems(text: str, sprint: int) -> list[str]:
    """図と表の食い違い。"""
    drawn = re.search(
        rf"^### スプリント{sprint}の日程$.*?^```mermaid\n(.*?)^```$", text, re.MULTILINE | re.DOTALL
    )
    if drawn is None:
        return [f"スプリント{sprint}の日程の図がない"]
    bars = BAR.findall(drawn[1])
    found = []
    if len(bars) != len(re.findall(r"^ +DTE-", drawn[1], re.MULTILINE)):
        found.append("読めない書き方の帯がある")
    numbers = [int(number) for number, _, _ in bars]
    _, when, _, items, _ = row(text, sprint)
    found += [f"DTE-{n}：図に2回ある" for n in sorted({n for n in numbers if numbers.count(n) > 1})]
    found += [f"DTE-{n}：表にあるのに、図にない" for n in sorted(keys(items) - set(numbers))]
    found += [f"DTE-{n}：図にあるのに、表にない" for n in sorted(set(numbers) - keys(items))]
    first, last = period(when)
    for number, start, days in bars:
        begin = date.fromisoformat(start)
        if begin < first or begin + timedelta(days=int(days) - 1) > last:
            found.append(f"DTE-{number}：スプリントの期間から外れる")
    return found


def backlog() -> str:
    return BACKLOG.read_text(encoding="utf-8")


def drawn_sprints(text: str) -> list[int]:
    return [int(number) for number in re.findall(r"^### スプリント(\d+)の日程$", text, re.MULTILINE)]


def test_drawn_items_match_the_table() -> None:
    text = backlog()
    sprints = drawn_sprints(text)
    assert sprints, "スプリントの中の日程の図が1つもない"
    for sprint in sprints:
        assert problems(text, sprint) == []


SAMPLE = """| 9 | 2027-02-01〜02-03 | ゴール | DTE-1〜DTE-3・DTE-5 | 4 |

### スプリント9の日程

```mermaid
gantt
    section 組
    DTE-1 あ :active, 2027-02-01, 2d
    DTE-2 い :2027-02-02, 1d
    DTE-3 う :2027-02-03, 1d
    DTE-5 え :crit, 2027-02-01, 3d
```
"""


def broken(old: str, new: str) -> list[str]:
    assert SAMPLE.count(old) == 1
    return problems(SAMPLE.replace(old, new), 9)


def test_differences_are_found() -> None:
    assert problems(SAMPLE, 9) == []
    assert broken("    DTE-2 い :2027-02-02, 1d\n", "") == ["DTE-2：表にあるのに、図にない"]
    assert broken("DTE-5 え", "DTE-4 え") == [
        "DTE-5：表にあるのに、図にない",
        "DTE-4：図にあるのに、表にない",
    ]
    assert broken("DTE-3 う :2027-02-03, 1d", "DTE-3 う :2027-02-03, 2d") == [
        "DTE-3：スプリントの期間から外れる"
    ]
    assert broken("DTE-1 あ :active, 2027-02-01", "DTE-1 あ :active, 2027-01-31") == [
        "DTE-1：スプリントの期間から外れる"
    ]
    assert broken("DTE-2 い :", "DTE-2 い：") == ["読めない書き方の帯がある", "DTE-2：表にあるのに、図にない"]
    assert broken("DTE-2 い", "DTE-1 い") == ["DTE-1：図に2回ある", "DTE-2：表にあるのに、図にない"]
    assert broken("### スプリント9の日程", "### 日程") == ["スプリント9の日程の図がない"]
