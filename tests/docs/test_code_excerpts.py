"""設計判断の文書（docs/design/）に載せた C の抜粋が、今のコードにそのままあることを確かめる。

コードを直して抜粋を直し忘れると、文書が古い動きを説明し続けるため。
"""

import re
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[2]
BLOCK = re.compile(r"^```c\n(.*?)^```", re.MULTILINE | re.DOTALL)


def squeeze(text: str) -> str:
    """字下げと改行の違いをなくす。"""
    return " ".join(text.split())


EXCERPTS = [
    pytest.param(block[1], id=f"{page.name}:{text[: block.start()].count(chr(10)) + 1}")
    for page in sorted((ROOT / "docs/design").glob("*.md"))
    for text in [page.read_text(encoding="utf-8")]
    for block in BLOCK.finditer(text)
]


@pytest.fixture(scope="module")
def code() -> list[str]:
    # git は使わない。開発用のコンテナの中では、フォルダの持ち主が違うので git が動かない
    folders = [ROOT / name for name in ("bsw", "ecu_a", "ecu_b", "tests")]
    files = [file for folder in folders for file in folder.rglob("*.[ch]")]
    return [squeeze(file.read_text(encoding="utf-8")) for file in files]


@pytest.mark.parametrize("excerpt", EXCERPTS)
def test_excerpt_is_in_the_code(excerpt: str, code: list[str]) -> None:
    assert any(squeeze(excerpt) in text for text in code), "今のコードにない。コードから写し直す"


def test_excerpts_are_found() -> None:
    assert EXCERPTS
