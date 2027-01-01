"""車速が届かないことを、疑う相手を分けて知らせる（SWR-040・SWR-042・SWR-050・SWR-051、TS-008）。

テストの一覧：docs/test-plans/DTE-85.md。1 tick は 10 ms。
ecu_a は「センサーと配線」（speed_input_fault）、ecu_b は「ecu_a か CAN の線」（speed_lost_fault）を疑わせる。
200 ms・500 ms・1000 ms は、設定から読まずに、ここに数で書く（設定を変えたら気づくため）。
"""

import os
import signal
import time

import pytest
from conftest import (
    LOCKED,
    MESSAGES,
    SPEED_PERIOD_TICKS,
    UNLOCKED,
    Bench,
    Ecu,
    SlowSave,
    door_closed,
    press_and_unlock,
    share_speed,
)
from key_tool import KeyTool
from test_save_process import counter_file, savers, wait_until_gone
from test_update_motion import SPEED_UNKNOWN as UPDATE_SPEED_UNKNOWN
from test_update_motion import assert_denied as assert_update_denied
from test_update_motion import new_frame, update
from test_vehicle_speed import SPEED_UNKNOWN, assert_denied, assert_unlocks_when_stopped, bad_frame, drive

INPUT = "vehicle_speed"
IN_190_MS, IN_490_MS, IN_990_MS = 19, 49, 99


def faults(ecu: Ecu) -> list[int]:
    """車速の故障の知らせ。出た順。"""
    name = {"ecu_a": "speed_input_fault", "ecu_b": "speed_lost_fault"}[ecu.name]
    return [value for io, value in ecu.io_log if io == name]


def together(ecu_a: Ecu, door: Ecu, ticks: int) -> None:
    """2つの ECU の時間を、交互に進める。"""
    for _ in range(ticks):
        ecu_a.tick()
        door.tick()


def last_speed(ecu_a: Ecu, kmh: int = 0) -> None:
    """車速を1回だけ届けて、センサーを止める。"""
    ecu_a.stop_sensor(INPUT)
    ecu_a.send(f"set {INPUT} {kmh}")


def assert_unlocks_with_sensor(ecu_a: Ecu, door: Ecu) -> None:
    """センサーを直し、正規の操作で解錠する。"""
    ecu_a.repair_sensor(INPUT)
    press_and_unlock(ecu_a, door)
    assert door.io["lock_command"] == UNLOCKED


# ---- ecu_a：入力が届かない ----


def test_stopped_speed_input_denies_unlock(bench: Bench, door: Ecu, key: Ecu) -> None:
    """SG-004：停車中のまま入力が止まったら、走っているかもしれないので解錠しない。"""
    share_speed(key, door)
    key.stop_sensor(INPUT)
    together(key, door, 2 * SPEED_PERIOD_TICKS + 3)  # 期限 200 ms、次の送信まで最大 200 ms、往復
    key.send("set key_input 1")
    together(key, door, 3)
    assert door.io["lock_command"] == LOCKED
    assert door.denials == [SPEED_UNKNOWN]
    assert_unlocks_with_sensor(key, door)


def test_speed_input_fault_is_reported_and_cleared(key: Ecu) -> None:
    """SWR-050：最後の入力から 190 ms は出ず、200 ms で1回だけ出る。戻ったら1回だけ消える。"""
    last_speed(key)
    key.tick(IN_190_MS)
    assert faults(key) == []
    key.tick()
    assert faults(key) == [1]
    key.tick(200)
    assert faults(key) == [1]
    key.send(f"set {INPUT} 0")
    key.tick(IN_190_MS)
    assert faults(key) == [1, 0]
    assert key.event_log == [("CHALLENGE_TIMEOUT", "VehicleSpeed")] * len(key.event_log)


def test_speed_input_fault_after_start(key: Ecu) -> None:
    """SWR-050：起動してから一度も届かないときも、200 ms で出る。"""
    key.tick(IN_190_MS)
    assert faults(key) == []
    key.tick()
    assert faults(key) == [1]


@pytest.mark.parametrize("first", [None, 0])
def test_broken_speed_input_is_a_fault(key: Ecu, first: int | None) -> None:
    """SWR-050：決まりにない値を出し続けるセンサーは、届いていないのと同じ。"""
    if first is not None:
        last_speed(key, first)
    for _ in range(4):
        assert faults(key) == []
        key.send(f"set {INPUT} 251")
        key.tick(5)
    assert faults(key) == [1]
    key.send(f"set {INPUT} 7")
    key.tick()
    assert faults(key) == [1, 0]


def test_unknown_speed_input_is_not_a_fault(key: Ecu) -> None:
    """SWR-050：「分からない」を送ってくるセンサーとは、つながっている。"""
    key.send(f"set {INPUT} 254")
    key.tick(200)
    assert faults(key) == []


def test_update_is_denied_after_speed_input_stops(bench: Bench, tool: KeyTool, key: Ecu) -> None:
    """SWR-036：入力が止まったら、ecu_a も、前の「停車中」で鍵を替えない。"""
    last_speed(key)
    key.tick(IN_190_MS + 2)
    assert_update_denied(bench, key, new_frame(tool, "ecu_a"), UPDATE_SPEED_UNKNOWN)
    key.repair_sensor(INPUT)
    bench.set_speed(key)
    assert update(bench, tool, key, bench.key[::-1])


# ---- ecu_b：ecu_a から届かない ----


def test_lost_speed_is_reported_and_cleared(bench: Bench, door: Ecu) -> None:
    """SWR-051：最後の車速から 490 ms は出ず、500 ms で1回だけ出る。断ることは変わらない。"""
    drive(bench, door, 0)
    door.tick(IN_490_MS)
    assert faults(door) == []
    door.tick()
    assert faults(door) == [1]
    door.tick(200)
    assert_denied(bench, door, SPEED_UNKNOWN)
    assert faults(door) == [1]
    drive(bench, door, 0)
    assert faults(door) == [1, 0]
    assert_unlocks_when_stopped(bench, door)
    assert faults(door) == [1, 0]


def test_no_fault_just_after_start(bench: Bench) -> None:
    """SWR-051：一度も届いていない間は、起動から 1000 ms まで待つ。2つの ECU の起動の差を許す。"""
    door = bench.start("ecu_b")
    door.send("set door_state 0")
    door.tick(IN_990_MS - 2)
    assert_denied(bench, door, SPEED_UNKNOWN)  # 2周期進む。待つ間も断る
    assert faults(door) == []
    door.tick()
    assert faults(door) == [1]
    assert_unlocks_when_stopped(bench, door)
    assert faults(door) == [1, 0]


def test_lost_after_first_speed(bench: Bench, door: Ecu) -> None:
    """SWR-051：起動の直後でも、1回届いたあとに止まれば、500 ms で出る。"""
    door.tick(7)
    drive(bench, door, 0)
    arrived = door.now
    door.tick(IN_490_MS)
    assert faults(door) == []
    door.tick()
    assert faults(door) == [1]
    assert arrived == 10
    assert door.now == 60


def test_one_missing_speed_is_not_a_fault(bench: Bench, door: Ecu) -> None:
    """SWR-051：200 ms ごとの車速が1回おきに抜けても（400 ms 空いても）、故障にしない。"""
    for _ in range(5):
        drive(bench, door, 0)
        door.tick(2 * SPEED_PERIOD_TICKS - 2)
    assert faults(door) == []


# ---- 疑う相手を取り違えない ----


def test_sensor_fault_is_not_reported_as_lost(bench: Bench, door: Ecu, key: Ecu) -> None:
    """SWR-050・SWR-051：センサーが止まっても ecu_a は「分からない」を送り続けるので、ecu_b は出さない。"""
    share_speed(key, door)
    key.stop_sensor(INPUT)
    together(key, door, 200)
    assert faults(key) == [1]
    assert faults(door) == []
    assert_unlocks_with_sensor(key, door)
    assert faults(key) == [1, 0]


def test_lost_line_is_not_a_sensor_fault(bench: Bench, door: Ecu, key: Ecu) -> None:
    """SWR-050・SWR-051：CAN だけが切れたら、ecu_b だけが出す。つながると消え、解錠できる。"""
    share_speed(key, door)
    bench.link("set", bench.channel, "down")
    together(key, door, 200)
    assert faults(door) == [1]
    assert faults(key) == []
    bench.link("set", bench.channel, "up")
    bench.reconnect()
    press_and_unlock(key, door)
    assert door.io["lock_command"] == UNLOCKED
    assert faults(door) == [1, 0]


def stop_saver(bench: Bench, message: str) -> None:
    """ecu_b の、message の番号を保存するプロセスだけを止める。プロセスは、メッセージの順に始まる。"""
    order = [name for name, m in MESSAGES.items() if "ecu_b" in (m["sender"], *m["receivers"])]
    pids = sorted(savers(bench, "ecu_b"))
    assert len(pids) == len(order)
    pid = pids[order.index(message)]
    os.kill(pid, signal.SIGKILL)
    wait_until_gone([pid], 5)


@pytest.mark.parametrize("message", ["VehicleSpeed", "SpeedStart"])
def test_save_failure_is_not_lost_but_denies(bench: Bench, door: Ecu, key: Ecu, message: str) -> None:
    """SG-004・SWR-051：番号を保存できない間は、前の「停車中」を 500 ms で使うのをやめる。ecu_a は疑わせない。

    VehicleSpeed は、車速そのものの保存の失敗。SpeedStart は、開始の合図の失敗（問いを返せない）。
    """
    share_speed(key, door)
    door.tick()  # 車速を受け取る
    key.tick()
    stop_saver(bench, message)
    together(key, door, 200)
    assert set(door.event_log) == {("NVM_WRITE_FAILED", message)}
    assert faults(door) == []
    key.send("set key_input 1")
    together(key, door, 3)
    assert door.io["lock_command"] == LOCKED
    assert door.denials == [SPEED_UNKNOWN]
    door.stop()
    door = door_closed(bench)
    press_and_unlock(key, door)
    assert door.io["lock_command"] == UNLOCKED


@pytest.mark.realtime
def test_slow_save_is_not_lost_but_denies(bench: Bench, slow_save: SlowSave) -> None:
    """SG-004・SWR-051：保存が遅れ続ける間も同じ。本当の時計で見る（手で進める時計は、保存を待つため）。"""
    door = bench.start("ecu_b", manual=False)
    key = bench.start("ecu_a", manual=False)
    door.send("set door_state 0")
    door.wait_for("io lock_command 0")
    key.send(f"set {INPUT} 0")
    time.sleep(0.5)  # 200 ms ごとに送る車速が届くまで
    slow_save(1000)
    door.wait_for("event NVM_LATE")
    time.sleep(1.5)
    key.send("set key_input 1")
    with pytest.raises(TimeoutError):
        door.wait_for("io lock_command 1", timeout=2)
    assert 1 not in faults(door)
    slow_save(0)
    time.sleep(2)  # 途中の保存が終わり、新しい車速が届くまで
    key.send("set key_input 1")
    door.wait_for("io lock_command 1", timeout=3)
    assert 1 not in faults(door)


def test_own_failure_is_not_reported_as_lost(bench: Bench) -> None:
    """SWR-051：ecu_b が問いを送れないのも、ecu_b の都合。乱数の失敗は、単体（test_challenge.c）で見る。"""
    counter = counter_file(bench, "ecu_b", "SpeedChallenge")
    used_up = (2**64 - 1).to_bytes(8, "little")
    block = used_up + bytes(b ^ 0xFF for b in used_up)
    counter.write_bytes(block.ljust(4096, b"\0") + block)  # 問いを送る番号を、使い切っている
    door = door_closed(bench)
    for _ in range(8):
        bench.inject(bench.speed_start_frame(), "SpeedStart")
        door.tick(SPEED_PERIOD_TICKS)
    assert set(door.event_log) == {("COUNTER_EXHAUSTED", "SpeedChallenge")}
    assert faults(door) == []
    assert_denied(bench, door, SPEED_UNKNOWN)
    door.stop()
    counter.unlink()
    assert_unlocks_when_stopped(bench, door_closed(bench))


# ---- 攻撃 ----


@pytest.mark.parametrize("kind", ["偽物", "再送", "問いなし"])
def test_rejected_frames_do_not_clear_lost_fault(bench: Bench, door: Ecu, kind: str) -> None:
    """TS-008・SWR-051：断ったフレームでは、故障は消えない。正規の車速で消える。"""
    old = bench.send_speed(door, 0)
    door.tick()
    door.tick(IN_490_MS + 1)
    assert faults(door) == [1]
    if kind == "偽物":
        challenge = bench.request_speed_challenge(door)
        frame, event = bad_frame(bench, "なりすまし", "VehicleSpeed", bytes(8), challenge)
    elif kind == "再送":
        frame, event = old, "FRESHNESS_FAILED"
    else:
        frame, event = bench.speed_frame(b"", 0), "CHALLENGE_MISSING"
    bench.inject(frame, "VehicleSpeed")
    door.tick(2)
    assert door.speed_events == [event]
    assert faults(door) == [1]
    drive(bench, door, 0)
    assert faults(door) == [1, 0]
    assert_unlocks_when_stopped(bench, door)


def test_replayed_start_does_not_hide_lost_speed(bench: Bench) -> None:
    """TS-008・SWR-051：番号を保存できない間に、録った開始の合図を流し続けても、届かない故障は隠せない。"""
    door = door_closed(bench)
    drive(bench, door, 0)
    stop_saver(bench, "SpeedStart")
    old = bench.speed_start_frame()
    for _ in range(5):
        bench.inject(old, "SpeedStart")
        door.tick(SPEED_PERIOD_TICKS)
    assert ("NVM_WRITE_FAILED", "SpeedStart") in door.event_log
    assert faults(door) == [1]
    door.stop()
    assert_unlocks_when_stopped(bench, door_closed(bench))


def test_lost_speed_with_start_is_reported(bench: Bench, door: Ecu) -> None:
    """TS-008・SWR-051：開始の合図を通し、車速だけを止める攻撃でも、500 ms で出る。1回の遮断に1行ずつ。"""
    for _ in range(2):
        before = len(faults(door))
        drive(bench, door, 0)
        begin = door.now
        while door.now < begin + IN_490_MS:
            bench.request_speed_challenge(door)  # ecu_a の開始の合図に、問いを返す。答えは届かない
            door.tick(min(SPEED_PERIOD_TICKS - 1, begin + IN_490_MS - door.now))
        assert 1 not in faults(door)[before:]
        door.tick()
        assert faults(door)[before:][-1:] == [1]
        bench.request_speed_challenge(door)
        door.tick(100)
    assert faults(door) == [1, 0, 1]
    drive(bench, door, 0)
    assert faults(door) == [1, 0, 1, 0]
    assert_unlocks_when_stopped(bench, door)


# ---- 本当の時計 ----


@pytest.mark.realtime
def test_no_speed_fault_while_inputs_arrive(bench: Bench) -> None:
    """SWR-050・SWR-051：センサーが 50 ms ごとに送る間は、どちらの故障も出ない。"""
    door = bench.start("ecu_b", manual=False)
    key = bench.start("ecu_a", manual=False)
    key.send(f"set {INPUT} 0")
    door.send("set door_state 0")
    door.wait_for("io lock_command 0")
    time.sleep(3)
    key.send("set key_input 1")
    door.wait_for("io lock_command 1", timeout=3)
    key.send("unknown")
    key.wait_for("event COMMAND_INVALID")
    assert faults(key) == []
    assert faults(door) == []
