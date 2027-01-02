"""古い施錠・解錠の指示を出さないことと、錠が動いたかの確かめ（SWR-044・SWR-052〜SWR-054）。

出力が詰まると、指示は捨てられる。あとで出すのは、その周期のドアと車速で決め直した指示だけ
（docs/test-plans/DTE-84.md）。
"""

import pytest
from conftest import LOCKED, RELOCK_TICKS, UNLOCKED, Bench, Ecu, press_and_unlock, protect
from piped_ecu import PipedEcu, Start, lock_lines, unlocked_door

CHECK_TICKS = 30  # 300 ms
TRIES = 3
LIMIT_TICKS = CHECK_TICKS * TRIES  # 3回目の確かめが終わるまで
AGE_TICKS = 20  # 錠の状態の期限（200 ms）
SPEED_TICKS = 20  # 車速を送り直す間隔
SPEED_UNKNOWN = 254
ROUND = 5  # 途中で変える操作のあとに進める周期


def lost_lock(bench: Bench, start: Start) -> tuple[PipedEcu, int]:
    """10秒の施錠の指示を、詰まりで捨てた ecu_b と、捨てた周期。"""
    door, unlocked = unlocked_door(bench, start)
    door.block()
    door.advance(unlocked + RELOCK_TICKS - door.now)
    return door, door.now


def closed_door(start: Start) -> PipedEcu:
    """ドアが閉まり、施錠されている ecu_b。"""
    door = start("ecu_b")
    door.door = "set door_state 0"
    door.tick()
    return door


def lost_unlock(bench: Bench, start: Start) -> tuple[PipedEcu, int]:
    """停車中に受けた解錠の指示を、詰まりで捨てた ecu_b と、捨てた周期。"""
    door = closed_door(start)
    challenge = bench.request_challenge(door)  # type: ignore[arg-type]  # 使うのは tick だけ
    bench.inject(protect(bench.key, 1000, challenge=challenge))
    door.block()
    door.tick()
    return door, door.now


def send_speed(bench: Bench, door: PipedEcu, kmh: int) -> None:
    """正規の手順で車速を届ける。2周期進む。"""
    bench.send_speed(door, kmh)  # type: ignore[arg-type]
    door.tick()


def keep_stopped(bench: Bench, door: PipedEcu, until: int) -> None:
    """until の周期まで、停車中の車速を送り続ける。"""
    while door.now < until - SPEED_TICKS:
        send_speed(bench, door, 0)
        door.advance(SPEED_TICKS - 2)
    door.advance(until - door.now)


def assert_unlocks_and_relocks(bench: Bench, door: PipedEcu) -> None:
    """守りのあとも、正規の要求で解錠し、10秒で施錠する。"""
    door.watch(LIMIT_TICKS)
    bench.unlock(door, counter=2000)  # type: ignore[arg-type]
    unlocked = door.now
    expected = [f"io lock_command 1 {unlocked}", f"io lock_command 0 {unlocked + RELOCK_TICKS}"]
    assert lock_lines(door.watch(RELOCK_TICKS + ROUND)) == expected
    assert door.end() == 0


@pytest.mark.parametrize("value", [1, 2], ids=["開", "分からない"])
def test_door_opened_while_blocked_is_not_locked(bench: Bench, start: Start, value: int) -> None:
    """SG-001：詰まっている間に開いたドアへ、古い施錠の指示を出さない。閉め直しても施錠しない。"""
    door, _ = lost_lock(bench, start)
    door.advance(ROUND)
    door.door = f"set door_state {value}"
    door.advance(ROUND)
    lines = door.unblock()
    lines += door.watch(LIMIT_TICKS)
    door.door = "set door_state 0"
    lines += door.watch(RELOCK_TICKS + LIMIT_TICKS)
    assert lock_lines(lines) == []
    assert_unlocks_and_relocks(bench, door)


@pytest.mark.parametrize(("kmh", "reason"), [(30, 1), (SPEED_UNKNOWN, 2)], ids=["走行中", "分からない"])
def test_moving_while_blocked_drops_unlock(bench: Bench, start: Start, kmh: int, reason: int) -> None:
    """SG-004：詰まっている間に走り出したら、古い解錠の指示を出さない。また止まっても解錠しない。"""
    door, lost = lost_unlock(bench, start)
    send_speed(bench, door, kmh)
    send_speed(bench, door, 0)
    lines = door.unblock()
    lines += door.watch(lost + RELOCK_TICKS + LIMIT_TICKS - door.now)
    assert lock_lines(lines) == [f"io lock_command 0 {lost + RELOCK_TICKS}"]
    denials = [line for line in lines if line.startswith("io unlock_denied")]
    assert denials == [f"io unlock_denied {reason} {lost + CHECK_TICKS}"]
    assert_unlocks_and_relocks(bench, door)


@pytest.mark.parametrize(
    ("blocked", "arrival"),
    [(CHECK_TICKS - ROUND, CHECK_TICKS), (LIMIT_TICKS + ROUND, 2 * CHECK_TICKS + RELOCK_TICKS)],
    ids=["確かめの前に空いた", "3回を使い切ったあとに空いた"],
)
def test_lock_command_reaches_after_block(bench: Bench, start: Start, blocked: int, arrival: int) -> None:
    """ドアが閉まったままなら、施錠の指示は、決め直した周期の数字で1回だけ届く。"""
    door, lost = lost_lock(bench, start)
    door.advance(blocked)
    lines = door.unblock()
    lines += door.watch(lost + arrival + LIMIT_TICKS - door.now)
    assert lock_lines(lines) == [f"io lock_command 0 {lost + arrival}"]
    faults = [line.split()[2] for line in lines if line.startswith("io lock_fault")]
    assert faults == ([] if arrival == CHECK_TICKS else ["1", "0"])
    assert_unlocks_and_relocks(bench, door)


def test_short_block_does_not_lose_unlock(bench: Bench, start: Start) -> None:
    """停車したままなら、解錠の指示は次の確かめの周期に届く。10秒は、そこから数える。"""
    door, lost = lost_unlock(bench, start)
    door.advance(CHECK_TICKS - ROUND)
    lines = door.unblock()
    again = lost + CHECK_TICKS
    lines += door.watch(again + RELOCK_TICKS + LIMIT_TICKS - door.now)
    assert lock_lines(lines) == [f"io lock_command 1 {again}", f"io lock_command 0 {again + RELOCK_TICKS}"]
    assert_unlocks_and_relocks(bench, door)


def test_unlock_is_dropped_after_three_tries(bench: Bench, start: Start) -> None:
    """900 ms たっても届かない解錠は捨てて、理由と故障を知らせる。持ち主が離れたあとで解錠しない。"""
    door, lost = lost_unlock(bench, start)
    keep_stopped(bench, door, lost + LIMIT_TICKS)
    lines = door.unblock()
    lines += door.watch(RELOCK_TICKS + LIMIT_TICKS)
    last = lost + 2 * CHECK_TICKS
    assert lock_lines(lines) == [f"io lock_command 0 {last + RELOCK_TICKS}"]
    assert f"io unlock_denied 3 {lost + LIMIT_TICKS}" in lines
    assert f"io lock_fault 1 {lost + LIMIT_TICKS}" in lines
    assert_unlocks_and_relocks(bench, door)


def test_unread_unlock_is_locked_again(bench: Bench, start: Start) -> None:
    """書けた解錠の指示が、読まれずに残り、あとで読まれても、10秒の施錠で閉まる。"""
    door = closed_door(start)
    challenge = bench.request_challenge(door)  # type: ignore[arg-type]
    bench.inject(protect(bench.key, 1000, challenge=challenge))
    door.quiet = True
    door.tick()
    first = door.now
    keep_stopped(bench, door, first + LIMIT_TICKS)
    assert lock_lines(door.drain()) == [f"io lock_command 1 {first + CHECK_TICKS * i}" for i in range(TRIES)]
    assert door.lock == f"set lock_state {UNLOCKED}"
    relock = first + 2 * CHECK_TICKS + RELOCK_TICKS
    lines = door.watch(relock + LIMIT_TICKS - door.now)
    assert lock_lines(lines) == [f"io lock_command 0 {relock}"]
    assert door.lock == f"set lock_state {LOCKED}"
    assert_unlocks_and_relocks(bench, door)


def test_unread_unlock_is_locked_again_when_relock_is_lost(bench: Bench, start: Start) -> None:
    """書けた解錠は読まれずに残り、10秒の施錠だけが詰まりで捨てられた。あとで読まれて開いても、また施錠する。"""
    door = closed_door(start)
    door.quiet = True
    bench.unlock(door, counter=1000)  # type: ignore[arg-type]
    first = door.now
    keep_stopped(bench, door, first + LIMIT_TICKS)
    door.block()
    door.advance(first + 2 * CHECK_TICKS + RELOCK_TICKS + ROUND - door.now)
    unlocks = [f"io lock_command 1 {first + CHECK_TICKS * i}" for i in range(TRIES)]
    assert lock_lines(door.unblock()) == unlocks
    assert door.lock == f"set lock_state {UNLOCKED}"
    lines = door.watch(RELOCK_TICKS + LIMIT_TICKS)
    assert [line.split()[2] for line in lock_lines(lines)] == ["0"]
    assert door.lock == f"set lock_state {LOCKED}"
    assert_unlocks_and_relocks(bench, door)


def test_flood_does_not_starve_lock_command(bench: Bench, start: Start) -> None:
    """記録の行を書かせ続けても、空いた場所は錠への指示のために残り、3回のうちに施錠の指示が出る。"""
    door, lost = lost_lock(bench, start)
    door.advance(ROUND)
    door.drain()  # 大きさは、小さいまま
    while door.now < lost + LIMIT_TICKS:
        for _ in range(10):
            door.send("unknown")
        door.advance(1)
    assert lock_lines(door.drain())[0] == f"io lock_command 0 {lost + CHECK_TICKS}"
    assert_unlocks_and_relocks(bench, door)


def lock_writes(door: Ecu) -> list[int]:
    return [value for name, value in door.io_log if name == "lock_command"]


def test_stuck_lock_is_retried_and_reported(bench: Bench, door: Ecu) -> None:
    """指示は届くが、錠が動かない。3回でやめて故障を知らせ、10秒ごとに1回だけ試す。直れば、故障が消える。"""
    press_and_unlock(bench.start("ecu_a"), door)
    door.tick(CHECK_TICKS)
    door.lock_moves = False
    before = len(lock_writes(door))
    door.tick(RELOCK_TICKS - CHECK_TICKS + LIMIT_TICKS - 1)
    assert lock_writes(door)[before:] == [LOCKED] * TRIES
    assert "lock_fault" not in door.io
    door.tick()
    assert door.io["lock_fault"] == 1
    door.tick(RELOCK_TICKS)
    assert lock_writes(door)[before:] == [LOCKED] * (TRIES + 1)
    door.lock_moves = True
    door.tick(RELOCK_TICKS)
    assert lock_writes(door)[before:] == [LOCKED] * (TRIES + 2)
    assert door.io["lock_fault"] == 0


def assert_lock_works(bench: Bench, door: Ecu) -> None:
    """正しい値が届けば、故障が消え、要求で解錠し、10秒で施錠する。"""
    door.tick(ROUND)
    assert door.io["lock_fault"] == 0
    press_and_unlock(bench.start("ecu_a"), door)
    assert door.io["lock_command"] == UNLOCKED
    door.tick(RELOCK_TICKS + LIMIT_TICKS)
    assert door.io["lock_command"] == LOCKED
    assert door.io["lock_fault"] == 0


@pytest.mark.parametrize("value", [" 3", " 255", " 256", " x", " -1", " 1 0", ""])
def test_bad_lock_state_is_unknown(bench: Bench, door: Ecu, value: str) -> None:
    """センサーが読めない値だけを送る間は「分からない」。記録して故障を知らせ、錠は動かさない。"""
    door.tick(CHECK_TICKS)
    before = lock_writes(door)
    rounds = AGE_TICKS // ROUND + 1
    for _ in range(rounds):
        door.send(f"set lock_state{value}")
        door.tick(ROUND)
    assert door.events == ["IO_INVALID"] * rounds
    assert door.io["lock_fault"] == 1
    door.tick(RELOCK_TICKS)
    assert lock_writes(door) == before
    door.send(f"set lock_state {LOCKED}")
    assert_lock_works(bench, door)


def test_bad_lock_state_name_is_ignored(bench: Bench, door: Ecu) -> None:
    """長い名前を途中で切って、錠の状態と取り違えない。"""
    door.tick(CHECK_TICKS)
    door.send("set lock_state_" + "x" * 30 + " 1")
    door.tick(AGE_TICKS + ROUND)
    assert door.events == ["IO_UNKNOWN"]
    assert "lock_fault" not in door.io
    press_and_unlock(bench.start("ecu_a"), door)
    assert door.io["lock_command"] == UNLOCKED


def test_bad_lock_state_silence_is_unknown(bench: Bench, door: Ecu) -> None:
    """SWR-052：200 ms 届かなければ「分からない」。最後の値を使い続けない。"""
    door.tick(CHECK_TICKS)
    door.stop_sensor("lock_state")
    door.send(f"set lock_state {LOCKED}")
    door.tick(AGE_TICKS - 1)
    assert "lock_fault" not in door.io
    door.tick(2)
    assert door.io["lock_fault"] == 1
    door.repair_sensor("lock_state")
    door.send(f"set lock_state {LOCKED}")
    assert_lock_works(bench, door)


def test_false_lock_state_never_starts_a_command(bench: Bench, door: Ecu) -> None:
    """偽の錠の状態をどの順で送っても、要求なしに指示は始まらない。"""
    door.tick(CHECK_TICKS)
    before = lock_writes(door)
    door.stop_sensor("lock_state")
    for value in (1, 0, 2, 1, 2, 0, 1, 1, 0):
        for _ in range(LIMIT_TICKS // ROUND):
            door.send(f"set lock_state {value}")
            door.tick(ROUND)
    door.tick(RELOCK_TICKS)
    assert lock_writes(door) == before
    door.repair_sensor("lock_state")
    door.send(f"set lock_state {LOCKED}")
    assert_lock_works(bench, door)
