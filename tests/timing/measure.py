"""2つの測る専用の ECU をつないで動かし、処理時間の表と CSV を作る。ふだんは tools/timing.sh が呼ぶ。

使い方：python tests/timing/measure.py <ビルドの場所> <秒数> <結果のフォルダ> <鍵とカウンターの置き場所>
入力：車速は 200 ms ごと（ecu_a が送る）、解錠は1秒ごと、鍵の更新は5秒ごと。
"""

import os
import secrets
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT / "tests/integration"), str(ROOT / "tools")]

FIRST_UNLOCK_S, UNLOCK_PERIOD_S = 0.5, 1.0  # 先に、車速が届くのを待つ
FIRST_UPDATE_S, UPDATE_PERIOD_S = 1.0, 5.0
REPLY_TIMEOUT_S = 1.0
COMMON = [
    *("empty", "cycle", "receive", "frame", "deliver", "challenge"),
    *("decrypt", "encrypt", "write_key", "save_counter"),
]
# ECU → 記録に出る処理の名前。runnable の番号は、config/system.yaml に書いた順
PROBES = {
    "ecu_a": [*COMMON, "runnable_0", "runnable_1", "runnable_2"],
    "ecu_b": [*COMMON, "runnable_0"],
}


def give_inputs(bench, tool, ecus, seconds: float) -> None:
    """決まった時刻に、解錠の操作と鍵の更新を入れる。"""
    from conftest import NAMES
    from key_tool import STATUS, UPDATE

    def update(name: str, new_key: bytes) -> None:
        def exchange(frame: bytes) -> bytes | None:
            bench.frames(speed=None)  # 前の返事を、今の返事と取り違えない
            bench.inject(frame, UPDATE[name])
            end = time.monotonic() + REPLY_TIMEOUT_S
            while (left := end - time.monotonic()) > 0:
                message = bench.bus.recv(timeout=left)
                if message is not None and NAMES[message.arbitration_id] == STATUS[name]:
                    return bytes(message.data)
            return None

        if not tool.update(name, new_key, exchange):
            raise RuntimeError(f"{name} の鍵の更新が通らない")

    start = time.monotonic()
    unlock_at, update_at = FIRST_UNLOCK_S, FIRST_UPDATE_S
    while (now := min(unlock_at, update_at)) < seconds:
        time.sleep(max(0.0, start + now - time.monotonic()))
        if now == unlock_at:
            ecus["ecu_a"].send("set key_input 1")
            unlock_at += UNLOCK_PERIOD_S
        else:
            new_key = secrets.token_bytes(16)
            for name in ecus:
                update(name, new_key)
            update_at += UPDATE_PERIOD_S
    time.sleep(max(0.0, start + seconds - time.monotonic()))


def run_ecus(channel: str, seconds: float, out: Path, saves: Path) -> None:
    """本当の時計で動かす。記録は、ECU が終わるときに書く。"""
    from conftest import UNLOCKED, Bench
    from key_tool import KeyTool

    with tempfile.TemporaryDirectory(dir=saves) as work, tempfile.TemporaryDirectory(dir=saves) as nvm:
        bench = Bench(channel, Path(work), Path(nvm), realtime=True)
        KeyTool.initialize(Path(work))
        tool = KeyTool(Path(work), bench.update_keys, bench.speed_key)
        ecus = {}
        for name in PROBES:
            os.environ["VECU_TIMING_FILE"] = str(out / f"{name}.txt")
            ecus[name] = bench.start(name, manual=False)
        ecus["ecu_b"].send("set door_state 0")
        ecus["ecu_a"].send("set vehicle_speed 0")
        try:
            give_inputs(bench, tool, ecus, seconds)
            ecus["ecu_b"].history()  # 残りの行を読む
        finally:
            bench.close()
        if ("lock_command", UNLOCKED) not in ecus["ecu_b"].io_log:
            raise RuntimeError("1回も解錠していない。測った値は、正しい動きの時間ではない")


def main(build: str, seconds: str, out: str, saves: str) -> int:
    os.environ["VECU_BUILD_DIR"] = build
    os.environ["VECU_ECU_SUFFIX"] = "_timing"
    import timing_table

    folder = Path(out)
    folder.mkdir(parents=True, exist_ok=True)
    channel = f"vt{secrets.token_hex(4)}"
    ip = ["ip", "link"]
    subprocess.run([*ip, "add", channel, "mtu", "72", "type", "vcan"], check=True)
    try:
        subprocess.run([*ip, "set", channel, "up"], check=True)
        run_ecus(channel, float(seconds), folder, Path(saves))
    finally:
        subprocess.run([*ip, "del", channel], check=True)
    failed = 0
    for ecu, names in PROBES.items():
        print(f"\n### {ecu}\n", flush=True)
        failed |= timing_table.main(str(folder / f"{ecu}.txt"), str(folder / f"{ecu}.csv"), *names)
    return failed


if __name__ == "__main__":
    sys.exit(main(*sys.argv[1:]))
