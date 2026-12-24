"""試験台そのものの確かめ。落ちたときに原因が分かることと、本当の時計のテストの決まり。"""

import threading
import time

import pytest
from conftest import Bench, Ecu


def test_timeout_shows_what_happened(bench: Bench, door: Ecu) -> None:
    """待っても来ないとき、それまでの出来事と、解錠を断った理由が、失敗の文に出る。"""
    bench.unlock(door, speed=None)  # 車速を送らないので、断られる
    door.tick()
    assert door.denials
    for _ in range(3):
        door.send("unknown")
    door.tick()  # 3回とも届いてから待つ。PC が混んでいても、件数が変わらないように
    with pytest.raises(TimeoutError) as failure:
        door.wait_for("io never", timeout=0.5)
    text = str(failure.value)
    assert "ecu_b" in text
    assert "io never" in text
    assert "COMMAND_INVALID stdin 3回" in text  # 同じ出来事が何十回も続くことがあるので、件数でまとめる
    assert f"断った理由：{door.denials}" in text


def test_timeout_shows_other_ecu(bench: Bench, door: Ecu) -> None:
    """もう片方の ECU の、まだ読んでいない出来事も出る。先にあきらめるのは、送る側のことがある。"""
    ecu_a = bench.start("ecu_a")
    ecu_a.send("unknown")
    for _ in range(2000):
        if not ecu_a._lines.empty():
            break
        time.sleep(0.01)
    with pytest.raises(TimeoutError, match="ecu_a の出来事：COMMAND_INVALID stdin 1回"):
        door.wait_for("io never", timeout=0.5)


def test_real_clock_needs_realtime_mark(bench: Bench) -> None:
    """印を付け忘れると、重い検査と同時に流れて、たまに落ちる。忘れたら、いつでも落ちるようにする。"""
    with pytest.raises(AssertionError, match="realtime"):
        bench.start("ecu_b", manual=False)


def test_timeout_is_total_even_if_lines_keep_coming(bench: Bench, door: Ecu) -> None:
    """待つ時間は全体で数える。1行ごとに数え直すと、出来事が続く間は終わらない（DTE-46）。"""

    def keep_reporting() -> None:
        for _ in range(30):
            door.send("unknown")
            time.sleep(0.1)

    reporter = threading.Thread(target=keep_reporting)
    start = time.monotonic()
    reporter.start()
    with pytest.raises(TimeoutError):
        door.wait_for("io never", timeout=0.5)
    waited = time.monotonic() - start
    reporter.join()
    assert waited < 2.0


@pytest.mark.parametrize("realtime", [False, pytest.param(True, marks=pytest.mark.realtime)])
def test_only_realtime_saves_in_memory(bench: Bench, realtime: bool) -> None:
    """本当の時計のテストだけ、保存先をメモリーの上に置く。ほかは、今までどおりディスクの上で確かめる。"""
    assert {path.is_relative_to("/dev/shm") for path in bench.nvm.values()} == {realtime}  # noqa: S108
