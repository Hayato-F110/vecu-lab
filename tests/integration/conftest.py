"""結合テストの土台：仮想 CAN を作り、2つの ECU を別のプロセスで動かす。

暗号は Python の cryptography（中身は OpenSSL）で作り、ECU 側（wolfSSL）と別の実装で突き合わせる。
設定の値（CAN ID など）は、正本の YAML から読む。
"""

import os
import queue
import re
import secrets
import signal
import struct
import subprocess
import tempfile
import threading
import time
from collections import Counter
from collections.abc import Callable, Iterator
from pathlib import Path
from typing import TYPE_CHECKING, Any

import can
import pytest
import yaml
from cryptography.hazmat.primitives.ciphers.aead import AESGCM

if TYPE_CHECKING:
    from key_tool import KeyTool
    from piped_ecu import Start

ROOT = Path(__file__).resolve().parents[2]
BUILD = Path(os.environ.get("VECU_BUILD_DIR", ROOT / "build/cmake"))
SUFFIX = os.environ.get("VECU_ECU_SUFFIX", "")  # 測る専用の ECU（ecu_a_timing）を動かすとき
SYSTEM = yaml.safe_load((ROOT / "config/system.yaml").read_text(encoding="utf-8"))
MESSAGES = {m["name"]: m for m in SYSTEM["messages"]}
NAMES = {m["can_id"]: name for name, m in MESSAGES.items()}
UNLOCK_CMD = MESSAGES["UnlockCmd"]
KEY_IDS = {k["name"]: k["id"] for k in SYSTEM["keys"]}
# ECU の名前 → その ECU の更新専用の鍵の名前
UPDATE_KEY_NAMES = {"ecu_a": "KEY_UPDATE_A", "ecu_b": "KEY_UPDATE_B"}
UNLOCK_PAYLOAD = bytes([1]) + bytes(7)
START_PAYLOAD = bytes(8)
# 車速の3つ。ecu_a が 200 ms ごとに送り続けるので、解錠のテストでは分けて数える
SPEED_MESSAGES = {"VehicleSpeed", "SpeedStart", "SpeedChallenge"}
SPEED_PERIOD_TICKS = 20
# 模擬のセンサー（ドア・車速）が、同じ値でも送り直す間隔（SWR-007・SWR-040）
SENSOR_PERIOD_TICKS = 5
RELOCK_TICKS = 1000  # SWR-003 の10秒
SENSOR_PERIOD_S = 0.05
# 送り直す入力の名前 → 送り直してよい値。読めない値は送り直さない。直前の値で「分からない」を上書きしないため
SENSORS = {"door_state": range(3), "lock_state": range(3), "vehicle_speed": [*range(251), 254]}
LOCKED, UNLOCKED = 0, 1  # 錠の状態（lock_command と lock_state の値）
LOCK_LINE = re.compile(rb"io lock_command ([01]) \d+\n")
CAN_FD_LENGTHS = [0, 8, 24, 48, 64]  # 長さの誤りを試すときに使う、CAN FD で送れる長さの一部

SLOW_FSYNC = Path(__file__).with_name("slow_fsync.c")
SlowSave = Callable[[int], None]


def protect(
    key: bytes,
    counter: int,
    payload: bytes = UNLOCK_PAYLOAD,
    *,
    message: str = "UnlockCmd",
    challenge: bytes = b"",
    can_id: int | None = None,
    data_id: int | None = None,
) -> bytes:
    """docs/standard/02-requirements.md「フレームの形」から書いた、送り手の独立した実装。

    challenge（問い）は、UnlockCmd と VehicleSpeed だけで使う。フレームには入れず、認証の計算にだけ含める。
    """
    can_id = MESSAGES[message]["can_id"] if can_id is None else can_id
    data_id = MESSAGES[message]["data_id"] if data_id is None else data_id
    nonce = struct.pack(">HHQ", data_id, 0, counter)
    aad = struct.pack(">IH", can_id, data_id) + challenge
    return struct.pack(">Q", counter) + AESGCM(key).encrypt(nonce, payload, aad)


def unprotect(key: bytes, frame: bytes, message: str, challenge: bytes = b"") -> tuple[int, bytes]:
    counter = struct.unpack(">Q", frame[:8])[0]
    nonce = struct.pack(">HHQ", MESSAGES[message]["data_id"], 0, counter)
    aad = struct.pack(">IH", MESSAGES[message]["can_id"], MESSAGES[message]["data_id"]) + challenge
    return counter, AESGCM(key).decrypt(nonce, frame[8:], aad)


def key_record(key: bytes) -> bytes:
    """鍵のファイルの形：鍵 16 バイトと、全ビットを反転した 16 バイト。"""
    return key + bytes(b ^ 0xFF for b in key)


class Ecu:
    """1つの仮想 ECU のプロセス。manual なら、tick を進めた分だけ時間が進む。"""

    def __init__(self, name: str, env: dict[str, str], bench: "Bench", *, manual: bool = True) -> None:
        self.name = name
        self.bench = bench
        self.now = 0  # 進めた tick の数
        self.io: dict[str, int] = {}
        self.io_log: list[tuple[str, int]] = []
        self.event_log: list[tuple[str, str]] = []  # （出来事、対象）
        self._lines: queue.Queue[str | None] = queue.Queue()
        # 出たものを、読み飛ばさずに全部残す（鍵が出ていないかを、あとで調べるため）
        self._stdout = bytearray()
        self._stderr = bytearray()
        self._repeated: dict[str, str] = {}  # 入力の名前 → センサーが送り直す行
        self._broken: set[str] = set()  # 壊れたセンサーの、入力の名前
        # 錠の模擬。指示を読んだら動き、位置のセンサーが値を送り直す（SWR-052）。初めは解錠
        self.lock_moves = True
        if name == "ecu_b":
            self._repeated["lock_state"] = f"set lock_state {UNLOCKED}"
        self._writing = threading.Lock()
        self._ending = threading.Event()
        self.end_codes = (0, -signal.SIGKILL)  # 試験台を閉じるときに、許す終了コード
        self.process = subprocess.Popen(
            [str(BUILD / f"{name}{SUFFIX}"), *(["--manual"] if manual else [])],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            env=env,
        )
        self._readers = [threading.Thread(target=f, daemon=True) for f in (self._read, self._read_errors)]
        for reader in self._readers:
            reader.start()
        self.wait_for("ready")
        self._sensor = None if manual else threading.Thread(target=self._repeat, daemon=True)
        if self._sensor is not None:
            self._sensor.start()

    @property
    def events(self) -> list[str]:
        """車速のやり取りのほかの出来事。"""
        return [event for event, source in self.event_log if source not in SPEED_MESSAGES]

    def assert_relocked_on_time(self, unlocked: int, relocked: int, skips_before: int) -> None:
        """解錠の周期から、10秒ちょうどで施錠した。skips_before は、解錠の時の CYCLES_SKIPPED の数。

        PC が混んで ECU が 100 ms 以上止まると、止まった分は10秒に数えない（SWR-049）。早くなることはない。
        """
        if self.events.count("CYCLES_SKIPPED") == skips_before:
            assert relocked - unlocked == RELOCK_TICKS
        else:
            assert relocked - unlocked >= RELOCK_TICKS

    @property
    def speed_events(self) -> list[str]:
        """車速のやり取りの出来事。"""
        return [event for event, source in self.event_log if source in SPEED_MESSAGES]

    @property
    def locks(self) -> list[int]:
        """錠への指示の全部。起動のときは動かさないので（SWR-002）、初めは空。"""
        return [value for name, value in self.io_log if name == "lock_command"]

    @property
    def denials(self) -> list[int]:
        """解錠の要求を断った理由。1回断るごとに1つ。"""
        return [value for name, value in self.io_log if name == "unlock_denied"]

    def _read(self) -> None:
        assert self.process.stdout is not None
        for line in self.process.stdout:
            self._stdout += line
            self._move_lock(line)
            self._lines.put(line.decode("utf-8", "backslashreplace").strip())
        self._lines.put(None)

    def _move_lock(self, line: bytes) -> None:
        """錠への指示なら、錠を動かす。壊れた錠・壊れたセンサーなら、送り直す値を変えない。"""
        found = LOCK_LINE.fullmatch(line)
        with self._writing:
            if found and self.lock_moves and "lock_state" in self._repeated:
                self._repeated["lock_state"] = f"set lock_state {int(found[1])}"

    def _read_errors(self) -> None:
        assert self.process.stderr is not None
        for line in self.process.stderr:
            self._stderr += line

    def output(self) -> tuple[bytes, bytes]:
        """終わったあとの、標準出力と標準エラーの全部。"""
        for reader in self._readers:
            reader.join(timeout=20)
            assert not reader.is_alive()
        return bytes(self._stdout), bytes(self._stderr)

    def errors(self) -> str:
        return self.output()[1].decode("utf-8", "backslashreplace")

    def wait_for(self, prefix: str, timeout: float = 20.0) -> str:
        """prefix で始まる行が来るまで読む。途中の io・event の行は覚える。timeout は全体の時間。"""
        end = time.monotonic() + timeout
        while True:
            try:
                line = self._lines.get(timeout=max(0.0, end - time.monotonic()))
            except queue.Empty:
                raise TimeoutError(
                    f"{self.name}：「{prefix}」が {timeout} 秒来なかった。{self.bench.history(self)}"
                ) from None
            if line is None:
                raise RuntimeError(f"{self.name} が終わった：{self.errors()}")
            self._remember(line)
            if line.startswith(prefix):
                return line

    def _remember(self, line: str) -> None:
        words = line.split()
        if words[0] == "io":
            self.io[words[1]] = int(words[2])
            self.io_log.append((words[1], int(words[2])))
        elif words[0] == "event":
            self.event_log.append((words[1], words[2]))

    def history(self) -> str:
        """今までの出来事の件数と、断った理由。まだ読んでいない行も読む。"""
        while not self._lines.empty():
            line = self._lines.get()
            if line is None:
                self._lines.put(None)  # 終わった印は、次に待つ人のために戻す
                break
            self._remember(line)
        counts = Counter(self.event_log).items()
        events = "、".join(f"{event} {source} {n}回" for (event, source), n in counts)
        return f"{self.name} の出来事：{events or 'なし'}／断った理由：{self.denials}"

    def send(self, line: str) -> None:
        """1行を入力に書く。ドアと車速の値なら、センサーがこのあと送り直す値にもなる。"""
        with self._writing:
            words = line.split()
            name = words[1] if len(words) > 1 else ""
            if name in SENSORS and name not in self._broken:
                self._repeated.pop(name, None)
                if re.fullmatch(r"set \w+ \d{1,3}", line) and int(words[2]) in SENSORS[name]:
                    self._repeated[name] = line
            self._write(line)

    def close_door(self) -> int:
        """ドアを閉め、後ろに送った読めない行の記録から、ecu_b が読んだ周期を返す（時刻の基準）。"""
        self.send("set door_state 0")
        self.send("unknown")
        return int(self.wait_for("event COMMAND_INVALID").split()[-1])

    def _write(self, line: str) -> None:
        assert self.process.stdin is not None
        self.process.stdin.write(line.encode() + b"\n")
        self.process.stdin.flush()

    def stop_sensor(self, name: str) -> None:
        """name のセンサーを壊す。このあと send した値は1回だけ届き、送り直さない。"""
        with self._writing:
            self._broken.add(name)
            self._repeated.pop(name, None)

    def repair_sensor(self, name: str) -> None:
        """壊したセンサーを直す。次に send した値から、また送り直す。"""
        with self._writing:
            self._broken.remove(name)

    def _repeat(self) -> None:
        """本当の時計で、センサーの値を送り直す。ECU が終わったら、やめる。"""
        while not self._ending.wait(SENSOR_PERIOD_S):
            with self._writing:
                try:
                    for line in self._repeated.values():
                        self._write(line)
                except (OSError, ValueError):
                    return

    def _end_sensor(self) -> None:
        self._ending.set()
        if self._sensor is not None:
            self._sensor.join()

    def tick(self, count: int = 1) -> None:
        """時計を進める。センサーが動いていれば、途中でも値を送り直す。"""
        left = count
        while left > 0:
            step = min(left, SENSOR_PERIOD_TICKS) if self._repeated else left
            for line in self._repeated.values():
                self._write(line)
            self._write(f"tick {step}")
            self.now = int(self.wait_for("done").split()[1])
            left -= step

    def kill(self) -> None:
        """電源を急に切るのと同じ（後片付けをさせない）。"""
        self._end_sensor()
        self.process.kill()
        self.process.wait()

    def stop(self, timeout: float = 20) -> None:
        """正常に終わらせる。メモリーの解放もれの検査と、通った行の記録は、正常な終わりでだけ動く。

        終わらないときは、必ず切ってから、失敗を伝える。
        """
        self._end_sensor()
        if self.process.poll() is None:
            try:
                if self.process.stdin is not None and not self.process.stdin.closed:
                    self.send("quit")
                self.process.wait(timeout=timeout)
            except (OSError, subprocess.TimeoutExpired):
                self.kill()
                raise


class Bench:
    """試験台：CAN のバス1本、鍵、不揮発メモリーの置き場所、攻撃者の口。"""

    def __init__(self, channel: str, work: Path, saves: Path, *, realtime: bool = False) -> None:
        self.channel = channel
        self.realtime = realtime  # テストに realtime の印があるか
        self.key = secrets.token_bytes(16)
        self.speed_key = secrets.token_bytes(16)
        self.keys = work / "keys"
        self.keys.mkdir()
        self.update_keys = {name: secrets.token_bytes(16) for name in UPDATE_KEY_NAMES}
        for name, update_key in self.update_keys.items():
            self.key_file(name).write_bytes(key_record(self.key))
            self.key_file(name, "SPEED").write_bytes(key_record(self.speed_key))
            self.key_file(name, UPDATE_KEY_NAMES[name]).write_bytes(key_record(update_key))
        self.nvm = {name: saves / f"nvm_{name}" for name in ("ecu_a", "ecu_b")}
        for path in self.nvm.values():
            path.mkdir()
        self.bus = can.Bus(interface="socketcan", channel=channel, fd=True)
        self._ecus: list[Ecu] = []
        self.start_counter = 0
        self.speed_counter = 0

    def key_file(self, ecu: str, key_name: str = "UNLOCK_CMD") -> Path:
        return self.keys / f"key_{ecu}_{KEY_IDS[key_name]}.bin"

    def key_for(self, message: str) -> bytes:
        """そのメッセージを守る鍵の、今の値。"""
        update = {key_name: self.update_keys[ecu] for ecu, key_name in UPDATE_KEY_NAMES.items()}
        return {"UNLOCK_CMD": self.key, "SPEED": self.speed_key, **update}[MESSAGES[message]["key"]]

    def env(self, name: str) -> dict[str, str]:
        """ECU を動かすときの環境変数。"""
        return {
            **os.environ,
            "VECU_KEY_DIR": str(self.keys),
            "VECU_NVM_DIR": str(self.nvm[name]),
            "VECU_CAN_IF": self.channel,
        }

    def start(self, name: str, *, manual: bool = True) -> Ecu:
        assert manual or self.realtime, "本当の時計で動かすテストには、@pytest.mark.realtime を付ける"
        ecu = Ecu(name, self.env(name), self, manual=manual)
        self._ecus.append(ecu)
        return ecu

    def history(self, waiting: Ecu) -> str:
        """全部の ECU の記録。待っている相手でないほうが、先にあきらめていることがある。

        waiting は、起動の途中だと、まだ _ecus に入っていない。
        """
        others = [ecu for ecu in self._ecus if ecu is not waiting]
        return "。".join(ecu.history() for ecu in [waiting, *others])

    def inject(
        self, data: bytes, message: str = "UnlockCmd", *, fd: bool = True, extended: bool = False
    ) -> None:
        self.bus.send(
            can.Message(
                arbitration_id=MESSAGES[message]["can_id"],
                data=data,
                is_fd=fd,
                is_extended_id=extended,
            )
        )

    def link(self, *command: str) -> None:
        """バスの口を操作する。試験側の口も切れるので、そのあと reconnect でつなぎ直す。"""
        subprocess.run(["ip", "link", *command], check=True)

    def reconnect(self) -> None:
        self.bus.shutdown()
        self.bus = can.Bus(interface="socketcan", channel=self.channel, fd=True)

    def capture(self, name: str) -> bytes:
        """ECU が送った、次の name のフレーム。ほかのメッセージは読み飛ばす。"""
        while True:
            message: Any = self.bus.recv(timeout=2)
            assert message is not None, f"{name} のフレームが流れなかった"
            if NAMES[message.arbitration_id] == name:
                return bytes(message.data)

    def frames(self, *, speed: bool | None = False) -> list[tuple[str, bytes]]:
        """前に読んだあとに、ECU が送ったフレーム（名前と中身）。全部読んで捨てる。

        speed が真なら車速の3つだけ、偽なら車速のほかだけ、None なら全部を返す。
        """
        frames = []
        message: Any = self.bus.recv(timeout=0.05)
        while message is not None:
            frames.append((NAMES[message.arbitration_id], bytes(message.data)))
            message = self.bus.recv(timeout=0.05)
        return [(name, data) for name, data in frames if speed in (None, name in SPEED_MESSAGES)]

    def sent(self, *, speed: bool = False) -> list[str]:
        """frames と同じで、名前だけを返す。"""
        return [name for name, _ in self.frames(speed=speed)]

    def start_frame(self) -> bytes:
        """正規の開始の合図。呼ぶたびにカウンターが進む。"""
        self.start_counter += 1
        return protect(self.key, self.start_counter, START_PAYLOAD, message="UnlockStart")

    def speed_start_frame(self) -> bytes:
        self.speed_counter += 1
        return protect(self.speed_key, self.speed_counter, START_PAYLOAD, message="SpeedStart")

    def request_speed_challenge(self, door: Ecu) -> bytes:
        """正規の手順で、ecu_b に車速の問いを出させ、その値を返す。"""
        self.sent()
        self.inject(self.speed_start_frame(), "SpeedStart")
        door.tick()
        return unprotect(self.speed_key, self.capture("SpeedChallenge"), "SpeedChallenge")[1]

    def speed_frame(self, challenge: bytes, kmh: int) -> bytes:
        """問いに答える、正規の車速のフレーム。"""
        self.speed_counter += 1
        payload = bytes([kmh]) + bytes(7)
        return protect(
            self.speed_key, self.speed_counter, payload, message="VehicleSpeed", challenge=challenge
        )

    def send_speed(self, door: Ecu, kmh: int = 0) -> bytes:
        """正規の手順で車速を送り、そのフレームを返す。1周期進む。車速が届くのは、次の周期。"""
        frame = self.speed_frame(self.request_speed_challenge(door), kmh)
        self.inject(frame, "VehicleSpeed")
        return frame

    def set_speed(self, ecu: Ecu, kmh: int | str = 0) -> None:
        """ecu に車速を知らせる。次の周期に届く鍵の更新から、この車速で決まる（SWR-036）。

        ecu_a は入力から、ecu_b は CAN から車速を知る。ecu_b には、ecu_a が動いていれば
        ecu_a が送り、いなければ試験が送る（両方が送ると、カウンターが食い違う）。ecu_b は2周期進む。
        """
        ecu_a = next((e for e in self._ecus if e.name == "ecu_a" and e.process.poll() is None), None)
        if ecu.name == "ecu_a":
            ecu.send(f"set vehicle_speed {kmh}")
        elif ecu_a is not None:
            share_speed(ecu_a, ecu, kmh)
        else:
            self.send_speed(ecu, int(kmh))
        ecu.tick()

    def request_challenge(self, door: Ecu, speed: int | None = 0) -> bytes:
        """正規の手順で ecu_b に問いを出させ、その値を返す。先に車速を送る（None なら送らない）。

        車速がないと、どの要求も断られる。攻撃を断ったことにならないので、停車中にしてから攻撃する。
        """
        if speed is not None:
            self.send_speed(door, speed)
        self.sent()
        self.inject(self.start_frame(), "UnlockStart")
        door.tick()
        return unprotect(self.key, self.capture("UnlockChallenge"), "UnlockChallenge")[1]

    def unlock(self, door: Ecu, counter: int = 1000, speed: int | None = 0) -> None:
        """正規の手順で解錠を頼む。speed は、先に送る車速（None なら送らない）。"""
        self.inject(protect(self.key, counter, challenge=self.request_challenge(door, speed)))
        door.tick()

    def close(self) -> None:
        """全部の ECU を止める。kill で切ったもの以外が異常に終わっていたら、テストを落とす。"""
        failures = []
        for ecu in self._ecus:
            try:
                ecu.stop()
            except (OSError, subprocess.TimeoutExpired) as error:
                failures.append(f"{ecu.name} を止められない：{error}")
            if ecu.process.wait() not in ecu.end_codes:
                failures.append(f"{ecu.name} が {ecu.process.returncode} で終わった：{ecu.errors()}")
        self.bus.shutdown()
        assert not failures, "\n".join(failures)


@pytest.fixture
def bench(tmp_path: Path, request: pytest.FixtureRequest) -> Iterator[Bench]:
    channel = f"vc{secrets.token_hex(4)}"
    ip = ["ip", "link"]
    subprocess.run([*ip, "add", channel, "mtu", "72", "type", "vcan"], check=True)
    subprocess.run([*ip, "set", channel, "up"], check=True)
    realtime = request.node.get_closest_marker("realtime") is not None
    # 本当の時計のテストだけ、カウンターの保存先をメモリーの上にする。ディスクが遅いと、保存を待つ間に
    # 問いの期限（200 ms）を過ぎて、正しい ECU でも解錠しない。ほかのテストは、ディスクのまま
    with tempfile.TemporaryDirectory(dir="/dev/shm" if realtime else tmp_path) as saves:  # noqa: S108
        bench = Bench(channel, tmp_path, Path(saves), realtime=realtime)
        yield bench
        try:
            bench.close()
        finally:
            subprocess.run([*ip, "del", channel], check=True)


def door_closed(bench: Bench) -> Ecu:
    """ドアが閉まっている ecu_b を始める。錠への指示は、まだ1つも出ていない（SWR-002）。"""
    ecu = bench.start("ecu_b")
    ecu.send("set door_state 0")
    ecu.tick()
    assert ecu.locks == []
    return ecu


@pytest.fixture
def door(bench: Bench) -> Ecu:
    return door_closed(bench)


@pytest.fixture
def start(bench: Bench, tmp_path: Path) -> Iterator["Start"]:
    """標準出力をパイプにした ECU を始める関数。"""
    from piped_ecu import PipedEcu  # piped_ecu もこのファイルを読むので、先頭では読めない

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


@pytest.fixture
def key(bench: Bench) -> Ecu:
    return bench.start("ecu_a")


@pytest.fixture
def tool(bench: Bench, tmp_path: Path) -> "KeyTool":
    """鍵を更新する道具。"""
    from key_tool import KeyTool  # key_tool もこのファイルを読むので、先頭では読めない

    folder = tmp_path / "tool"
    folder.mkdir()
    KeyTool.initialize(folder)
    return KeyTool(folder, bench.update_keys, bench.speed_key)


@pytest.fixture(scope="session")
def slow_library(tmp_path_factory: pytest.TempPathFactory) -> Path:
    path = tmp_path_factory.mktemp("slow") / "slow_fsync.so"
    subprocess.run(["gcc", "-shared", "-fPIC", "-O2", "-o", str(path), str(SLOW_FSYNC)], check=True)
    return path


@pytest.fixture
def slow_save(bench: Bench, slow_library: Path, tmp_path: Path, monkeypatch: pytest.MonkeyPatch) -> SlowSave:
    """これから始める ECU の fsync を、指定した ms だけ遅くする関数。動いている間も変えられる。"""
    setting = tmp_path / "slow_ms"
    original = bench.env

    def env(name: str) -> dict[str, str]:
        extra = {"LD_PRELOAD": str(slow_library), "SLOW_FSYNC_FILE": str(setting)}
        # ASan は、自分より先に入ったものがあると止まる。ここでは、わざと先に入れている
        return {**original(name), **extra, "ASAN_OPTIONS": "verify_asan_link_order=0"}

    def change(milliseconds: int) -> None:
        temporary = setting.with_suffix(".new")
        temporary.write_text(str(milliseconds))
        temporary.replace(setting)

    monkeypatch.setattr(bench, "env", env)
    change(0)
    return change


def next_period(ecu_a: Ecu) -> None:
    """ecu_a が次に車速を送る周期まで進める。"""
    ecu_a.tick(SPEED_PERIOD_TICKS - ecu_a.now % SPEED_PERIOD_TICKS)


def share_speed(ecu_a: Ecu, door: Ecu, kmh: int | str = 0) -> None:
    """ecu_a が次に車速を送る周期まで進め、2つの ECU のやり取りで ecu_b に届ける。受け取るのは、次の周期。"""
    ecu_a.send(f"set vehicle_speed {kmh}")
    next_period(ecu_a)
    door.tick()
    ecu_a.tick()


def press_and_unlock(ecu_a: Ecu, door: Ecu, kmh: int = 0) -> None:
    """車速を届けてから、キーを1回操作し、開始の合図 → 問い → 要求 → 解錠まで、時間を交互に進める。"""
    share_speed(ecu_a, door, kmh)
    ecu_a.send("set key_input 1")
    ecu_a.tick()
    door.tick()
    ecu_a.tick()
    door.tick()
