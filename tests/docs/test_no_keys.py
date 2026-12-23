"""リポジトリに、鍵のファイルを置いていないことを確かめる（SWR-034）。中身ではなく、名前で見る。"""

import re
from collections.abc import Iterable
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[2]
# Git の対象外のフォルダ。コンテナの中では git が使えないことがあるので、名前で除く
IGNORED = {".git", "keys", "secrets", "private", "build", "tmp", ".venv", "worktrees", "node_modules"}
KEY_NAMES = re.compile(r"(key_(\w+_)?\d+\.(bin|new)|.*\.(pem|key|p12|pfx)|id_(rsa|ed25519).*)", re.IGNORECASE)


def find_keys(root: Path) -> Iterable[Path]:
    for folder, folders, files in root.walk():
        folders[:] = [f for f in folders if f not in IGNORED]
        yield from (folder / name for name in files if KEY_NAMES.fullmatch(name))


def test_no_key_files_in_repository() -> None:
    assert list(find_keys(ROOT)) == []


@pytest.mark.parametrize("name", ["key_1.bin", "key_ecu_a_1.bin", "key_ecu_a_1.new", "a.pem", "A.KEY"])
def test_key_file_is_found(name: str, tmp_path: Path) -> None:
    (tmp_path / "docs").mkdir()
    (tmp_path / "docs" / name).touch()
    (tmp_path / "docs/key_tool.py").touch()
    assert [p.name for p in find_keys(tmp_path)] == [name]
