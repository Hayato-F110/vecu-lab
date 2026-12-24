"""保存が遅くても、周期・解錠・10秒の再ロックが変わらないこと（SWR-013・024、SYS-001・002）。"""

import subprocess
import time
from collections.abc import Callable
from pathlib import Path

import can
import pytest
from conftest import NAMES, SYSTEM, Bench, Ecu

pytestmark = pytest.mark.realtime
SlowSave = Callable[[int], None]
SOURCE = Path(__file__).with_name("slow_fsync.c")
TICK = SYSTEM["tick_ms"] / 1000


@pytest.fixture(scope="session")
def library(tmp_path_factory: pytest.TempPathFactory) -> Path:
    path = tmp_path_factory.mktemp("slow") / "slow_fsync.so"
    subprocess.run(["gcc", "-shared", "-fPIC", "-O2", "-o", str(path), str(SOURCE)], check=True)
    return path


@pytest.fixture
def slow_save(bench: Bench, library: Path, tmp_path: Path, monkeypatch: pytest.MonkeyPatch) -> SlowSave:
    """これから始める ECU の fsync を、指定した ms だけ遅くする関数。動いている間も変えられる。"""
    setting = tmp_path / "slow_ms"
    original = bench.env

    def env(name: str) -> dict[str, str]:
        extra = {"LD_PRELOAD": str(library), "SLOW_FSYNC_FILE": str(setting)}
        # ASan は、自分より先に入ったものがあると止まる。ここでは、わざと先に入れている
        return {**original(name), **extra, "ASAN_OPTIONS": "verify_asan_link_order=0"}

    def change(milliseconds: int) -> None:
        temporary = setting.with_suffix(".new")
        temporary.write_text(str(milliseconds))
        temporary.replace(setting)

    monkeypatch.setattr(bench, "env", env)
    change(0)
    return change


def start_locked(bench: Bench) -> tuple[Ecu, Ecu, int, float]:
    """2つの ECU を始めて施錠を待つ。返すのは ecu_a・ecu_b・施錠の周期と、その時刻。"""
    door = bench.start("ecu_b", manual=False)
    ecu_a = bench.start("ecu_a", manual=False)
    door.send("set door_state 0")
    first = tick_of(door.wait_for("io lock_command 0"))
    start = time.monotonic()
    ecu_a.send("set vehicle_speed 0")
    time.sleep(0.8)  # 200 ms ごとに送る車速が、遅い保存でも届くまで
    return ecu_a, door, first, start


def tick_of(line: str) -> int:
    return int(line.split()[3])


def assert_relocks_on_time(door: Ecu, unlocked: int, first: int, start: float) -> None:
    relocked = tick_of(door.wait_for("io lock_command 0"))
    elapsed = time.monotonic() - start
    assert (relocked - unlocked) * TICK == pytest.approx(10.0)
    assert -0.2 <= elapsed - (relocked - first) * TICK <= 0.2


@pytest.mark.parametrize("milliseconds", [0, 10, 20, 30, 50])
def test_unlocks_and_relocks_with_slow_save(bench: Bench, slow_save: SlowSave, milliseconds: int) -> None:
    """工場出荷の状態から始める。最初の1回が、いちばん多く保存する。"""
    slow_save(milliseconds)
    ecu_a, door, first, start = start_locked(bench)
    ecu_a.send("set key_input 1")
    unlocked = tick_of(door.wait_for("io lock_command 1", timeout=3))
    assert_relocks_on_time(door, unlocked, first, start)


@pytest.mark.parametrize("milliseconds", [50, 80])
def test_relocks_on_time_when_save_gets_slow_after_unlock(
    bench: Bench, slow_save: SlowSave, milliseconds: int
) -> None:
    ecu_a, door, first, start = start_locked(bench)
    ecu_a.send("set key_input 1")
    unlocked = tick_of(door.wait_for("io lock_command 1", timeout=3))
    slow_save(milliseconds)
    assert_relocks_on_time(door, unlocked, first, start)


def recorded_frames(bench: Bench) -> list[tuple[str, bytes]]:
    frames = []
    message: can.Message | None = bench.bus.recv(timeout=0.05)
    end = time.monotonic() + 1
    while message is not None and time.monotonic() < end:
        frames.append((NAMES[message.arbitration_id], bytes(message.data)))
        message = bench.bus.recv(timeout=0.05)
    return frames


def test_very_slow_save_does_not_unlock_or_stop_time(bench: Bench, slow_save: SlowSave) -> None:
    """保存に1秒かかる間は、解錠しない。録ったフレームも通らず、周期も止まらない。速さが戻れば通る。"""
    ecu_a, door, first, start = start_locked(bench)
    slow_save(1000)
    ecu_a.send("set key_input 1")
    time.sleep(1.5)
    for name, data in recorded_frames(bench):
        bench.inject(data, name)
    with pytest.raises(TimeoutError):
        door.wait_for("io lock_command 1", timeout=2.5)
    door.send("set door_state 1")
    door.send("set door_state 0")
    door.send("unknown")
    now = tick_of(door.wait_for("event COMMAND_INVALID"))
    assert -0.2 <= (time.monotonic() - start) - (now - first) * TICK <= 0.2
    slow_save(0)
    time.sleep(2)  # 途中の保存が終わり、新しい車速が届くまで
    ecu_a.send("set key_input 1")
    door.wait_for("io lock_command 1", timeout=3)


@pytest.mark.parametrize("wait_ms", [0, 20, 60, 100, 140, 200])
def test_replay_after_power_loss_during_save(bench: Bench, slow_save: SlowSave, wait_ms: int) -> None:
    """解錠の手順のいろいろな所で ecu_b を切り、起動し直して録ったフレームを流しても、通らない。"""
    slow_save(50)
    ecu_a, door, _, _ = start_locked(bench)
    bench.frames(speed=None)
    ecu_a.send("set key_input 1")
    time.sleep(wait_ms / 1000)
    door.kill()
    ecu_a.kill()
    frames = recorded_frames(bench)
    slow_save(0)
    door = bench.start("ecu_b", manual=False)
    door.send("set door_state 0")
    door.wait_for("io lock_command 0")
    for name, data in frames:
        bench.inject(data, name)
    with pytest.raises(TimeoutError):
        door.wait_for("io lock_command 1", timeout=1)
    ecu_a = bench.start("ecu_a", manual=False)
    ecu_a.send("set vehicle_speed 0")
    time.sleep(0.8)
    ecu_a.send("set key_input 1")
    door.wait_for("io lock_command 1", timeout=3)
