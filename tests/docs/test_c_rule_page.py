"""C の書き方の決まり（docs/standard/03-c-rules.md）に、書き足りない所がないかを確かめる。"""

import re
from pathlib import Path

PAGE = (Path(__file__).parents[2] / "docs/standard/03-c-rules.md").read_text(encoding="utf-8")
RULES = re.split(r"^### ", PAGE, flags=re.MULTILINE)[1:]
OLD_NUMBERS = [str(number) for number in range(1, 51)] + list("ABCDE") + ["なし"] * 9


def test_every_rule_has_reason_and_both_examples() -> None:
    parts = (
        r"^\*\*決まり\*\*：\S",
        r"^\*\*理由\*\*：\S",
        r"^\*\*NG の例\*\*\n\n```c\n(?!```)",
        r"^\*\*OK の例\*\*\n\n```c\n(?!```)",
    )
    lacking = [
        (rule.split("\n", 1)[0], part)
        for rule in RULES
        for part in parts
        if len(re.findall(part, rule, re.MULTILINE)) != 1
    ]
    assert lacking == []


def test_no_number_is_lost() -> None:
    """前の番号が、全部、1回ずつ載っている。章の中の番号は、01 から続く。"""
    heads = [re.match(r"C(\d\d)-(\d\d)（旧(\w+)）\n", rule) for rule in RULES]
    found = [head.groups() for head in heads if head]
    assert len(found) == len(RULES)
    assert sorted(old for _, _, old in found) == sorted(OLD_NUMBERS)
    chapters = sorted({chapter for chapter, _, _ in found})
    for chapter in chapters:
        numbers = [int(number) for name, number, _ in found if name == chapter]
        assert numbers == list(range(1, len(numbers) + 1))


def test_other_pages_have_right_count() -> None:
    """決まりの件数を書いたほかの文書も、同じ数。"""
    docs = Path(__file__).parents[2] / "docs"
    for name in (
        "standard/README.md",
        "standard/03-coding.md",
        "standard/03-c-rules.md",
        "design/build-and-test.md",
    ):
        found = re.findall(r"C の書き方の決まり(\d+)件", (docs / name).read_text(encoding="utf-8"))
        assert found and set(found) == {str(len(RULES))}, name


def test_counts_per_tool_add_up() -> None:
    """確かめる道具ごとの件数の合計が、決まりの件数と同じ。設計の説明の数も、同じ表と同じ。"""
    table = PAGE.split("## 確かめる道具")[1].split("\n## ")[0]
    counts = re.findall(r"^\| .+? \| (\d+) \| ", table, re.MULTILINE)
    assert sum(int(count) for count in counts) == len(RULES)
    design = (Path(__file__).parents[2] / "docs/design/build-and-test.md").read_text(encoding="utf-8")
    assert f"{len(RULES)}件のうち{counts[0]}件は" in design


def test_table_of_contents_has_right_counts() -> None:
    rows = re.findall(r"^\| \[(C\d\d)\]\(#\S+\) \| .+ \| (\d+) \|$", PAGE, re.MULTILINE)
    assert rows == [(chapter, str(sum(rule.startswith(chapter) for rule in RULES))) for chapter, _ in rows]
    assert sum(int(count) for _, count in rows) == len(RULES)
