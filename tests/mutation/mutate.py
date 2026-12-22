"""守りを1つずつ外し、テストが落ちることを確かめる（テストが本当に守りを見ているかの確かめ）。

コンテナの中で流す：docker compose run --rm dev python tests/mutation/mutate.py
元のファイルは変えない。写しを /tmp に作り、そこで壊してビルドし、テストを流す。
"""

import os
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PARALLEL = 4
SEC = "bsw/secpdu/SecPdu.c"
SWC = "ecu_b/swc/SmartUnlock.c"
RTE = "tools/vecugen/templates/Rte.c.j2"

# 守りの名前 → （ファイル、元の文、外した文）
MUTANTS: dict[str, tuple[str, str, str]] = {
    "SWR-010 認証の結果を見ない": (
        "bsw/csm/Csm.c",
        "return (key == NULL) ? E_NOT_OK : Crypto_Decrypt(key, in, tag, output);",
        "(void)Crypto_Decrypt(key, in, tag, output);\n    return E_OK;",
    ),
    "SWR-011 AAD に CAN ID を入れない": (
        SEC,
        "PutBigEndian(&aad[0], message->canId, 4U);",
        "PutBigEndian(&aad[0], 0U, 4U);",
    ),
    "SWR-012 再送を見ない": (SEC, "if (counter <= Counter[messageIndex])", "if (counter == 0U)"),
    "SWR-012 同じ値を受け入れる": (
        SEC,
        "if (counter <= Counter[messageIndex])",
        "if (counter < Counter[messageIndex])",
    ),
    "SWR-012 認証の前にカウンターを進める": (
        SEC,
        "        BuildNonceAndAad(message, counter, nonce, aad);",
        "        Counter[messageIndex] = counter;\n        BuildNonceAndAad(message, counter, nonce, aad);",
    ),
    "SWR-013 受け手が保存しない": (
        SEC,
        "else if (NvM_WriteCounter(message->dataId, counter) != E_OK)",
        "else if (false)",
    ),
    "SWR-013 壊れた値でも起動する": (SEC, "if (read == E_NOT_OK)", "if (read == 0xFFU)"),
    "SWR-014 送り手が先に保存しない": (
        SEC,
        "else if (current >= ReservedTo[messageIndex])",
        "else if (false)",
    ),
    "SWR-014 使い切りを見ない": (SEC, "if (current > (UINT64_MAX - COUNTER_RESERVE))", "if (false)"),
    "SWR-015 値の範囲を見ない": (RTE, "    return valid;", "    (void)valid;\n    return true;"),
    "SWR-016 1周期の上限を下げすぎる": (
        "bsw/platform/CanIf.c",
        "#define MAX_FRAMES_PER_TICK (64U)",
        "#define MAX_FRAMES_PER_TICK (1U)",
    ),
    "SWR-003 1周期早く施錠する": (
        SWC,
        "ElapsedTicks >= RELOCK_TIMEOUT_TICKS",
        "(ElapsedTicks + 1U) >= RELOCK_TIMEOUT_TICKS",
    ),
    "SWR-003 1周期遅く施錠する": (
        SWC,
        "ElapsedTicks >= RELOCK_TIMEOUT_TICKS",
        "ElapsedTicks > RELOCK_TIMEOUT_TICKS",
    ),
    "SWR-005 数え直さない": (SWC, "    ElapsedTicks = 0U;\n    Current = (door", "    Current = (door"),
    "SWR-006 不明でも施錠する": (SWC, "if (door == DOORSTATE_CLOSED)", "if (door != DOORSTATE_OPEN)"),
    "SWR-006 読めない値で前の値を使う": (RTE, "_UNKNOWN;", "_CLOSED;"),
}


def test_copy(name: str, work: Path) -> str:
    """写しを作って壊し、テストの結果を返す：通った／落ちた／ビルドできない。"""
    shutil.copytree(
        ROOT, work, ignore=shutil.ignore_patterns("build", ".git", ".venv", "tmp", ".claude", "docs")
    )
    if name:
        file, old, new = MUTANTS[name]
        text = (work / file).read_text(encoding="utf-8")
        if text.count(old) != 1:
            return f"設定の誤り（元の文が {text.count(old)} 個ある）"
        (work / file).write_text(text.replace(old, new), encoding="utf-8")
    build = work / "build/cmake"
    env = {
        **os.environ,
        "PYTHONPATH": str(work / "tools"),
        "VECU_BUILD_DIR": str(build),
    }

    def run(*command: str) -> bool:
        return subprocess.run(command, cwd=work, env=env, capture_output=True, timeout=300).returncode == 0

    python = "-DPython3_EXECUTABLE=/opt/venv/bin/python"
    if not (
        run("cmake", "-S", ".", "-B", str(build), "-G", "Ninja", python)
        and run("cmake", "--build", str(build), "-j2")
    ):
        return "ビルドできない"
    unit = run("ctest", "--test-dir", str(build))
    # 本当の時計で10秒待つテストは、ここでは要らない
    integration = run("python", "-m", "pytest", "tests/integration", "-x", "-q", "-k", "not real_time")
    return "通った" if unit and integration else "落ちた"


def main() -> int:
    failed = 0
    with tempfile.TemporaryDirectory() as base, ThreadPoolExecutor(PARALLEL) as pool:
        names = ["", *MUTANTS]
        results = pool.map(lambda pair: test_copy(pair[1], Path(base) / str(pair[0])), enumerate(names))
        for name, result in zip(names, results, strict=True):
            ok = result == ("落ちた" if name else "通った")
            failed += not ok
            print(f"{'OK' if ok else 'NG'} {name or '何も外さない'}：{result}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
