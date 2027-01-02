"""ECU のプロセスが止まったあと（SWR-049）。本当の時計で動かし、プロセスを止める合図で止める。

止まっている間も、センサーと CAN の相手は動き続ける。再開のあと、止まる前の値を新しいとみなさず、
届いていた値を古いとみなさないことを見る。
"""

import os
import signal
import time
from collections.abc import Callable, Iterator
from contextlib import contextmanager

import pytest
from conftest import LOCKED, UNLOCKED, Bench, Ecu, protect, unprotect

pytestmark = pytest.mark.realtime
TICK_S = 0.01
RELOCK_TICKS = 1000
SETTLE_S = 0.3  # 送った値が届いて、次の周期で使われるまで待つ時間
CHALLENGE = bytes(range(8))  # ecu_b の役で出す問い
SPEED_UNKNOWN = 2  # unlock_denied の、車速が分からない
# 届かないとするまでの周期の数。500 ms と 200 ms。設定から読まずに書く
LOST_TICKS, INPUT_LOST_TICKS = 50, 20
ATTEMPTS = 3  # 起こしていない停止（PC の混雑）が混ざった回の、やり直しの上限


@contextmanager
def stopped(ecu: Ecu, seconds: float) -> Iterator[None]:
    """ecu を seconds 秒だけ止める。止まったことを確かめてから、中の処理をする。"""
    os.kill(ecu.process.pid, signal.SIGSTOP)
    _, status = os.waitpid(ecu.process.pid, os.WUNTRACED)
    assert os.WIFSTOPPED(status)
    begin = time.monotonic()
    try:
        yield
        time.sleep(max(0.0, begin + seconds - time.monotonic()))
    finally:
        os.kill(ecu.process.pid, signal.SIGCONT)


def tick_of(line: str) -> int:
    return int(line.split()[-1])


def faults(ecu: Ecu) -> int:
    """今までに、ドアの故障を知らせた回数。"""
    ecu.history()
    return ecu.io_log.count(("door_fault", 1))


@pytest.fixture
def closed(bench: Bench) -> Ecu:
    """ドアが閉まり、施錠した ecu_b。センサーは 50 ms ごとに「閉」を送り続ける。"""
    ecu = bench.start("ecu_b", manual=False)
    ecu.send("set door_state 0")
    ecu.wait_for(f"io lock_command {LOCKED}")
    return ecu


def answer_speed(bench: Bench, kmh: int = 0) -> None:
    """ecu_b の問いに、ecu_a の役で、正規の車速を答える。"""
    challenge = unprotect(bench.speed_key, bench.capture("SpeedChallenge"), "SpeedChallenge")[1]
    bench.inject(bench.speed_frame(challenge, kmh), "VehicleSpeed")


def send_speed(bench: Bench, kmh: int = 0) -> None:
    """ecu_a の役で、正規の車速を届ける。"""
    bench.sent()
    bench.inject(bench.speed_start_frame(), "SpeedStart")
    answer_speed(bench, kmh)


def read_challenge(bench: Bench) -> bytes:
    return unprotect(bench.key, bench.capture("UnlockChallenge"), "UnlockChallenge")[1]


def request_challenge(bench: Bench) -> bytes:
    bench.inject(bench.start_frame(), "UnlockStart")
    return read_challenge(bench)


def unlock(bench: Bench, ecu_b: Ecu, counter: int) -> int:
    """正規の手順で解錠させ、解錠した周期の番号を返す。"""
    send_speed(bench)
    bench.inject(protect(bench.key, counter, challenge=request_challenge(bench)))
    return tick_of(ecu_b.wait_for(f"io lock_command {UNLOCKED}"))


def test_stop_does_not_make_fresh_door_unknown(closed: Ecu) -> None:
    """300 ms 止まっても、センサーが送り続けていれば、故障を知らせない。飛ばしたことは1回記録する。"""
    before = faults(closed)
    with stopped(closed, 0.3):
        pass
    time.sleep(SETTLE_S)
    assert faults(closed) == before
    assert closed.events.count("CYCLES_SKIPPED") == 1


def test_door_is_unknown_after_stop_without_input(closed: Ecu) -> None:
    """止まっている間に入力も止まれば、再開してすぐ「分からない」になる。番号は、本当の時間だけ進む。"""
    closed.stop_sensor("door_state")
    closed.send("bogus")  # 止める直前の、周期の番号を知るため
    start = tick_of(closed.wait_for("event COMMAND_INVALID stdin"))
    with stopped(closed, 0.3):
        pass
    lost = tick_of(closed.wait_for("io door_fault 1"))
    assert 29 <= lost - start <= 40


def test_door_opened_while_stopped_is_not_locked(bench: Bench, closed: Ecu) -> None:
    """10秒の直前に止まり、その間にドアが開いた。たまった古い「閉」が多くても、施錠しない。"""
    unlock(bench, closed, 1000)
    begin = time.monotonic()
    time.sleep(begin + 9.85 - time.monotonic())
    with stopped(closed, 0.4):
        for _ in range(1000):  # 1周期に読む量（128 バイト）の、約130回ぶん
            closed.send("set door_state 0")
        closed.send("set door_state 1")
    time.sleep(1.5)
    closed.history()
    assert closed.io["lock_command"] == UNLOCKED


def test_old_speed_is_unknown_after_stop(bench: Bench, closed: Ecu) -> None:
    """500 ms より長く止まれば、止まる前の「停車中」では解錠しない。新しい車速が届けば解錠する。"""
    send_speed(bench)
    time.sleep(SETTLE_S / 3)
    with stopped(closed, 0.7):
        bench.inject(bench.start_frame(), "UnlockStart")
    bench.inject(protect(bench.key, 1000, challenge=read_challenge(bench)))
    closed.wait_for("io unlock_denied")
    assert closed.io["lock_command"] == LOCKED
    unlock(bench, closed, 2000)


def test_old_challenge_is_refused_after_stop(bench: Bench, closed: Ecu) -> None:
    """200 ms より長く止まれば、止まる前の問いに答えた要求を断る。新しい問いなら受け入れる。"""
    send_speed(bench)
    challenge = request_challenge(bench)
    with stopped(closed, 0.3):
        bench.inject(protect(bench.key, 1000, challenge=challenge))
    closed.wait_for("event CHALLENGE_MISSING UnlockCmd")
    time.sleep(SETTLE_S)
    closed.history()
    assert closed.io["lock_command"] == LOCKED
    assert "NVM_LATE" not in closed.events
    unlock(bench, closed, 2000)


def test_old_key_press_is_not_answered_after_stop(bench: Bench) -> None:
    """ecu_a が 200 ms より長く止まれば、止まる前のキー操作のために、遅れた問いへ答えない。"""
    ecu_a = bench.start("ecu_a", manual=False)
    ecu_a.send("set key_input 1")
    bench.capture("UnlockStart")
    with stopped(ecu_a, 0.3):
        bench.inject(protect(bench.key, 1, CHALLENGE, message="UnlockChallenge"), "UnlockChallenge")
    ecu_a.wait_for("event CHALLENGE_UNEXPECTED UnlockChallenge")
    time.sleep(SETTLE_S)
    assert "UnlockCmd" not in bench.sent()
    ecu_a.send("set key_input 1")
    bench.capture("UnlockStart")
    bench.inject(protect(bench.key, 2, CHALLENGE, message="UnlockChallenge"), "UnlockChallenge")
    unprotect(bench.key, bench.capture("UnlockCmd"), "UnlockCmd", CHALLENGE)


def test_stop_does_not_shorten_relock(bench: Bench, closed: Ecu) -> None:
    """10秒を数えている間に 500 ms 止まると、その分だけ遅れて施錠する。"""
    unlocked = unlock(bench, closed, 1000)
    begin = time.monotonic()
    time.sleep(1.0)
    with stopped(closed, 0.5):
        pass
    relocked = tick_of(closed.wait_for(f"io lock_command {LOCKED}"))
    assert 48 <= relocked - unlocked - RELOCK_TICKS <= 60
    assert time.monotonic() - begin == pytest.approx((relocked - unlocked) * TICK_S, abs=0.2)


# ---- 止まっていた時間で、正しい相手を疑わない（SWR-050・SWR-051） ----


def lost(ecu: Ecu) -> list[int]:
    """車速が届かない故障の知らせ。出た順。"""
    ecu.history()
    name = {"ecu_a": "speed_input_fault", "ecu_b": "speed_lost_fault"}[ecu.name]
    return [value for io, value in ecu.io_log if io == name]


def tick_now(ecu: Ecu) -> int:
    """今の周期の番号。読めない行を送り、断った記録の番号を読む。"""
    ecu.send("bogus")
    return tick_of(ecu.wait_for("event COMMAND_INVALID stdin"))


def without_other_stops(ecu: Ecu, attempt: Callable[[], None]) -> None:
    """attempt を流す。attempt が起こす1回の停止のほかに止まったら、やり直す。毎回混ざれば落とす。"""
    for _ in range(ATTEMPTS):
        ecu.history()
        before = ecu.events.count("CYCLES_SKIPPED")
        try:
            attempt()
        except (AssertionError, TimeoutError):
            ecu.history()
            if ecu.events.count("CYCLES_SKIPPED") - before == 1:
                raise
            continue
        ecu.history()
        if ecu.events.count("CYCLES_SKIPPED") - before == 1:
            return
    pytest.fail("起こしていない停止が、毎回混ざった")


def test_stop_is_not_lost_speed(bench: Bench, closed: Ecu) -> None:
    """届いてから 100 ms で止まり、600 ms 止まる。再開の 200 ms あとに次が届く。故障ではない。"""

    def attempt() -> None:
        send_speed(bench)
        time.sleep(0.1)
        before = len(lost(closed))
        with stopped(closed, 0.6):
            pass
        time.sleep(0.2)
        send_speed(bench)
        time.sleep(0.1)
        assert lost(closed)[before:] == []

    without_other_stops(closed, attempt)


def test_lost_speed_is_reported_after_stop(bench: Bench, closed: Ecu) -> None:
    """止まったあと、本当に届かなければ、動いた時間が 500 ms になった周期に1回だけ知らせる。"""

    def attempt() -> None:
        send_speed(bench)
        received = tick_now(closed)
        time.sleep(0.1)
        before = len(lost(closed))
        with stopped(closed, 0.6):
            pass
        reported = tick_of(closed.wait_for("io speed_lost_fault 1"))
        # 番号は、止まった分（60 くらい）も進む。その分を除くと、50 くらい
        assert LOST_TICKS + 50 <= reported - received <= LOST_TICKS + 70
        time.sleep(0.2)
        assert lost(closed)[before:] == [1]
        send_speed(bench)
        closed.wait_for("io speed_lost_fault 0")

    without_other_stops(closed, attempt)


def test_unlock_is_denied_until_new_speed_after_stop(bench: Bench, closed: Ecu) -> None:
    """SG-004：500 ms より前の「停車中」では、再開の直後も解錠しない。"""
    send_speed(bench)
    time.sleep(0.1)
    with stopped(closed, 0.6):
        bench.inject(bench.start_frame(), "UnlockStart")
    bench.inject(protect(bench.key, 1000, challenge=read_challenge(bench)))
    closed.wait_for(f"io unlock_denied {SPEED_UNKNOWN}")
    assert closed.io["lock_command"] == LOCKED
    unlock(bench, closed, 2000)


def test_repeated_stops_do_not_hide_lost_speed(bench: Bench, closed: Ecu) -> None:
    """「200 ms 止まる・100 ms 動く」をくり返しても、動いた時間が 500 ms を超えれば知らせる。"""
    send_speed(bench)
    time.sleep(0.1)
    before = len(lost(closed))
    for _ in range(10):  # 動く時間は、合わせて1秒
        with stopped(closed, 0.2):
            pass
        time.sleep(0.1)
    assert lost(closed)[before:] == [1]
    send_speed(bench)
    closed.wait_for("io speed_lost_fault 0")


def test_stop_is_not_a_sensor_fault(bench: Bench) -> None:
    """ecu_a が止まっても、送り続けるセンサーを疑わない。センサーも止まれば、200 ms 動いたら知らせる。"""
    ecu_a = bench.start("ecu_a", manual=False)
    ecu_a.send("set vehicle_speed 0")
    time.sleep(SETTLE_S)

    def sensor_sends() -> None:
        before = len(lost(ecu_a))
        with stopped(ecu_a, 0.6):
            pass
        time.sleep(SETTLE_S)
        assert lost(ecu_a)[before:] == []

    def sensor_stops() -> None:
        ecu_a.stop_sensor("vehicle_speed")
        ecu_a.send("set vehicle_speed 0")
        received = tick_now(ecu_a)
        with stopped(ecu_a, 0.6):
            pass
        reported = tick_of(ecu_a.wait_for("io speed_input_fault 1"))
        ecu_a.repair_sensor("vehicle_speed")
        ecu_a.send("set vehicle_speed 0")
        ecu_a.wait_for("io speed_input_fault 0")
        assert INPUT_LOST_TICKS + 50 <= reported - received <= INPUT_LOST_TICKS + 70

    # 1回の停止ごとに分ける。2回まとめると、前半で落ちたとき、回数が合わず、混雑とみなしてやり直す
    without_other_stops(ecu_a, sensor_sends)
    without_other_stops(ecu_a, sensor_stops)


def test_start_held_during_stop_is_not_lost_speed(bench: Bench, closed: Ecu) -> None:
    """届いてから 200 ms で、次の開始の合図を待つ間に 320 ms 止まる。合図は1つたまる。"""

    def attempt() -> None:
        send_speed(bench)
        time.sleep(0.2)
        before = len(lost(closed))
        bench.sent()
        with stopped(closed, 0.32):
            bench.inject(bench.speed_start_frame(), "SpeedStart")
        answer_speed(bench)
        time.sleep(0.1)
        assert lost(closed)[before:] == []

    without_other_stops(closed, attempt)


@pytest.mark.parametrize("shift", range(10))
def test_real_pair_survives_one_stop(bench: Bench, closed: Ecu, shift: int) -> None:
    """本物の ecu_a とつなぎ、送る周期（200 ms）の中の、止める所を 20 ms ずつずらす。"""
    ecu_a = bench.start("ecu_a", manual=False)
    ecu_a.send("set vehicle_speed 0")

    def attempt() -> None:
        time.sleep(0.6 + 0.02 * shift)
        before = len(lost(closed))
        with stopped(closed, 0.32):
            pass
        time.sleep(SETTLE_S)
        assert lost(closed)[before:] == []

    without_other_stops(closed, attempt)
