"""コミットの前に流す、速い検査。変えたファイルの種類から、流す検査を選ぶ。

使い方：uv run python tools/quick.py（選ぶだけで流さないときは --list）
変えたファイルは、origin/main から分かれたあとのコミットと、コミットしていない変更の両方。
検査のコマンドは tools/check.sh に書き、ここでは名前を選ぶ。
種類の分からないファイルが1つでもあれば、全部を流す。

見つけられないこと：結合・攻撃・ファジング・本当の時計のテストで初めて落ちるもの。
push の前の全体の検査で見る。
"""

import io
import os
import re
import subprocess
import sys
import time
from collections.abc import Iterable
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from typing import TextIO

ROOT = Path(__file__).resolve().parents[1]
CHECK = ("docker", "compose", "run", "--rm", "-T", "dev", "sh", "tools/check.sh")
# コンテナでなく手元で、コンテナの検査と同時に流す。
# 文書のテストは多くのファイルを読み、コンテナの中だと何倍もかかる
HOST = {
    "hooks": ("node", "--test", "tests/hooks/*.test.mjs"),
    "docs": (sys.executable, "-m", "pytest", "-q", "-p", "no:cacheprovider", "tests/docs"),
}

# どのファイルを変えても流す。守りを外す確かめの「元の文」が、コードに残っているか（約2秒）と、
# 文書のテスト（C の写し・図や表の数・見直しの記録にファイルが全部載っているか。約40秒）
ALWAYS = {"mutation-texts", "docs"}
PYTHON = {"ruff", "ruff-format", "mypy"}
C = {
    *("unit", "unit-freertos", "warnings", "model", "c-rules", "c-includes"),
    *("clang-format", "clang-format-generated", "cppcheck", "cppcheck-style"),
    *("clang-tidy", "clang-tidy-freertos", "misra-scope"),
    *("misra-ecu_a", "misra-ecu_b", "misra-freertos"),
}
# tests/ci/ の全部。名前を分けた2つのうち、mutation-texts は ALWAYS にある
CI = {"ci-config", "misra-scope"}
TOOLS = CI | {"checks"}

# tests/gen/ の全部。時間がかかるので、名前を2つに分けて同時に流す
GEN = {"generator", "generated-code"}

# 先に当てはまった行を使う。どれにも当てはまらないファイルは、全部を流す
KINDS: list[tuple[str, set[str]]] = [
    # 決まりの上限・逸脱の一覧・コマンドの説明を、道具のテストが読んで比べている
    (r"docs/standard/03-.*\.md|CLAUDE\.md|\.claude/skills/story/SKILL\.md", CI),
    (r"docs/standard/04-.*\.md", {"generator"}),
    (r"docs/.*|[^/]+\.md|LICENSE|\.claude/(?:agents|skills)/.*\.md|\.github/[^/]+\.md", ALWAYS),
    (r"\.claude/hooks/.*|\.claude/settings\.json|tests/hooks/.*", {"hooks"}),
    # BSW の名前・上限・ビルドの指定を、生成器と警告のテストが読んで比べている
    (r"CMakeLists\.txt", C | GEN | {"checks"}),
    (r"bsw/.*\.[ch]|\.clang-format", C | GEN),
    (r"(?:ecu_a|ecu_b|tests)/.*\.[ch]", C),
    (r"tests/model/.*", {"model"} | PYTHON),
    (r"tools/vecugen/.*|config/(?:system\.yaml|schema/.*)", C | GEN | PYTHON),
    (r"tools/ide_setup\.py|\.vscode/.*", {"generator"} | PYTHON),
    (r"tests/gen/.*\.py", GEN | PYTHON),
    (r"tests/docs/.*\.py", PYTHON),
    (r"tests/checks/.*\.py", {"checks"} | PYTHON),
    (r"tests/integration/.*\.py", {"integration"} | PYTHON),
    (r"tests/(?:ci|mutation)/.*\.py|\.github/workflows/.*", CI | PYTHON),
    # C を見る道具と表。道具のテストだけでなく、今の C にも当て直す
    (r"tools/(?:c_\w+\.py|(?:misra|static|warnings|check)\.sh)", C | TOOLS | PYTHON),
    (r"config/[\w-]+\.(?:yaml|txt)", C | TOOLS | PYTHON),
    (r"tools/(?:quick|judge|new_versions|audit_native|coverage_gaps|timing_table)\.py", TOOLS | PYTHON),
]


def checks_for(file: str) -> set[str] | None:
    """1つのファイルを変えたときに流す検査。種類が分からなければ None。"""
    return next((checks for pattern, checks in KINDS if re.fullmatch(pattern, file)), None)


def select(files: Iterable[str]) -> tuple[set[str], list[str]]:
    """流す検査と、種類の分からないファイル。分からないものがあれば、呼ぶ側が全部を流す。"""
    chosen, unknown = set(ALWAYS), []
    for file in files:
        checks = checks_for(file)
        if checks is None:
            unknown.append(file)
        else:
            chosen |= checks
    return chosen, unknown


def git(*arguments: str) -> str:
    return subprocess.run(  # noqa: S603  流すのは、いつも git だけ
        ["git", *arguments],  # noqa: S607
        cwd=ROOT,
        check=True,
        capture_output=True,
        text=True,
        encoding="utf-8",
    ).stdout


def changed() -> list[str]:
    """変えた・足した・消したファイル。名前を変えたときは、前の名前も入れる。"""
    base = git("merge-base", "origin/main", "HEAD").strip()
    tracked = git("diff", "--name-only", "--no-renames", "-z", base)
    added = git("ls-files", "--others", "--exclude-standard", "-z")
    return sorted({file for file in (tracked + added).split("\0") if file})


def commands(chosen: set[str], unknown: list[str]) -> dict[str, tuple[str, ...]]:
    """表示の名前 → 流すコマンド。種類の分からないファイルがあれば、検査の名前を渡さずに全部を流す。"""
    if unknown:
        return {"hooks": HOST["hooks"], "check.sh": CHECK}
    picked = {name: command for name, command in HOST.items() if name in chosen}
    return {**picked, "check.sh": (*CHECK, *sorted(chosen - HOST.keys()))}


def run(command: tuple[str, ...]) -> tuple[int, str]:
    """流して、終了コードと出力を返す。Windows でも、Python の検査に UTF-8 で書かせて読む。"""
    done = subprocess.run(  # noqa: S603  流すのは、上の表のコマンドだけ
        command,
        cwd=ROOT,
        env={**os.environ, "PYTHONIOENCODING": "utf-8"},
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
        encoding="utf-8",
        errors="replace",
    )
    return done.returncode, done.stdout.rstrip()


def run_all(picked: dict[str, tuple[str, ...]]) -> bool:
    """同時に流す。1つ落ちても、残りの結果も出す（直すものを、1回で全部知るため）。"""
    with ThreadPoolExecutor(len(picked)) as pool:
        results = dict(zip(picked, pool.map(run, picked.values()), strict=True))
    for name, (code, output) in results.items():
        # check.sh は、自分で1行ずつ OK／NG を出す。ほかは、落ちたときだけ全部を見せる
        print(output if code or name == "check.sh" else f"OK {name}")
        if code:
            print(f"NG {name}")
    return all(code == 0 for code, _ in results.values())


def keep_writing(stream: TextIO) -> None:
    """Windows でファイルに書くと、✖ などの文字コード 932 にない字で止まる。その字だけ番号で出す。"""
    if isinstance(stream, io.TextIOWrapper):
        stream.reconfigure(errors="backslashreplace")


def main(arguments: list[str]) -> int:
    if arguments not in ([], ["--list"]):
        print(__doc__)
        return 2
    files = changed()
    if not files:
        print("変えたファイルがない")
        return 0
    chosen, unknown = select(files)
    print(f"変えたファイル {len(files)}個")
    if unknown:
        print(f"種類の分からないファイルがあるので、全部を流す：{'、'.join(unknown)}", flush=True)
    else:
        print(f"流す検査：{'・'.join(sorted(chosen))}", flush=True)
    if arguments:
        return 0
    start = time.monotonic()
    ok = run_all(commands(chosen, unknown))
    print(f"{'OK' if ok else 'NG'} 速い検査（{round(time.monotonic() - start)}秒）")
    return 0 if ok else 1


if __name__ == "__main__":
    keep_writing(sys.stdout)
    sys.exit(main(sys.argv[1:]))
