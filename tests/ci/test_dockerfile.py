"""docker/Dockerfile：Debian が修正版を出しても、イメージを作り直せること。"""

import re
from pathlib import Path

DOCKERFILE = Path(__file__).resolve().parents[2] / "docker/Dockerfile"


def test_apt_versions_accept_debian_fixes() -> None:
    """古い版は配布元から消えるので、Debian の番号まで固定すると、ある日イメージが作れなくなる。"""
    text = DOCKERFILE.read_text(encoding="utf-8").replace("\\\n", " ")
    installs = re.findall(r"apt-get install ([^&\n]*)", text)
    pinned = re.findall(r"[\w.+-]+=[^\s'\"]+", " ".join(installs))
    assert pinned == ["rustc=1.85.1+*"]
