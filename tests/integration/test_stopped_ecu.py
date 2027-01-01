"""ECU のプロセスが止まったあと（SWR-049）。本当の時計で動かし、プロセスを止める合図で止める。

止まっている間も、センサーと CAN の相手は動き続ける。再開のあと、止まる前の値を新しいとみなさず、
届いていた値を古いとみなさないことを見る。
"""

import os
import signal
import time
from collections.abc import Iterator
from contextlib import contextmanager

import pytest
from conftest import LOCKED, UNLOCKED, Bench, Ecu, protect, unprotect

pytestmark = pytest.mark.realtime
TICK_S = 0.01
RELOCK_TICKS = 1000
SETTLE_S = 0.3  # 送った値が届いて、次の周期で使われるまで待つ時間
CHALLENGE = bytes(range(8))  # ecu_b の役で出す問い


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


def send_speed(bench: Bench, kmh: int = 0) -> None:
    """ecu_a の役で、正規の車速を届ける。"""
    bench.sent()
    bench.inject(bench.speed_start_frame(), "SpeedStart")
    challenge = unprotect(bench.speed_key, bench.capture("SpeedChallenge"), "SpeedChallenge")[1]
    bench.inject(bench.speed_frame(challenge, kmh), "VehicleSpeed")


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
