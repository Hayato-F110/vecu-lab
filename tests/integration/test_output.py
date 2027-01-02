"""出力の読み手がいなくなっても、読まなくなっても、ECU が動き続けること（SWR-044）。

出力は試験が読むもので、錠の動きを決めない。何もしないと、読み手のいない出力に書いたときは、合図（SIGPIPE）で
プロセスが終わり、読まれずにいっぱいになった出力に書いたときは、読まれるまで待たされる。どちらも施錠されない
（docs/test-plans/DTE-59.md、docs/test-plans/DTE-72.md）。
"""

import os
import re
import secrets
import subprocess
import time

import pytest
from conftest import BUILD, RELOCK_TICKS, UPDATE_KEY_NAMES, Bench, protect
from piped_ecu import FILL_LINES, LARGE_PIPE, TIMEOUT, PipedEcu, Start, lock_lines, unlocked_door

STALL_TICKS = 50  # 本当の時計のテストで許す、PC が止まった分の遅れ
CHECK_TICKS = 30  # 指示を出してから、錠が動いたかを決めるまでの 300 ms（SWR-053）
LINE = re.compile(r"ready|(io|event) \w+ \w+ \d+|done \d+")


def test_relocks_while_output_has_no_reader(bench: Bench, start: Start) -> None:
    """読み手が閉じている間も10秒を数え、ちょうど 1000 周期目に施錠する。"""
    door, unlocked = unlocked_door(bench, start)
    door.close()
    door.tick(RELOCK_TICKS - 1)
    door.open()
    door.send("tick 1")
    assert door.wait_for("io lock_command") == f"io lock_command 0 {unlocked + RELOCK_TICKS}"
    assert door.end() == 0


def test_requests_are_judged_without_reader(bench: Bench, start: Start) -> None:
    """閉じている間も、正規の要求では10秒を数え直し、違う鍵の要求では数え直さない。"""
    door, _ = unlocked_door(bench, start)
    door.close()
    door.tick(500)
    bench.unlock(door, counter=2000)  # type: ignore[arg-type]
    again = door.now
    door.tick(300)
    challenge = bench.request_challenge(door)  # type: ignore[arg-type]
    bench.inject(protect(secrets.token_bytes(16), 3000, challenge=challenge))
    door.tick()
    door.tick(again + RELOCK_TICKS - 1 - door.now)
    door.open()
    door.send("tick 1")
    assert door.wait_for("io lock_command") == f"io lock_command 0 {again + RELOCK_TICKS}"
    assert door.end() == 0


@pytest.mark.parametrize("name", ["ecu_a", "ecu_b"])
def test_ends_normally_without_reader(start: Start, name: str) -> None:
    ecu = start(name)
    ecu.tick()
    ecu.close()
    ecu.send("unknown")  # 記録の行を書かせる
    ecu.tick(5)
    assert ecu.end() == 0


@pytest.mark.parametrize("name", ["ecu_a", "ecu_b"])
def test_starts_without_reader(start: Start, name: str) -> None:
    """起動の前から読み手がいなくても、ready を書く所で終わらない。あとから開けば、読める。"""
    ecu = start(name, reader=False)
    ecu.tick(3)
    ecu.open()
    ecu.tick()
    assert ecu.end() == 0


@pytest.mark.parametrize("name", ["ecu_a", "ecu_b"])
def test_start_failure_without_error_reader(bench: Bench, name: str) -> None:
    """起動できない理由を標準エラーに書けなくても、合図で終わらず、起動の失敗の終了コードを返す。"""

    def run() -> int:
        reader, writer = os.pipe()
        os.close(reader)
        try:
            return subprocess.run(
                [str(BUILD / name), "--manual"],
                input=b"quit\n",
                stdout=subprocess.DEVNULL,
                stderr=writer,
                env=bench.env(name),
                timeout=TIMEOUT,
            ).returncode
        finally:
            os.close(writer)

    file = bench.key_file(name, UPDATE_KEY_NAMES[name])
    right = file.read_bytes()
    file.write_bytes(right[:-1])
    assert run() == 1
    file.write_bytes(right)
    assert run() == 0


def test_relocks_while_output_is_not_read(bench: Bench, start: Start) -> None:
    """読まれずにいっぱいでも、ちょうど 1000 周期目に施錠する。残った行は、途中で切れていない。"""
    door, unlocked = unlocked_door(bench, start)
    door.stall()
    door.advance(RELOCK_TICKS - 1)
    lines = door.drain()
    assert [line for line in lines if not LINE.fullmatch(line)] == []
    assert 0 < sum("COMMAND_INVALID" in line for line in lines) < FILL_LINES  # いっぱいになり、捨てた
    door.send("tick 1")
    assert door.wait_for("io lock_command") == f"io lock_command 0 {unlocked + RELOCK_TICKS}"
    assert door.end() == 0


def test_requests_are_judged_while_output_is_not_read(bench: Bench, start: Start) -> None:
    """いっぱいの間も、正規の要求では10秒を数え直し、違う鍵の大量の要求では数え直さない。"""
    door, _ = unlocked_door(bench, start)
    door.stall()
    door.advance(500)
    door.drain()
    bench.unlock(door, counter=2000)  # type: ignore[arg-type]
    again = door.now
    challenge = bench.request_challenge(door)  # type: ignore[arg-type]
    for i in range(FILL_LINES):  # 断るたびに1行書くので、CAN だけでもいっぱいにできる
        bench.inject(protect(secrets.token_bytes(16), 3000 + i, challenge=challenge))
        if i % 50 == 0:
            door.advance(1)
    door.advance(again + RELOCK_TICKS - 1 - door.now)
    assert 0 < sum("AUTH_FAILED" in line for line in door.drain()) < FILL_LINES
    door.send("tick 1")
    assert door.wait_for("io lock_command") == f"io lock_command 0 {again + RELOCK_TICKS}"
    assert door.end() == 0


@pytest.mark.parametrize("name", ["ecu_a", "ecu_b"])
def test_ends_normally_while_output_is_not_read(start: Start, name: str) -> None:
    ecu = start(name)
    ecu.tick()
    ecu.stall()
    assert ecu.end() == 0


@pytest.mark.realtime
def test_keeps_time_while_output_is_not_read_for_15s(bench: Bench, start: Start) -> None:
    """本当の時計で、15秒読まないままでも、CAN の開始の合図に問いを返し、10秒で施錠する。"""
    door = start("ecu_b", manual=False)
    door.wait_for("ready")
    door.door = "set door_state 0"
    door.send(door.door)
    door.send("unknown")
    door.wait_for("event COMMAND_INVALID")  # ドアの値を読んだ
    bench.unlock(door)  # type: ignore[arg-type]
    unlocked = int(door.wait_for("io lock_command 1").split()[-1])
    begin = time.monotonic()
    door.stall()
    time.sleep(5)
    bench.sent()
    bench.inject(bench.start_frame(), "UnlockStart")
    time.sleep(0.5)
    assert bench.sent() == ["UnlockChallenge"]
    time.sleep(begin + 9.5 - time.monotonic())
    full = door.unread()
    door.resize(LARGE_PIPE)  # 読まずに、書ける場所だけを作る
    time.sleep(0.1)
    before = door.unread()
    assert before > full  # 詰まっている間に決まった、車速が届かない故障（SWR-051）が先に出る
    while door.unread() == before and time.monotonic() < begin + 15:
        time.sleep(0.01)
    assert time.monotonic() - begin == pytest.approx(10.0, abs=0.3)
    time.sleep(begin + 15 - time.monotonic())
    first, *again = lock_lines(door.drain())
    assert_relocked_in_real_time(first, unlocked)
    assert len(again) == 2  # 読まない間は、錠も動かない。あと2回出して、やめる（SWR-053）
    assert door.end() == 0


def assert_relocked_in_real_time(line: str, unlocked: int, after: int = RELOCK_TICKS) -> None:
    """解錠から after 周期で施錠した。PC が混むと、止まった分だけ遅れる（SWR-049）。

    止まった記録は、詰まりで失われうる。
    """
    *command, tick = line.split()
    assert command == ["io", "lock_command", "0"]
    assert 0 <= int(tick) - unlocked - after <= STALL_TICKS


def relocked_while_full(bench: Bench, start: Start) -> tuple[PipedEcu, int]:
    """いっぱいの間に施錠の指示を捨てた ecu_b と、捨てた周期。"""
    door, unlocked = unlocked_door(bench, start)
    door.block()
    door.advance(unlocked + RELOCK_TICKS - door.now)
    return door, door.now


def test_lost_lock_command_is_sent_again(bench: Bench, start: Start) -> None:
    """捨てられた施錠の指示は、そのままでは出てこない。次の確かめの周期に、その周期の数字で1回だけ届く。"""
    door, lost = relocked_while_full(bench, start)
    door.advance(5)
    lines = door.unblock()
    lines += door.watch(CHECK_TICKS - 5 - 1)
    assert lock_lines(lines) == []
    lines = door.watch(500)
    assert lock_lines(lines) == [f"io lock_command 0 {lost + CHECK_TICKS}"]
    assert not [line for line in lines if line.startswith("io lock_fault")]
    bench.unlock(door, counter=2000)  # type: ignore[arg-type]
    assert door.end() == 0


def test_lock_command_goes_before_records(bench: Bench, start: Start) -> None:
    """空いた場所は、次の施錠の指示のために空けておく。指示が書けたら、記録の行も書く。"""
    door, lost = relocked_while_full(bench, start)
    door.unblock()
    for _ in range(FILL_LINES):
        door.send("unknown")
    door.settle()
    assert door.unread() == 0
    door.advance(CHECK_TICKS)
    for _ in range(FILL_LINES):
        door.send("unknown")
    door.settle()
    first, second, *records = [line for line in door.drain() if not line.startswith("done")]
    assert first == f"io lock_command 0 {lost + CHECK_TICKS}"
    assert second.startswith("io speed_lost_fault 1 ")  # 車速も止まっている。いっぱいの間に捨てた知らせ
    assert len(records) == FILL_LINES
    assert [line for line in records if "COMMAND_INVALID" not in line or not LINE.fullmatch(line)] == []
    assert door.end() == 0


def test_lock_command_is_sent_again_after_reader_returns(bench: Bench, start: Start) -> None:
    door, unlocked = unlocked_door(bench, start)
    door.close()
    door.tick(RELOCK_TICKS + 5)
    door.quiet = True
    door.open()
    lines = door.watch(500)
    assert lock_lines(lines) == [f"io lock_command 0 {unlocked + RELOCK_TICKS + CHECK_TICKS}"]
    assert door.end() == 0


@pytest.mark.realtime
def test_lost_lock_command_is_sent_again_in_real_time(bench: Bench, start: Start) -> None:
    """本当の時計でも、3回のうちに書けるようになれば届く。空けるのは、2回目（10.3 秒）と3回目の間。"""
    door = start("ecu_b", manual=False)
    door.wait_for("ready")
    door.door = "set door_state 0"
    door.send(door.door)
    door.send("unknown")
    door.wait_for("event COMMAND_INVALID")  # ドアの値を読んだ
    bench.unlock(door)  # type: ignore[arg-type]
    unlocked = int(door.wait_for("io lock_command 1").split()[-1])
    begin = time.monotonic()
    door.block()
    full = door.unread()
    time.sleep(begin + 10.45 - time.monotonic())
    assert door.unread() == full  # 施錠の指示は、書けていない
    lines = door.drain()
    time.sleep(0.5)
    (line,) = lock_lines(lines + door.drain())
    assert_relocked_in_real_time(line, unlocked, RELOCK_TICKS + 2 * CHECK_TICKS)
    assert door.end() == 0
