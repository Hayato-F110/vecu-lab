"""2つの ECU を仮想 CAN でつないだテスト（正常系と、時間）。"""

import time

from conftest import Bench, Ecu, unprotect

LOCKED, UNLOCKED = 0, 1


def press_key(ecu_a: Ecu) -> None:
    ecu_a.send("set key_input 1")
    ecu_a.tick()


def test_key_press_unlocks_door_and_relocks_after_10s(bench: Bench, door: Ecu) -> None:
    """SYS-001・SYS-002：キーの操作 → 暗号化した CAN FD → 解錠 → 10秒で再ロック。"""
    press_key(bench.start("ecu_a"))
    door.tick()
    assert door.io["lock_command"] == UNLOCKED
    door.tick(999)
    assert door.io["lock_command"] == UNLOCKED
    door.tick(1)
    assert door.io["lock_command"] == LOCKED
    assert door.events == []


def test_opening_door_cancels_relock(bench: Bench, door: Ecu) -> None:
    """SYS-003"""
    press_key(bench.start("ecu_a"))
    door.tick(500)
    door.send("set door_state 1")
    door.tick(5000)
    assert door.io["lock_command"] == UNLOCKED


def test_invalid_door_value_becomes_unknown(bench: Bench, door: Ecu) -> None:
    """SYS-004：読めないドアの値は「分からない」とし、施錠しない。"""
    press_key(bench.start("ecu_a"))
    door.tick(500)
    door.send("set door_state 77")
    door.tick(5000)
    assert door.io["lock_command"] == UNLOCKED
    assert door.io["door_fault"] == 1


def test_frame_on_bus_is_readable_only_with_key(bench: Bench) -> None:
    """SYS-005：wolfSSL が作ったフレームを、OpenSSL で復号して突き合わせる。"""
    press_key(bench.start("ecu_a"))
    frame = bench.capture()
    assert len(frame) == 32
    assert unprotect(bench.key, frame) == (1, bytes([1]) + bytes(7))
    assert frame[8:16] != bytes([1]) + bytes(7)


def test_sender_restart_does_not_reuse_counter(bench: Bench, door: Ecu) -> None:
    """SWR-014：電源を急に切っても、同じカウンター（nonce）を使わず、受け手にも通る。"""
    first = bench.start("ecu_a")
    press_key(first)
    before, _ = unprotect(bench.key, bench.capture())
    first.kill()
    press_key(bench.start("ecu_a"))
    after, _ = unprotect(bench.key, bench.capture())
    assert after > before
    door.tick()
    assert door.io["lock_command"] == UNLOCKED


def test_relocks_after_10s_in_real_time(bench: Bench) -> None:
    """SYS-002：tick を手で進めず、本当の時計で10秒になる。"""
    ecu_b = bench.start("ecu_b", manual=False)
    ecu_a = bench.start("ecu_a", manual=False)
    ecu_b.wait_for("io lock_command 0")
    ecu_b.send("set door_state 0")
    ecu_b.wait_for("io door_fault 0")
    ecu_a.send("set key_input 1")
    ecu_b.wait_for("io lock_command 1")
    start = time.monotonic()
    ecu_b.wait_for("io lock_command 0")
    assert 9.8 <= time.monotonic() - start <= 10.5
