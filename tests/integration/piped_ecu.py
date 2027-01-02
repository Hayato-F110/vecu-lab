"""標準出力を名前付きのパイプにした ECU。読まれない出力・詰まった出力を試すために使う。"""

import array
import fcntl
import os
import subprocess
import termios
import threading
import time
from collections.abc import Callable
from pathlib import Path

from conftest import BUILD, LOCK_LINE, SENSOR_PERIOD_S, SENSOR_PERIOD_TICKS, UNLOCKED, Bench

REAL_TICK_S = 0.03  # 本当の時計のときの1回の待ち。10 ms の周期を、余裕を見て3つ分
TIMEOUT = 20
SMALL_PIPE = 4096
LARGE_PIPE = 65536
FILL_LINES = 300  # 小さくしたパイプの2倍以上の、記録の行を書かせる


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
        # 錠の模擬の、位置のセンサーが送り直す行（SWR-052）。錠は、指示の行を読んだときに動く
        self.lock = f"set lock_state {UNLOCKED}" if name == "ecu_b" else None
        self.quiet = False  # done の行を待たずに時計を進めるか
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
        self._sensor = threading.Thread(target=self._repeat_sensors, daemon=True)
        if not manual:
            self._sensor.start()

    def _sensor_lines(self) -> list[str]:
        return [line for line in (self.door, self.lock) if line is not None]

    def _repeat_sensors(self) -> None:
        """本当の時計のときの、ドアと錠のセンサー。終わりの合図まで、同じ値を送り続ける。"""
        while not self._ending.wait(SENSOR_PERIOD_S):
            for line in self._sensor_lines():
                self.send(line)

    def _read_line(self, line: bytes) -> str:
        """読んだ1行。錠への指示なら、錠を動かす。"""
        found = LOCK_LINE.fullmatch(line + b"\n")
        if found:
            self.lock = f"set lock_state {int(found[1])}"
        return line.decode()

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

    def fill(self) -> None:
        """いっぱいのパイプの、残ったすき間も空の行で埋める。短い行も書けなくする。"""
        writer = os.open(self.path, os.O_WRONLY | os.O_NONBLOCK)
        try:
            for _ in range(SMALL_PIPE):
                os.write(writer, b"\n")
        except BlockingIOError:
            return
        finally:
            os.close(writer)
        raise AssertionError("パイプがいっぱいにならない")

    def settle(self) -> None:
        """送った行が、全部片付くまで待つ。ドアの値の行は、出力に何も書かない。"""
        assert self.door is not None
        for _ in range(2):
            self.send(self.door)
            self._wait_until_read()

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
        *lines, rest = self._text.split(b"\n")
        self._text = b""
        assert rest == b""
        return [self._read_line(line) for line in lines]

    def block(self) -> None:
        """出力を、短い行も書けないほど、いっぱいにする。このあとは done の行を待たない。"""
        self.stall()
        self.settle()
        self.fill()
        self.quiet = True

    def unblock(self) -> list[str]:
        """いっぱいの出力を全部読み、このあと、いっぱいになりにくくする。空の行は、すき間を埋めたもの。"""
        lines = self.drain()
        self.resize(LARGE_PIPE)
        return [line for line in lines if line]

    def watch(self, count: int) -> list[str]:
        """時計を進めながら、書かれた行を読む。錠も動く。"""
        lines = []
        for left in range(count, 0, -SENSOR_PERIOD_TICKS):
            self.advance(min(left, SENSOR_PERIOD_TICKS))
            lines += self.drain()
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
                text = self._read_line(line)
                if text.startswith(prefix):
                    return text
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
            self._in_steps(
                count, self._advance_once if self._reader is None or self.quiet else self._tick_once
            )
        else:
            time.sleep(REAL_TICK_S * count)

    def advance(self, count: int) -> None:
        """出力を読まずに時計を進める。done の行は見ない。"""
        self._in_steps(count, self._advance_once)

    def _in_steps(self, count: int, run: Callable[[int], None]) -> None:
        """センサーがあれば、途中でも値を送り直しながら進める。"""
        left = count
        while left > 0:
            sensors = self._sensor_lines()
            step = min(left, SENSOR_PERIOD_TICKS) if sensors else left
            for line in sensors:
                self.send(line)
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


def unlocked_door(bench: Bench, start: Start) -> tuple[PipedEcu, int]:
    """解錠した ecu_b と、解錠した周期。"""
    door = start("ecu_b")
    door.door = "set door_state 0"
    door.tick()
    bench.unlock(door)  # type: ignore[arg-type]  # 使うのは tick だけ
    return door, door.now


def lock_lines(lines: list[str]) -> list[str]:
    return [line for line in lines if line.startswith("io lock_command")]
