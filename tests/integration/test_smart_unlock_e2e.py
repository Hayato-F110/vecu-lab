"""2つの ECU を仮想 CAN でつないだテスト（正常系・時間・故障）。"""

import secrets
import threading
import time
from collections.abc import Callable, Iterator
from contextlib import contextmanager, suppress

import can
import pytest
from conftest import (
    LOCKED,
    RELOCK_TICKS,
    START_PAYLOAD,
    SYSTEM,
    UNLOCK_PAYLOAD,
    UNLOCKED,
    Bench,
    Ecu,
    door_closed,
    press_and_unlock,
    share_speed,
    unprotect,
)
from cryptography.exceptions import InvalidTag


def press_key(ecu_a: Ecu) -> None:
    ecu_a.send("set key_input 1")
    ecu_a.tick()


def test_key_press_unlocks_door_and_relocks_after_10s(bench: Bench, door: Ecu) -> None:
    """SYS-001・SYS-002：キーの操作 → 暗号化した CAN FD → 解錠 → 10秒で再ロック。"""
    press_and_unlock(bench.start("ecu_a"), door)
    assert door.io["lock_command"] == UNLOCKED
    door.tick(999)
    assert door.io["lock_command"] == UNLOCKED
    door.tick(1)
    assert door.io["lock_command"] == LOCKED
    assert door.events == []


def test_opening_door_cancels_relock(bench: Bench, door: Ecu) -> None:
    """SYS-003"""
    press_and_unlock(bench.start("ecu_a"), door)
    door.tick(500)
    door.send("set door_state 1")
    door.tick(5000)
    assert door.io["lock_command"] == UNLOCKED


def test_one_request_moves_lock_once_each_way(key: Ecu, door: Ecu) -> None:
    """SG-003：1回の操作で、解錠と施錠は1回ずつ。20秒待っても、くり返さない。"""
    press_and_unlock(key, door)
    door.tick(2000)
    assert door.locks == [UNLOCKED, LOCKED]


def open_and_close(door: Ecu) -> None:
    """降りる人がドアを開けて閉める。解錠のまま残る。"""
    door.send("set door_state 1")
    door.tick(100)
    door.send("set door_state 0")
    door.tick(2000)
    assert door.locks[-1] == UNLOCKED


def assert_unlocks_and_relocks(key: Ecu, door: Ecu) -> None:
    """正規の操作で解錠し、ちょうど10秒で施錠する。起動してから、ほかの指示は出していない。"""
    press_and_unlock(key, door)
    assert door.locks == [UNLOCKED]
    door.tick(RELOCK_TICKS - 1)
    assert door.locks == [UNLOCKED]
    door.tick()
    assert door.locks == [UNLOCKED, LOCKED]


@pytest.mark.parametrize("end", [Ecu.stop, Ecu.kill])
def test_restart_after_exit_does_not_lock(
    bench: Bench, door: Ecu, key: Ecu, end: Callable[[Ecu], None]
) -> None:
    """SG-002・SWR-002：降りたあとの「解錠のまま」で再起動しても、施錠しない。最後に、正規の操作が通る。"""
    press_and_unlock(key, door)
    open_and_close(door)
    end(door)
    again = door_closed(bench)
    again.tick(RELOCK_TICKS + 1)
    assert again.locks == []
    assert_unlocks_and_relocks(key, again)


@pytest.mark.parametrize("end", [Ecu.stop, Ecu.kill])
def test_restart_while_waiting_stays_unlocked(
    bench: Bench, door: Ecu, key: Ecu, end: Callable[[Ecu], None]
) -> None:
    """解錠してから10秒の間の再起動では、解錠のまま残る（受け入れた残るリスク）。次の正規の操作で施錠に戻る。"""
    press_and_unlock(key, door)
    door.tick(500)
    end(door)
    again = door_closed(bench)
    again.tick(RELOCK_TICKS + 1)
    assert again.locks == []
    assert_unlocks_and_relocks(key, again)


def test_second_press_locks_after_door_was_opened(bench: Bench, door: Ecu, key: Ecu) -> None:
    """今の動きの記録（SG-002）：降りたあとにもう一度キーを操作すると、解錠の指示を出し直し、10秒で施錠する。

    DTE-100 で、すぐ施錠するように変える。
    """
    press_and_unlock(key, door)
    open_and_close(door)
    press_and_unlock(key, door)
    door.tick(999)
    assert door.locks == [UNLOCKED, UNLOCKED]
    door.tick(1)
    assert door.locks[-1] == LOCKED


@pytest.mark.parametrize(("state", "fault"), [(0, 0), (1, 0), (2, 1)])
def test_start_never_moves_lock(bench: Bench, key: Ecu, state: int, fault: int) -> None:
    """SYS-004・SWR-002：起動のとき、ドアが閉・開・分からないのどれでも、あとで閉まっても、錠を動かさない。"""
    ecu = bench.start("ecu_b")
    ecu.tick(5)
    assert ecu.io["door_fault"] == 1
    ecu.send(f"set door_state {state}")
    ecu.tick(RELOCK_TICKS + 1)
    assert ecu.io["door_fault"] == fault
    ecu.send("set door_state 0")
    ecu.tick(RELOCK_TICKS + 1)
    assert ecu.locks == []
    assert_unlocks_and_relocks(key, ecu)


@pytest.mark.parametrize(
    "value",
    ["77", "0x", "0 1", "-0", "+0", "abc", "", "4294967296", "18446744073709551616", "0" + " " * 200 + "1"],
)
def test_invalid_door_value_becomes_unknown(bench: Bench, door: Ecu, value: str) -> None:
    """SYS-004：読めないドアの値は「分からない」とし、施錠しない。"""
    press_and_unlock(bench.start("ecu_a"), door)
    door.tick(500)
    door.send(f"set door_state {value}")
    door.tick()
    assert door.io["door_fault"] == 1  # 期限（SWR-007）を待たずに、すぐ「分からない」になる
    door.tick(5000)
    assert door.io["lock_command"] == UNLOCKED
    assert door.io["door_fault"] == 1
    assert door.events == ["IO_INVALID"]


def test_does_not_lock_after_door_input_stops(bench: Bench, door: Ecu) -> None:
    """SWR-007：「閉」のまま入力が止まったら、開いているかもしれないので施錠しない。戻っても施錠しない。"""
    press_and_unlock(bench.start("ecu_a"), door)
    door.tick(500)
    door.stop_sensor("door_state")
    door.tick(499)
    assert door.io["door_fault"] == 1
    door.tick()  # 10秒
    assert door.io["lock_command"] == UNLOCKED
    door.send("set door_state 0")
    door.tick(1)
    assert door.io["door_fault"] == 0
    assert door.io["lock_command"] == UNLOCKED


@pytest.mark.parametrize(("age", "expected"), [(19, LOCKED), (20, UNLOCKED)])
def test_locks_when_door_input_is_fresh(bench: Bench, door: Ecu, age: int, expected: int) -> None:
    """SWR-007：10秒の時点で、最後の「閉」が 190 ms 前なら施錠し、200 ms 前なら施錠しない。"""
    press_and_unlock(bench.start("ecu_a"), door)
    door.tick(1000 - age)
    door.stop_sensor("door_state")
    door.send("set door_state 0")
    door.tick(age - 1)
    assert door.io["lock_command"] == UNLOCKED
    door.tick()
    assert door.io["lock_command"] == expected


@pytest.mark.parametrize(("gap", "faults"), [(15, []), (20, [1, 0])])
def test_missed_door_inputs(door: Ecu, gap: int, faults: list[int]) -> None:
    """SWR-007：50 ms ごとの送信が2回続けて抜けても使う。3回なら、1周期だけ「分からない」になる。"""
    door.stop_sensor("door_state")
    door.send("set door_state 0")
    door.tick()
    before = len(door.io_log)
    door.tick(gap - 1)
    door.send("set door_state 0")
    door.tick()
    assert door.io_log[before:] == [("door_fault", value) for value in faults]


def test_door_input_recovers(bench: Bench, door: Ecu) -> None:
    """SWR-007：10秒の前に入力が戻れば、故障が消え、ちょうど10秒で施錠する。"""
    press_and_unlock(bench.start("ecu_a"), door)
    door.stop_sensor("door_state")
    door.tick(990)
    assert door.io["door_fault"] == 1
    door.send("set door_state 0")
    door.tick(9)
    assert door.io["door_fault"] == 0
    assert door.io["lock_command"] == UNLOCKED
    door.tick()
    assert door.io["lock_command"] == LOCKED


def test_locked_door_stays_locked_when_input_stops(bench: Bench, door: Ecu) -> None:
    """SWR-007：施錠中に止まっても錠は動かず、故障だけが出る。正規の要求では解錠する。"""
    key = bench.start("ecu_a")
    press_and_unlock(key, door)
    door.tick(RELOCK_TICKS)
    door.stop_sensor("door_state")
    door.tick(100)
    assert door.io["door_fault"] == 1
    assert door.locks == [UNLOCKED, LOCKED]
    press_and_unlock(key, door)
    assert door.io["lock_command"] == UNLOCKED


def test_key_input_is_not_erased_by_following_none(bench: Bench, door: Ecu) -> None:
    """SWR-001：同じ周期に「操作なし」が続いても、キーの操作は消えない。"""
    ecu_a = bench.start("ecu_a")
    share_speed(ecu_a, door)
    ecu_a.send("set key_input 1")
    ecu_a.send("set key_input 0")
    ecu_a.tick()
    door.tick()
    ecu_a.tick()
    door.tick()
    assert door.io["lock_command"] == UNLOCKED


def test_frame_on_bus_is_readable_only_with_key(bench: Bench, door: Ecu) -> None:
    """SYS-005：wolfSSL が作った3つのフレームを、OpenSSL で復号して突き合わせる。"""
    press_and_unlock(bench.start("ecu_a"), door)
    start, challenge, command = (bench.capture(n) for n in ("UnlockStart", "UnlockChallenge", "UnlockCmd"))
    assert [len(f) for f in (start, challenge, command)] == [32, 32, 32]
    assert unprotect(bench.key, start, "UnlockStart") == (1, START_PAYLOAD)
    counter, value = unprotect(bench.key, challenge, "UnlockChallenge")
    assert counter == 1
    assert unprotect(bench.key, command, "UnlockCmd", value) == (1, UNLOCK_PAYLOAD)
    assert start[8:16] != START_PAYLOAD
    assert challenge[8:16] != value
    assert command[8:16] != UNLOCK_PAYLOAD
    with pytest.raises(InvalidTag):  # 問いを含めずに計算すると、合わない
        unprotect(bench.key, command, "UnlockCmd")


def test_sender_restart_does_not_reuse_counter(bench: Bench, door: Ecu) -> None:
    """SWR-014：電源を急に切っても、同じカウンター（nonce）を使わず、受け手にも通る。"""
    first = bench.start("ecu_a")
    press_and_unlock(first, door)
    before = [bench.capture(name)[:8] for name in ("UnlockStart", "UnlockCmd")]
    first.kill()
    door.tick(1000)
    assert door.io["lock_command"] == LOCKED
    press_and_unlock(bench.start("ecu_a"), door)
    after = [bench.capture(name)[:8] for name in ("UnlockStart", "UnlockCmd")]
    assert all(new > old for new, old in zip(after, before, strict=True))
    assert door.io["lock_command"] == UNLOCKED


@pytest.mark.parametrize("manual", [True, pytest.param(False, marks=pytest.mark.realtime)])
def test_quit_ends_normally(bench: Bench, manual: bool) -> None:
    """正常に終わる。終わるときの検査（メモリーの解放もれ）と、通った行の記録は、正常な終わりでだけ動く。"""
    ecu = bench.start("ecu_b", manual=manual)
    ecu.stop()
    assert ecu.process.returncode == 0


def test_ecus_sharing_nvm_folder_keep_separate_counters(bench: Bench) -> None:
    """SWR-014：2つの ECU が同じ保存先を使っても、送り手のカウンター（nonce）は戻らない。"""
    bench.nvm["ecu_a"] = bench.nvm["ecu_b"]
    ecu_b = bench.start("ecu_b")
    ecu_a = bench.start("ecu_a")
    press_key(ecu_a)
    ecu_b.tick()  # 受け手が、受け入れた値を保存する
    press_key(ecu_a)
    ecu_a.kill()
    press_key(bench.start("ecu_a"))
    counters = [bench.capture("UnlockStart")[:8] for _ in range(3)]
    assert len(set(counters)) == len(counters)


def test_reports_and_recovers_when_can_goes_down(bench: Bench, door: Ecu) -> None:
    """SWR-019：CAN の口が止まったことを1回だけ記録し、戻ったら受け取る。"""
    bench.link("set", bench.channel, "down")
    door.tick(10)
    assert door.events == ["CAN_READ_FAILED"]
    bench.link("set", bench.channel, "up")
    bench.reconnect()
    bench.unlock(door)
    assert door.io["lock_command"] == UNLOCKED


def test_relocks_after_10s_while_can_is_down(bench: Bench, door: Ecu) -> None:
    """SYS-002：解錠のあとで CAN が切れても、10秒で施錠する。"""
    bench.unlock(door)
    assert door.io["lock_command"] == UNLOCKED
    bench.link("set", bench.channel, "down")
    door.tick(999)
    assert door.io["lock_command"] == UNLOCKED
    door.tick(1)
    assert door.io["lock_command"] == LOCKED
    assert door.events == ["CAN_READ_FAILED"]


def test_reopens_when_can_interface_is_recreated(bench: Bench, door: Ecu) -> None:
    """SWR-019：CAN の口が消えて作り直されたら、開き直す。"""
    bench.link("del", bench.channel)
    door.tick(10)
    assert door.events == ["CAN_READ_FAILED"]
    bench.link("add", bench.channel, "mtu", "72", "type", "vcan")
    bench.link("set", bench.channel, "up")
    door.tick()
    bench.reconnect()
    bench.unlock(door)
    assert door.io["lock_command"] == UNLOCKED


@contextmanager
def flood(bench: Bench, wanted: bool) -> Iterator[None]:
    """wanted なら、終わるまで、でたらめなフレームを流し続ける。"""
    end = threading.Event()

    def send() -> None:
        while not end.is_set():
            with suppress(can.CanOperationError):  # 送る側の待ち行列がいっぱいのときは、次を送る
                bench.inject(secrets.token_bytes(32))

    sender = threading.Thread(target=send)
    if wanted:
        sender.start()
    try:
        yield
    finally:
        end.set()
        if wanted:
            sender.join()


@pytest.mark.realtime
@pytest.mark.parametrize("flooded", [False, True])
def test_relocks_after_10s_in_real_time(bench: Bench, flooded: bool) -> None:
    """SYS-002：tick を手で進めず、本当の時計で10秒になる。TS-013：大量のフレームが来ている間も同じ。

    「周期の数が10秒ぶん」と「周期が本当の時計どおりに進む」を分けて見る。解錠が出た時刻からは測らない。
    ECU は遅れた周期をあとで追いつくので、解錠だけが遅れて出ると、正しくても短く見える。
    """
    ecu_b = bench.start("ecu_b", manual=False)
    ecu_a = bench.start("ecu_a", manual=False)
    first = ecu_b.close_door()
    start = time.monotonic()  # まだ何も受け取っていないので、ECU に遅れはない
    ecu_a.send("set vehicle_speed 0")
    time.sleep(0.5)  # 200 ms ごとに送る車速が届くまで
    ecu_a.send("set key_input 1")
    unlocked = int(ecu_b.wait_for("io lock_command 1").split()[3])
    skips = ecu_b.events.count("CYCLES_SKIPPED")
    with flood(bench, flooded):
        relocked = int(ecu_b.wait_for("io lock_command 0").split()[3])
    elapsed = time.monotonic() - start
    tick = SYSTEM["tick_ms"] / 1000
    ecu_b.assert_relocked_on_time(unlocked, relocked, skips)
    assert -0.2 <= elapsed - (relocked - first) * tick <= 0.5
    # 送り直しが続く間は、途中でも「分からない」にならない。解錠の前の故障は、起動の直後のもの
    after_start = ecu_b.io_log[ecu_b.io_log.index(("lock_command", UNLOCKED)) :]
    assert ("door_fault", 1) not in after_start


@pytest.mark.realtime
def test_does_not_lock_after_door_input_stops_in_real_time(bench: Bench) -> None:
    """SWR-007：本当の時計でも、ドアの入力が止まったら、10秒たっても施錠しない。"""
    ecu_b = bench.start("ecu_b", manual=False)
    ecu_a = bench.start("ecu_a", manual=False)
    ecu_b.close_door()
    ecu_a.send("set vehicle_speed 0")
    time.sleep(0.5)  # 200 ms ごとに送る車速が届くまで
    ecu_a.send("set key_input 1")
    ecu_b.wait_for("io lock_command 1")
    ecu_b.stop_sensor("door_state")
    ecu_b.wait_for("io door_fault 1", timeout=2)
    with pytest.raises(TimeoutError):
        ecu_b.wait_for("io lock_command 0", timeout=11)
