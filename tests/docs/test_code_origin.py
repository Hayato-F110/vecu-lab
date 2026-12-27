"""外の部品の一覧（docs/standard/07-code-origin.md）の版が、イメージを作る Dockerfile と同じことを確かめる。

片方だけを上げると、公開された脆弱性を調べる版や、ライセンスを確かめた版が、使っている版と違ってしまう。
"""

import re
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[2]
TABLE = (ROOT / "docs/standard/07-code-origin.md").read_text(encoding="utf-8")
DOCKERFILE = (ROOT / "docker/Dockerfile").read_text(encoding="utf-8")


@pytest.mark.parametrize(
    ("in_table", "in_dockerfile"),
    [
        (r"FreeRTOS V([\d.]+\d)", r"--branch V([\d.]+\d) \S+FreeRTOS-Kernel"),
        (r"wolfSSL v([\d.]+-stable)", r"--branch v([\d.]+-stable) \S+wolfssl"),
        (r"Unity v([\d.]+\d)", r"--branch v([\d.]+\d) \S+Unity"),
        (r"`rustc` だけは ([\d.]+\d)", r"rustc=([\d.]+\d)\+"),
    ],
)
def test_versions_match_the_dockerfile(in_table: str, in_dockerfile: str) -> None:
    written = re.findall(in_table, TABLE)
    used = re.findall(in_dockerfile, DOCKERFILE)
    assert len(used) == 1
    assert written == used
