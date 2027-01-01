"""Jira の呼び名が、画面と同じ「作業項目」にそろっていること。前の呼び名「課題」が戻ると、初めて読む人が迷う。

当時の記録（作業日誌・ふりかえり・テストの一覧）と、規格の文の写し（対応表）は、対象にしない。
"""

import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PLACES = (
    "CLAUDE.md",
    "README.md",
    ".claude",
    "docs/backlog.md",
    "docs/claude-setup.md",
    "docs/project-risks.md",
    "docs/diagrams",
    "docs/standard",
)
OLD = "課題"
# 「解決すべき問題」の意味で使う行。（ファイル、行の一部）
KEPT: tuple[tuple[str, str], ...] = ()


def old_names(files: dict[str, str]) -> list[str]:
    return [
        f"{name}:{number}"
        for name, text in files.items()
        for number, line in enumerate(text.splitlines(), 1)
        if OLD in line and not any(name == kept and part in line for kept, part in KEPT)
    ]


def targets() -> dict[str, str]:
    listed = subprocess.run(
        ["git", "ls-files", "-z", *PLACES], cwd=ROOT, check=True, capture_output=True
    ).stdout.decode()
    names = [name for name in listed.split("\0") if name and (ROOT / name).is_file()]
    return {name: (ROOT / name).read_text(encoding="utf-8") for name in names}


def test_old_name_is_not_used() -> None:
    found = targets()
    assert {"CLAUDE.md", "docs/standard/05-process.md", ".claude/hooks/wait-needs-next.mjs"} <= found.keys()
    assert old_names(found) == []


def test_finds_old_name() -> None:
    assert old_names({"a.md": "作業項目を進める\n次の課題を進める\n"}) == ["a.md:2"]
