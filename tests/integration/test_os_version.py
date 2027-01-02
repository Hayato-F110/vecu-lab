"""OS の層の版（自作・FreeRTOS）。試している版を取り違えないことと、FreeRTOS の版だけの弱い所。"""

import os
import re
import socket
import subprocess
import time

import pytest
from conftest import BUILD, Bench

VERSION = os.environ.get("VECU_OS", "own")
SECONDS = 30
PER_SECOND = 100
LINES = 6000  # 出力は 64 KB より大きく、入力は 64 KB より小さい
STALL_SECONDS = 3
EVENT = re.compile(r"event COMMAND_INVALID stdin \d+")  # 最後の数字は時計の値
DOOR_FAULT = "io door_fault 1 1"  # ドアの状態を入れていないので、異常の知らせが1回出る
# 車速も届かない。1秒より長く動いたときだけ出る（SWR-051）。止まった分だけ、番号が進む
SPEED_FAULT = re.compile(r"io speed_lost_fault 1 \d+")
# 錠の状態も入れていない。SWC が 200 ms の分の回数だけ動いたときだけ出る（SWR-052）
LOCK_FAULT = re.compile(r"io lock_fault 1 \d+")
SKIP = re.compile(r"event CYCLES_SKIPPED clock \d+")


@pytest.mark.parametrize("ecu", ["ecu_a", "ecu_b"])
def test_tested_binary_has_expected_os(ecu: str) -> None:
    """ビルドの指定を忘れて、自作の版を2回試すことを防ぐ。"""
    symbols = subprocess.run(["nm", str(BUILD / ecu)], check=True, capture_output=True, text=True).stdout
    assert ("vTaskStartScheduler" in symbols) == (VERSION == "freertos")


def assert_only_expected_faults(rest: list[str]) -> None:
    """起動と故障の知らせのほかに、行がない。

    ドアの状態を入れていないので、異常の知らせが1回出る。長く動くと、錠と車速の知らせも1回ずつ出る。
    書き出しを待たされた間の周期は飛ばすので（SWR-049）、錠の知らせが出る前に終わることもある
    """
    assert rest[:2] == ["ready", DOOR_FAULT]
    locks = [line for line in rest[2:] if LOCK_FAULT.fullmatch(line)]
    speeds = [line for line in rest[2:] if SPEED_FAULT.fullmatch(line)]
    assert len(locks) <= 1
    assert len(speeds) <= 1
    assert len(locks) + len(speeds) == len(rest[2:])


@pytest.mark.skipif(VERSION != "freertos", reason="OS の時計の合図があるのは、FreeRTOS の版だけ")
def test_tick_signal_does_not_lose_output(bench: Bench) -> None:
    """1 ms ごとの合図が、待たされている書き出しを中断しても、出来事が1つも欠けない。

    パイプのほか（端末など）への書き出しは、読まれるまで待つ。端末の代わりに、ソケットを使う。
    合図で中断されるのは、待たされている間だけなので、読み手を止める
    """
    reader, writer = socket.socketpair()
    ecu = subprocess.Popen(
        [str(BUILD / "ecu_b")],
        stdin=subprocess.PIPE,
        stdout=writer,
        env=bench.env("ecu_b"),
    )
    writer.close()
    try:
        assert ecu.stdin is not None
        ecu.stdin.write(b"unknown\n" * LINES + b"quit\n")
        ecu.stdin.flush()
        time.sleep(STALL_SECONDS)
        assert ecu.poll() is None  # 書き出しを待たされている
        reader.settimeout(60)
        output = b"".join(iter(lambda: reader.recv(65536), b""))
        ecu.wait(timeout=60)
    finally:
        ecu.kill()
        ecu.communicate()
        reader.close()
    lines = output.decode().splitlines()
    # 行の形も見るので、途中で切れた行があっても落ちる
    events = [line for line in lines if EVENT.fullmatch(line)]
    assert len(events) == LINES
    # 書き出しを待つ間、ECU は止まっていた。そのことも知らせる（SWR-049）。PC が混むと、2回以上止まりうる
    skips = [line for line in lines if SKIP.fullmatch(line)]
    assert skips
    assert_only_expected_faults([line for line in lines if line not in events and line not in skips])
    assert ecu.returncode == 0


def test_unread_pipe_does_not_stop_ecu(bench: Bench) -> None:
    """パイプへの出力は、読まれなくても待たない（SWR-044）。書けない行は捨て、残った行は切れていない。"""
    ecu = subprocess.Popen(
        [str(BUILD / "ecu_b")], stdin=subprocess.PIPE, stdout=subprocess.PIPE, env=bench.env("ecu_b")
    )
    try:
        assert ecu.stdin is not None
        ecu.stdin.write(b"unknown\n" * LINES + b"quit\n")
        ecu.stdin.flush()
        assert ecu.wait(timeout=20) == 0  # 1行も読まないうちに、最後まで動く
        output, _ = ecu.communicate()
    finally:
        ecu.kill()
    lines = output.decode().splitlines()
    events = [line for line in lines if EVENT.fullmatch(line)]
    assert 0 < len(events) < LINES
    # 異常の知らせは、いっぱいのあとなら、捨てられる
    rest = {*lines} - {*events, "ready", DOOR_FAULT}
    assert [line for line in rest if not (SPEED_FAULT.fullmatch(line) or LOCK_FAULT.fullmatch(line))] == []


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
    door.wait_for("io door_fault 0")  # 前の行を、ここまで全部読んだ
    assert door.events.count("COMMAND_INVALID") == SECONDS * PER_SECOND
    assert "lock_fault" not in door.io  # 錠の状態は届き続けている
