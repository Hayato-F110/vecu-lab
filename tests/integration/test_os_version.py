"""OS の層の版（自作・FreeRTOS）。試している版を取り違えないことと、FreeRTOS の版だけの弱い所。"""

import os
import re
import subprocess
import time

import pytest
from conftest import BUILD, Bench

VERSION = os.environ.get("VECU_OS", "own")
SECONDS = 30
PER_SECOND = 100
LINES = 6000  # 出力は 64 KB より大きく、入力は 64 KB より小さい
STALL_SECONDS = 3


@pytest.mark.parametrize("ecu", ["ecu_a", "ecu_b"])
def test_tested_binary_has_expected_os(ecu: str) -> None:
    """ビルドの指定を忘れて、自作の版を2回試すことを防ぐ。"""
    symbols = subprocess.run(["nm", str(BUILD / ecu)], check=True, capture_output=True, text=True).stdout
    assert ("vTaskStartScheduler" in symbols) == (VERSION == "freertos")


@pytest.mark.skipif(VERSION != "freertos", reason="OS の時計の合図があるのは、FreeRTOS の版だけ")
def test_tick_signal_does_not_lose_output(bench: Bench) -> None:
    """1 ms ごとの合図が、待たされている書き出しを中断しても、出来事が1つも欠けない。

    読み手を止めると、パイプ（64 KB）があふれて ECU の書き出しが待たされる。合図で中断されるのは、その間だけ
    """
    ecu = subprocess.Popen(
        [str(BUILD / "ecu_b")],
        stdin=subprocess.PIPE,
        stdout=subprocess.PIPE,
        env=bench.env("ecu_b"),
    )
    try:
        assert ecu.stdin is not None
        ecu.stdin.write(b"unknown\n" * LINES + b"quit\n")
        ecu.stdin.flush()
        time.sleep(STALL_SECONDS)
        assert ecu.poll() is None  # 書き出しを待たされている
        output, _ = ecu.communicate(timeout=60)
    finally:
        ecu.kill()
    lines = output.decode().splitlines()
    # 最後の数字は時計の値。行の形も見るので、途中で切れた行があっても落ちる
    events = [line for line in lines if re.fullmatch(r"event COMMAND_INVALID stdin \d+", line)]
    assert len(events) == LINES
    # ドアの状態を入れていないので、異常の知らせが1回出る
    assert [line for line in lines if line not in events] == ["ready", "io door_fault 1 1"]
    assert ecu.returncode == 0


@pytest.mark.skipif(VERSION != "freertos", reason="OS の時計の合図があるのは、FreeRTOS の版だけ")
@pytest.mark.realtime
def test_events_survive_30_seconds_in_real_time(bench: Bench) -> None:
    """本当の時計で30秒動かし、出来事を出し続けても、1つも欠けない。"""
    door = bench.start("ecu_b", manual=False)
    for _ in range(SECONDS):
        for _ in range(PER_SECOND):
            door.send("unknown")
        time.sleep(1)
    door.send("set door_state 0")
    door.wait_for("io lock_command 0")
    assert door.events.count("COMMAND_INVALID") == SECONDS * PER_SECOND
