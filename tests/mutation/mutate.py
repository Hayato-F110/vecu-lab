"""守りを1つずつ外し、テストが落ちることを確かめる（テストが本当に守りを見ているかの確かめ）。

コンテナの中で流す：docker compose run --rm dev python tests/mutation/mutate.py
元のファイルは変えない。写しを /tmp に作り、そこで壊してビルドし、テストを流す。
"""

import os
import re
import shutil
import subprocess
import sys
import tempfile
from collections.abc import Callable, Iterable
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from time import monotonic

from mutants import AUDIT_MUTANTS, FUZZ_MUTANTS, GEN_MUTANTS, MUTANTS, OS_MUTANTS, Change

ROOT = Path(__file__).resolve().parents[2]
PARALLEL = 4
# CI の1つの組がこの秒数を超えたら、組を増やす時期だと知らせる（CI の上限は20分。準備に、別に約1分かかる）
SLOW_SECONDS = 14 * 60
GEN_TESTS = (
    "tests/ci/test_check_script.py",
    "tests/gen/test_generated_code.py",
    "tests/gen/test_reserved_names.py",
)


def make_copy(work: Path, *changes: Change | None) -> str:
    """写しを作り、changes があれば壊す。壊せなければ、その理由を返す。"""
    shutil.copytree(
        ROOT, work, ignore=shutil.ignore_patterns("build", ".git", ".venv", "tmp", ".claude", "docs")
    )
    for change in changes:
        if change is None:
            continue
        file, old, new, *rest = change
        text = (work / file).read_text(encoding="utf-8")
        if text.count(old) != (rest[0] if rest else 1):
            return f"設定の誤り（元の文が {text.count(old)} 個ある）"
        (work / file).write_text(text.replace(old, new), encoding="utf-8")
    return ""


def fuzz_copy(name: str, work: Path) -> str:
    """写しを壊してファジングの短い版を流し、止まった番号か、1回も起きなかった出来事を返す。"""
    ecu, rule, change = FUZZ_MUTANTS[name]
    error = make_copy(work, change)
    if error:
        return error
    env = {**os.environ, "FUZZ_BUILD": str(work / "build/fuzz")}
    if rule.startswith(("F-", "C-RUST")):
        # 期待した決まりだけを見る。ほかの決まりが先に破れた入力は、そこで捨てる
        env["FUZZ_ONLY"] = rule
    run = subprocess.run(
        ["sh", "tools/fuzz.sh", *([ecu] if ecu in ("parse", "line") else ["short", ecu])],
        cwd=work,
        env=env,
        capture_output=True,
        timeout=600,
    )
    output = (run.stdout + run.stderr).decode(errors="replace")
    if run.returncode == 0:
        return "止まらない"
    if "NG fuzz-build" in output:
        return "ビルドできない"
    # メモリーの検査（ASan・UBSan）が止めたものは F-1
    if "ERROR: AddressSanitizer" in output or "runtime error:" in output:
        return "F-1"
    found = re.search(r"^(?:VIOLATION|MISSING) (\S+)", output, re.MULTILINE)
    if not found and "比べるための短い実行で止まった" in output:
        return "比べる前に止まった"
    return found.group(1) if found else f"止まったが、番号が分からない（{output.strip()[-200:]}）"


def test_copy(name: str, work: Path) -> str:
    """写しを作って壊し、テストの結果を返す：通った／落ちた／ビルドできない。"""
    error = make_copy(work, MUTANTS[name] if name else None)
    if error:
        return error
    build = work / "build/cmake"
    env = {
        **os.environ,
        "PYTHONPATH": str(work / "tools"),
        "VECU_BUILD_DIR": str(build),
    }

    def run(*command: str) -> bool:
        done = subprocess.run(command, cwd=work, env=env, capture_output=True, timeout=300)
        if done.returncode and not name:
            # 何も外さない版は落ちないはずなので、落ちたら理由を全部残す
            print((done.stdout + done.stderr).decode(errors="replace"), flush=True)
        return done.returncode == 0

    python = "-DPython3_EXECUTABLE=/opt/venv/bin/python"
    if not (
        run("cmake", "-S", ".", "-B", str(build), "-G", "Ninja", python)
        and run("cmake", "--build", str(build), "-j2")
    ):
        return "ビルドできない"
    # 単体で落ちたら、もう見つかっているので、時間のかかる結合は流さない
    # 壊した版が固まることもある。固まったら、落ちたと数える
    if not run("ctest", "--test-dir", str(build), "--timeout", "60", "--output-on-failure"):
        return "落ちた"
    # 本当の時計で10秒待つテストは、ここでは要らない
    integration = run("python", "-m", "pytest", "tests/integration", "-x", "-q", "-m", "not realtime")
    return "通った" if integration else "落ちた"


def os_copy(name: str, work: Path) -> str:
    """写しで OS の層を壊し、その版のテスト（単体の test_os*.c と、書き出しの中断の結合1件）の結果を返す。"""
    version, _, changes = OS_MUTANTS[name]
    error = make_copy(work, *changes)
    if error:
        return error
    build = str(work / "build/os")
    env = {
        **os.environ,
        "PYTHONPATH": str(work / "tools"),
        "VECU_BUILD_DIR": build,
        "VECU_OS": version,
    }

    def run(*command: str) -> bool:
        return subprocess.run(command, cwd=work, env=env, capture_output=True, timeout=300).returncode == 0

    targets = ["test_os", "test_os_limit", "ecu_b", *(["test_os_clock"] if version == "freertos" else [])]
    options = ("-G", "Ninja", "-DPython3_EXECUTABLE=/opt/venv/bin/python", f"-DVECU_OS={version}")
    if not (
        run("cmake", "-S", ".", "-B", build, *options)
        and run("cmake", "--build", build, "--target", *targets)
    ):
        return "ビルドできない"
    tests = ("ctest", "--test-dir", build, "-R", "^test_os", "--no-tests=error", "--timeout", "60")
    if not run(*tests):
        return "落ちた"
    stalled = ("python", "-m", "pytest", "tests/integration/test_os_version.py", "-q", "-k", "lose_output")
    return "通った" if version == "own" or run(*stalled) else "落ちた"


def run_tests(work: Path, *tests: str) -> str:
    """写しで、ビルドの要らないテストだけを流す。"""
    command = ["python", "-m", "pytest", *tests, "-x", "-q", "-p", "no:cacheprovider"]
    env = {**os.environ, "PYTHONPATH": str(work / "tools")}
    run = subprocess.run(command, cwd=work, env=env, capture_output=True, timeout=300)
    # 1 は「落ちたテストがある」。ほかの番号は、テストを読めないなどの別の失敗
    return {0: "通った", 1: "落ちた"}.get(run.returncode, f"テストを流せない（{run.returncode}）")


def audit_copy(name: str, work: Path) -> str:
    """部品の脆弱性の検査を弱め、tests/ci の結果を返す。

    観点の判定・MISRA C の範囲のテストは、写しにない docs/ や build/ を読むので除く。
    C の決まりのテスト（見本も）は、脆弱性の検査と関係がなく、1回に2分を超えるので除く。
    元の文があるかのテスト（それを呼ぶ速い検査のテストも）は、壊しただけで落ちるので除く。
    """
    error = make_copy(work, AUDIT_MUTANTS[name] if name else None)
    return error or run_tests(
        work,
        "tests/ci",
        "--ignore-glob=*/test_c_rules*.py",
        "--ignore=tests/ci/test_judge.py",
        "--ignore=tests/ci/test_misra_scope.py",
        "--ignore=tests/ci/test_mutation_texts.py",
        "--ignore=tests/ci/test_quick.py",
    )


def gen_copy(name: str, work: Path) -> str:
    """写しで生成器を壊し、生成した C を確かめるテストの結果を返す。"""
    error = make_copy(work, GEN_MUTANTS[name] if name else None)
    return error or run_tests(work, *GEN_TESTS)


def fell(names: Iterable[str]) -> dict[str, str]:
    """何も壊さない版は通り、壊した版は全部落ちる、という期待。"""
    return {"": "通った", **dict.fromkeys(names, "落ちた")}


# 引数の名前 → （表示の頭、何も壊さない版の表示、写しを試す関数、壊し方の名前 → 期待する結果）。
# ファジングの何も壊さない版が止まらないことは、tools/check.sh の短い版で確かめている
GROUPS: dict[str, tuple[str, str, Callable[[str, Path], str], dict[str, str]]] = {
    "guard": ("", "何も外さない", test_copy, fell(MUTANTS)),
    "gen": ("生成した C ", "何も壊さない", gen_copy, fell(GEN_MUTANTS)),
    "os": ("OS の層 ", "", os_copy, {name: case[1] for name, case in OS_MUTANTS.items()}),
    "audit": ("脆弱性の検査 ", "何も弱めない", audit_copy, fell(AUDIT_MUTANTS)),
    "fuzz": ("ファジング ", "", fuzz_copy, {name: case[1] for name, case in FUZZ_MUTANTS.items()}),
}

# CI で同時に流す分の名前 → 守りの確かめ（guard）を等しく分けた1つと、一緒に流す区分。時間がそろうように分ける
GUARD_PARTS: dict[str, list[str]] = {f"{number}/9": [] for number in range(2, 10)}
# ほかの区分は、1つにまとめると、守りの確かめの1つ分と同じくらいの長さになる
PARTS: dict[str, list[str]] = {"1/9": ["gen", "os", "audit", "fuzz"], **GUARD_PARTS}


def selected(argument: str) -> dict[str, list[str]]:
    """流すもの（区分 → 壊し方の名前）。空の名前は、何も壊さない版。

    引数なしは全部。GROUPS の名前は、その区分だけ。PARTS の名前は、CI で同時に流すための分。
    """
    groups = {group: [*expected] for group, (_, _, _, expected) in GROUPS.items()}
    if not argument:
        return groups
    if argument in groups:
        return {argument: groups[argument]}
    if argument in PARTS:
        others = {group: groups[group] for group in PARTS[argument]}
        if argument not in GUARD_PARTS:
            return others
        # 似た壊し方は隣に並ぶので、とびとびに分けると、かかる時間がそろう
        first = [*GUARD_PARTS].index(argument)
        return {"guard": ["", *[*MUTANTS][first :: len(GUARD_PARTS)]]} | others
    raise ValueError(f"知らない引数：{argument}")


def slow_warning(argument: str, seconds: float) -> str:
    """CI の組が長くかかったときに、GitHub の画面に出す警告の行。警告が要らなければ、空の文字。"""
    if argument not in PARTS or seconds <= SLOW_SECONDS:
        return ""
    return (
        f"::warning title=守りを外す確かめが長い::{argument} が {seconds / 60:.1f} 分かかった。"
        f"上限で打ち切られる前に、組を増やす（tests/mutation/mutate.py の PARTS）"
    )


def main() -> int:
    """引数は selected を見る。"""
    argument = sys.argv[1] if len(sys.argv) > 1 else ""
    chosen = selected(argument)
    started = monotonic()
    failed = 0
    with tempfile.TemporaryDirectory() as base, ThreadPoolExecutor(PARALLEL) as pool:
        for group, names in chosen.items():
            label, nothing, copy, expected = GROUPS[group]
            works = [Path(base) / f"{group}-{number}" for number in range(len(names))]
            for name, result in zip(names, pool.map(copy, names, works), strict=True):
                ok = result == expected[name]
                failed += not ok
                print(f"{'OK' if ok else 'NG'} {label}{name or nothing}：{result}", flush=True)
    warning = slow_warning(argument, monotonic() - started)
    if warning:
        print(warning, flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
