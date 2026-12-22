"""2つの ECU を仮想 CAN でつないだテスト（正常系・時間・故障）。"""

import time

import pytest
from conftest import Bench, Ecu, protect, unprotect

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


def test_does_not_lock_at_start_until_door_is_closed(bench: Bench) -> None:
    """SYS-004：起動のとき、開閉が分からない・開いているドアを施錠しない。"""
    ecu = bench.start("ecu_b")
    ecu.tick(5)
    assert "lock_command" not in ecu.io
    assert ecu.io["door_fault"] == 1
    ecu.send("set door_state 1")
    ecu.tick(5)
    assert "lock_command" not in ecu.io
    ecu.send("set door_state 0")
    ecu.tick()
    assert ecu.io["lock_command"] == LOCKED


@pytest.mark.parametrize(
    "value",
    ["77", "0x", "0 1", "-0", "+0", "abc", "", "4294967296", "18446744073709551616", "0" + " " * 200 + "1"],
)
def test_invalid_door_value_becomes_unknown(bench: Bench, door: Ecu, value: str) -> None:
    """SYS-004：読めないドアの値は「分からない」とし、施錠しない。"""
    press_key(bench.start("ecu_a"))
    door.tick(500)
    door.send(f"set door_state {value}")
    door.tick(5000)
    assert door.io["lock_command"] == UNLOCKED
    assert door.io["door_fault"] == 1
    assert door.events == ["IO_INVALID"]


def test_request_is_not_erased_by_following_none(bench: Bench, door: Ecu) -> None:
    """SWR-002：同じ周期に「要求なし」が続いても、解錠の要求は消えない。"""
    bench.inject(protect(bench.key, 1))
    bench.inject(protect(bench.key, 2, bytes(8)))
    door.tick()
    assert door.io["lock_command"] == UNLOCKED


def test_key_input_is_not_erased_by_following_none(bench: Bench, door: Ecu) -> None:
    """SWR-001：キーの入力も同じ。"""
    ecu_a = bench.start("ecu_a")
    ecu_a.send("set key_input 1")
    ecu_a.send("set key_input 0")
    ecu_a.tick()
    door.tick()
    assert door.io["lock_command"] == UNLOCKED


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


@pytest.mark.parametrize("manual", [True, False])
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
    counters = [unprotect(bench.key, bench.capture())[0] for _ in range(3)]
    assert len(set(counters)) == 3


def test_reports_and_recovers_when_can_goes_down(bench: Bench, door: Ecu) -> None:
    """SWR-019：CAN の口が止まったことを1回だけ記録し、戻ったら受け取る。"""
    bench.link("set", bench.channel, "down")
    door.tick(10)
    assert door.events == ["CAN_READ_FAILED"]
    bench.link("set", bench.channel, "up")
    bench.reconnect()
    bench.inject(protect(bench.key, 1))
    door.tick()
    assert door.io["lock_command"] == UNLOCKED


def test_reopens_when_can_interface_is_recreated(bench: Bench, door: Ecu) -> None:
    """SWR-019：CAN の口が消えて作り直されたら、開き直す。"""
    bench.link("del", bench.channel)
    door.tick(10)
    assert door.events == ["CAN_READ_FAILED"]
    bench.link("add", bench.channel, "mtu", "72", "type", "vcan")
    bench.link("set", bench.channel, "up")
    door.tick()
    bench.reconnect()
    bench.inject(protect(bench.key, 1))
    door.tick()
    assert door.io["lock_command"] == UNLOCKED


def test_relocks_after_10s_in_real_time(bench: Bench) -> None:
    """SYS-002：tick を手で進めず、本当の時計で10秒になる。"""
    ecu_b = bench.start("ecu_b", manual=False)
    ecu_a = bench.start("ecu_a", manual=False)
    ecu_b.send("set door_state 0")
    ecu_b.wait_for("io lock_command 0")
    ecu_a.send("set key_input 1")
    ecu_b.wait_for("io lock_command 1")
    start = time.monotonic()
    ecu_b.wait_for("io lock_command 0")
    assert 9.8 <= time.monotonic() - start <= 10.5
