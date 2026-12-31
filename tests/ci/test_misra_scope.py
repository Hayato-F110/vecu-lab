"""MISRA C の検査の範囲：手書きの C に抜けがなく、違反と読めない所を見つけ、逸脱の一覧と食い違わない。"""

import re
import shutil
import subprocess
from itertools import pairwise
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[2]
CHECK = (ROOT / "tools/check.sh").read_text(encoding="utf-8").replace("\\\n", " ")
MISRA = (ROOT / "tools/misra.sh").read_text(encoding="utf-8").replace("\\\n", " ")
SUPPRESSIONS = ROOT / "config/misra-suppressions.txt"
WRITTEN = ("bsw", "ecu_a", "ecu_b")
RULE = re.compile(r"misra-c2012-(\d+\.\d+)")


def written_files() -> list[Path]:
    return [p.relative_to(ROOT) for part in WRITTEN for p in sorted((ROOT / part).rglob("*.c"))]


def checked_paths() -> set[Path]:
    """検査に渡すファイルとフォルダ。-I の後ろは、ヘッダーを探す所なので入れない。"""
    words: list[str] = []
    for ecu in ("ecu_a", "ecu_b"):
        words += MISRA.split("exec cppcheck", 1)[1].replace('"$ecu"', ecu).split()
    words += next(line for line in CHECK.splitlines() if line.startswith("run misra-freertos ")).split()
    paths = [word for before, word in pairwise(words) if before != "-I" and word.split("/")[0] in WRITTEN]
    return {Path(path) for path in paths}


def test_all_written_c_is_checked() -> None:
    """フォルダやファイルを足して、検査に渡し忘れると落ちる。"""
    checked = checked_paths()
    missed = [file for file in written_files() if not checked & {file, *file.parents}]
    assert not missed
    for ecu in ("ecu_a", "ecu_b"):
        assert (ROOT / ecu / "main.c").is_file()
    assert re.search(
        r'^for ecu in ecu_a ecu_b; do\s+run "misra-\$ecu" sh tools/misra\.sh "\$ecu" ', CHECK, re.M
    )


def deviations() -> dict[str, set[str]]:
    """逸脱の一覧（標準の 03）の、番号 → ルール。"""
    text = (ROOT / "docs/standard/03-coding.md").read_text(encoding="utf-8")
    rows = re.findall(r"^\| (DEV-\d+) \| ([^|]+) \|", text, re.MULTILINE)
    assert rows
    return {number: set(re.findall(r"\b\d+\.\d+\b", rule)) for number, rule in rows}


def suppressed() -> list[tuple[str, str, str]]:
    """検査から外す指定の、（場所、ルール、逸脱の番号）。"""
    found = []
    number = ""
    for line in SUPPRESSIONS.read_text(encoding="utf-8").splitlines():
        if line.startswith("#"):
            number = next(iter(re.findall(r"DEV-\d+", line)), "")
        elif rule := RULE.search(line):
            found.append((line, rule[1], number))
    for part in WRITTEN:
        for file in sorted((ROOT / part).rglob("*.[ch]")):
            for line in file.read_text(encoding="utf-8").splitlines():
                if "cppcheck-suppress" in line and (rule := RULE.search(line)):
                    number = next(iter(re.findall(r"DEV-\d+", line)), "")
                    found.append((f"{file.relative_to(ROOT)}: {line.strip()}", rule[1], number))
    return found


def test_every_suppression_has_a_deviation() -> None:
    listed = deviations()
    for where, rule, number in suppressed():
        assert rule in listed.get(number, set()), where


# 検査から外す指定のない逸脱。無料の道具が見ないルールか、別の名前で知らせるもの
WITHOUT_SUPPRESSION = {"DEV-006", "DEV-007", "DEV-008"}


def test_every_deviation_is_used() -> None:
    """直したあとに残った逸脱の行と、古い指定を見つける。"""
    used = {number for _, _, number in suppressed()}
    assert used | WITHOUT_SUPPRESSION == set(deviations())
    assert not used & WITHOUT_SUPPRESSION


# 010U と書くと、道具は見つけない（tests/docs/test_standard_mapping.py が探す）。
# 入れる違反と、見つかるはずの知らせ（ファイル、行の中身、知らせの名前）
PLANTED = [
    ("bsw/platform/EcuM_Memory.c", "static const uint32_t Planted = 010;", "misra-c2012-7.1"),
    ("bsw/crypto/Crypto.c", "static const uint32_t Planted = 010;", "misra-c2012-7.1"),
    ("ecu_a/main.c", "static const uint32_t Planted = 010;", "misra-c2012-7.1"),
    ("bsw/platform/EcuM_Standard.c", "static char Planted[UNKNOWN_LENGTH];", "misra-config"),
]


def copy_sources(source: Path, target: Path) -> None:
    """検査に渡すフォルダを写す。cppcheck が動いている間だけ置くファイルは除く。"""
    shutil.copytree(source, target, ignore=shutil.ignore_patterns("*.dump", "*.ctu-info"))


def test_copy_leaves_out_what_cppcheck_is_writing(tmp_path: Path) -> None:
    """別の検査が同時に作って消す途中のファイルを、写さない。写す間に消えると、違反と関係なく落ちる。"""
    source = tmp_path / "source"
    (source / "part").mkdir(parents=True)
    for name in ("Part.c", "Part.c.123.dump", "Part.c.123.ctu-info"):
        (source / "part" / name).touch()
    copy_sources(source, tmp_path / "copy")
    assert [p.name for p in (tmp_path / "copy/part").iterdir()] == ["Part.c"]


@pytest.mark.only_in_image
def test_planted_violations_are_found(tmp_path: Path) -> None:
    """広げた所の違反と、道具が知らない定数（中を読めない所）で、検査が落ちる。"""
    # 元のファイルは変えず、写しに違反を入れる
    for part in (*WRITTEN, "config", "tools"):
        copy_sources(ROOT / part, tmp_path / part)
    copy_sources(ROOT / "build/cmake/generated", tmp_path / "generated")
    lines = {}
    for name, code, _ in PLANTED:
        text = (tmp_path / name).read_text(encoding="utf-8")
        (tmp_path / name).write_text(f"{text}{code}\n", encoding="utf-8")
        lines[name] = text.count("\n") + 1
    run = subprocess.run(
        ["sh", "tools/misra.sh", "ecu_a", "generated"],
        cwd=tmp_path,
        capture_output=True,
        text=True,
        check=False,
    )
    assert run.returncode == 1
    for name, _, expected in PLANTED:
        assert re.search(
            rf"^{re.escape(name)}:{lines[name]}:.*\[{re.escape(expected)}\]", run.stderr, re.M
        ), name
