"""出力の読み手がいなくなっても、読まなくなっても、ECU が動き続けること（SWR-044）。

出力は試験が読むもので、錠の動きを決めない。何もしないと、読み手のいない出力に書いたときは、合図（SIGPIPE）で
プロセスが終わり、読まれずにいっぱいになった出力に書いたときは、読まれるまで待たされる。どちらも施錠されない
（docs/test-plans/DTE-59.md、docs/test-plans/DTE-72.md）。
"""

import array
import fcntl
import os
import re
import secrets
import subprocess
import termios
import threading
import time
from collections.abc import Callable, Iterator
from pathlib import Path

import pytest
from conftest import BUILD, SENSOR_PERIOD_S, SENSOR_PERIOD_TICKS, UPDATE_KEY_NAMES, Bench, protect

RELOCK_TICKS = 1000
REAL_TICK_S = 0.03  # 本当の時計のときの1回の待ち。10 ms の周期を、余裕を見て3つ分
TIMEOUT = 20
SMALL_PIPE = 4096
LARGE_PIPE = 65536
FILL_LINES = 300  # 小さくしたパイプの2倍以上の、記録の行を書かせる
LINE = re.compile(r"ready|(io|event) \w+ \w+ \d+|done \d+")


class PipedEcu:
    """標準出力を名前付きのパイプにした ECU。ふつうのパイプは、閉じた読み口を開き直せない。"""

    def __init__(
        self, bench: Bench, name: str, path: Path, *, reader: bool = True, manual: bool = True
    ) -> None:
        self.manual = manual
        os.mkfifo(path)
        self.path = path
        self.now = 0
        self.door: str | None = None  # 模擬のドアのセンサーが、送り直す行（SWR-007）
        self._text = b""
        self._reader: int | None = None
        self.open()
        writer = os.open(path, os.O_WRONLY)
        if not reader:
            self.close()
        self.process = subprocess.Popen(
            [str(BUILD / name), *(["--manual"] if manual else [])],
            stdin=subprocess.PIPE,
            stdout=writer,
            stderr=subprocess.DEVNULL,
            env=bench.env(name),
        )
        os.close(writer)
        self._ending = threading.Event()
        self._sensor = threading.Thread(target=self._repeat_door, daemon=True)
        if not manual:
            self._sensor.start()

    def _repeat_door(self) -> None:
        """本当の時計のときの、ドアのセンサー。終わりの合図まで、同じ値を送り続ける。"""
        while not self._ending.wait(SENSOR_PERIOD_S):
            if self.door is not None:
                self.send(self.door)

    def stop_sensor(self) -> None:
        self._ending.set()
        if not self.manual:
            self._sensor.join()

    def open(self) -> None:
        self._reader = os.open(self.path, os.O_RDONLY | os.O_NONBLOCK)

    def close(self) -> None:
        if self._reader is not None:
            os.close(self._reader)
            self._reader = None

    def resize(self, size: int) -> None:
        """パイプの大きさを変える。中身は読まない。"""
        assert self._reader is not None
        fcntl.fcntl(self._reader, fcntl.F_SETPIPE_SZ, size)

    def stall(self) -> None:
        """読み手は開いたまま、読まずにパイプをいっぱいにする。"""
        self.resize(SMALL_PIPE)
        for _ in range(FILL_LINES):
            self.send("unknown")

    def unread(self) -> int:
        """ECU が書いて、まだ読んでいない量。"""
        assert self._reader is not None
        size = array.array("i", [0])
        fcntl.ioctl(self._reader, termios.FIONREAD, size)
        return size[0]

    def drain(self) -> list[str]:
        """今までに書かれた行を全部読む。行の途中で終わっていたら、落とす。"""
        assert self._reader is not None
        while self.unread() > 0:
            self._text += os.read(self._reader, LARGE_PIPE)
        *lines, rest = self._text.decode().split("\n")
        self._text = b""
        assert rest == ""
        return lines

    def send(self, line: str) -> None:
        assert self.process.stdin is not None
        os.write(self.process.stdin.fileno(), line.encode() + b"\n")

    def wait_for(self, prefix: str) -> str:
        """prefix で始まる行が来るまで読む。"""
        assert self._reader is not None
        deadline = time.monotonic() + TIMEOUT
        while time.monotonic() < deadline:
            while b"\n" in self._text:
                line, self._text = self._text.split(b"\n", 1)
                if line.startswith(prefix.encode()):
                    return line.decode()
            try:
                self._text += os.read(self._reader, 65536)
            except BlockingIOError:
                time.sleep(0.01)
        raise TimeoutError(f"「{prefix}」が来なかった。終了コード {self.process.poll()}")

    def _wait_until_read(self) -> None:
        """送った行を ECU が全部読むまで待つ。途中で終わったら、落とす。"""
        assert self.process.stdin is not None
        left = array.array("i", [1])
        deadline = time.monotonic() + TIMEOUT
        while left[0] > 0:
            fcntl.ioctl(self.process.stdin.fileno(), termios.FIONREAD, left)
            assert self.process.poll() is None, f"ECU が {self.process.returncode} で終わった"
            assert time.monotonic() < deadline, "ECU が入力を読まない"
            time.sleep(0.001)

    def tick(self, count: int = 1) -> None:
        """時計を進め、終わるまで待つ。本当の時計では、時間がたつのを待つだけ。"""
        if self.manual:
            self._in_steps(count, self._advance_once if self._reader is None else self._tick_once)
        else:
            time.sleep(REAL_TICK_S * count)

    def advance(self, count: int) -> None:
        """出力を読まずに時計を進める。done の行は見ない。"""
        self._in_steps(count, self._advance_once)

    def _in_steps(self, count: int, run: Callable[[int], None]) -> None:
        """ドアのセンサーがあれば、途中でもドアの値を送り直しながら進める。"""
        left = count
        while left > 0:
            step = left if self.door is None else min(left, SENSOR_PERIOD_TICKS)
            if self.door is not None:
                self.send(self.door)
            run(step)
            left -= step

    def _tick_once(self, count: int) -> None:
        self.send(f"tick {count}")
        self.now += count
        self.wait_for(f"done {self.now}")

    def _advance_once(self, count: int) -> None:
        """ECU は、行を片付けてから次を読む。続けて送った「tick 0」が読まれたら、前の行は終わっている。"""
        self.send(f"tick {count}")
        self.now += count
        for _ in range(2):
            self._wait_until_read()
            self.send("tick 0")
        self._wait_until_read()

    def end(self) -> int:
        self.stop_sensor()
        self.send("quit")
        return self.process.wait(timeout=TIMEOUT)


Start = Callable[..., PipedEcu]


@pytest.fixture
def start(bench: Bench, tmp_path: Path) -> Iterator[Start]:
    ecus: list[PipedEcu] = []

    def make(name: str, *, reader: bool = True, manual: bool = True) -> PipedEcu:
        path = tmp_path / f"output_{len(ecus)}"
        ecus.append(PipedEcu(bench, name, path, reader=reader, manual=manual))
        return ecus[-1]

    yield make
    for ecu in ecus:
        ecu.stop_sensor()
        ecu.process.kill()
        ecu.process.communicate()
        ecu.close()


def unlocked_door(bench: Bench, start: Start) -> tuple[PipedEcu, int]:
    """解錠した ecu_b と、解錠した周期。"""
    door = start("ecu_b")
    door.door = "set door_state 0"
    door.tick()
    bench.unlock(door)  # type: ignore[arg-type]  # 使うのは tick だけ
    return door, door.now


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
    door.wait_for("io lock_command 0")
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
    door.resize(LARGE_PIPE)  # 読まずに、書ける場所だけを作る
    before = door.unread()
    while door.unread() == before and time.monotonic() < begin + 15:
        time.sleep(0.01)
    assert time.monotonic() - begin == pytest.approx(10.0, abs=0.3)
    time.sleep(begin + 15 - time.monotonic())
    assert door.drain()[-1] == f"io lock_command 0 {unlocked + RELOCK_TICKS}"
    assert door.end() == 0
