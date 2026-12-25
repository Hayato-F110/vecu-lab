"""守りを外す確かめ（tests/mutation/mutants.py）の「元の文」が、今のコードにあることを確かめる。

コードの形を変えて元の文がなくなると、その守りは外せず、確かめたことにならない。
全部を流すと長くかかるので、文があるかだけを先に見る。
"""

from collections.abc import Iterator
from pathlib import Path

import mutants

ROOT = Path(__file__).resolve().parents[2]


def changes() -> Iterator[tuple[str, tuple[str, ...]]]:
    """壊し方の名前と、書き換え（ファイル、元の文、外した文。4つ目があれば、元の文の数）。"""
    for group in (mutants.MUTANTS, mutants.GEN_MUTANTS, mutants.AUDIT_MUTANTS):
        yield from group.items()
    for name, (_, _, change) in mutants.FUZZ_MUTANTS.items():
        yield from [(name, change)] if change is not None else []
    for name, (_, _, several) in mutants.OS_MUTANTS.items():
        yield from ((name, change) for change in several)


def test_every_original_text_is_in_the_code() -> None:
    wrong = []
    for name, (file, old, _, *rest) in changes():
        found = (ROOT / file).read_text(encoding="utf-8").count(old)
        if found != (rest[0] if rest else 1):
            wrong.append(f"{name}：{file} に {found} 個")
    assert not wrong, "\n".join(wrong)
