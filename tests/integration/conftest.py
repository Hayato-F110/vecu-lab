"""結合テストの土台：仮想 CAN を作り、2つの ECU を別のプロセスで動かす。

暗号は Python の cryptography（中身は OpenSSL）で作り、ECU 側（wolfSSL）と別の実装で突き合わせる。
設定の値（CAN ID など）は、正本の YAML から読む。
"""

import os
import queue
import secrets
import signal
import struct
import subprocess
import threading
from collections.abc import Iterator
from pathlib import Path
from typing import Any

import can
import pytest
import yaml
from cryptography.hazmat.primitives.ciphers.aead import AESGCM

ROOT = Path(__file__).resolve().parents[2]
BUILD = Path(os.environ.get("VECU_BUILD_DIR", ROOT / "build/cmake"))
SYSTEM = yaml.safe_load((ROOT / "config/system.yaml").read_text(encoding="utf-8"))
UNLOCK_CMD = next(m for m in SYSTEM["messages"] if m["name"] == "UnlockCmd")
KEY_ID = next(k["id"] for k in SYSTEM["keys"] if k["name"] == UNLOCK_CMD["key"])
UNLOCK_PAYLOAD = bytes([1]) + bytes(7)


def protect(
    key: bytes,
    counter: int,
    payload: bytes = UNLOCK_PAYLOAD,
    *,
    can_id: int | None = None,
    data_id: int | None = None,
) -> bytes:
    """docs/standard/02-requirements.md「フレームの形」から書いた、送り手の独立した実装。"""
    can_id = UNLOCK_CMD["can_id"] if can_id is None else can_id
    data_id = UNLOCK_CMD["data_id"] if data_id is None else data_id
    nonce = struct.pack(">HHQ", data_id, 0, counter)
    aad = struct.pack(">IH", can_id, data_id)
    return struct.pack(">Q", counter) + AESGCM(key).encrypt(nonce, payload, aad)


def unprotect(key: bytes, frame: bytes) -> tuple[int, bytes]:
    counter = struct.unpack(">Q", frame[:8])[0]
    nonce = struct.pack(">HHQ", UNLOCK_CMD["data_id"], 0, counter)
    aad = struct.pack(">IH", UNLOCK_CMD["can_id"], UNLOCK_CMD["data_id"])
    return counter, AESGCM(key).decrypt(nonce, frame[8:], aad)


class Ecu:
    """1つの仮想 ECU のプロセス。manual なら、tick を進めた分だけ時間が進む。"""

    def __init__(self, name: str, env: dict[str, str], *, manual: bool = True) -> None:
        self.name = name
        self.io: dict[str, int] = {}
        self.events: list[str] = []
        self._lines: queue.Queue[str | None] = queue.Queue()
        self.process = subprocess.Popen(
            [str(BUILD / name), *(["--manual"] if manual else [])],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
            env=env,
        )
        threading.Thread(target=self._read, daemon=True).start()
        self.wait_for("ready")

    def _read(self) -> None:
        assert self.process.stdout is not None
        for line in self.process.stdout:
            self._lines.put(line.strip())
        self._lines.put(None)

    def wait_for(self, prefix: str, timeout: float = 20.0) -> str:
        """prefix で始まる行が来るまで読む。途中の io・event の行は覚える。"""
        while True:
            line = self._lines.get(timeout=timeout)
            if line is None:
                stderr = self.process.stderr.read() if self.process.stderr else ""
                raise RuntimeError(f"{self.name} が終わった：{stderr}")
            words = line.split()
            if words[0] == "io":
                self.io[words[1]] = int(words[2])
            elif words[0] == "event":
                self.events.append(words[1])
            if line.startswith(prefix):
                return line

    def send(self, line: str) -> None:
        assert self.process.stdin is not None
        self.process.stdin.write(line + "\n")
        self.process.stdin.flush()

    def tick(self, count: int = 1) -> None:
        self.send(f"tick {count}")
        self.wait_for("done")

    def kill(self) -> None:
        """電源を急に切るのと同じ（後片付けをさせない）。"""
        self.process.kill()
        self.process.wait()

    def stop(self) -> None:
        """正常に終わらせる。メモリーの解放もれの検査と、通った行の記録は、正常な終わりでだけ動く。"""
        if self.process.poll() is None:
            self.send("quit")
            try:
                self.process.wait(timeout=20)
            except subprocess.TimeoutExpired:
                self.kill()
                raise


class Bench:
    """試験台：CAN のバス1本、鍵、不揮発メモリーの置き場所、攻撃者の口。"""

    def __init__(self, channel: str, work: Path) -> None:
        self.channel = channel
        self.key = secrets.token_bytes(16)
        self.keys = work / "keys"
        self.keys.mkdir()
        (self.keys / f"key_{KEY_ID}.bin").write_bytes(self.key)
        self.nvm = {name: work / f"nvm_{name}" for name in ("ecu_a", "ecu_b")}
        for path in self.nvm.values():
            path.mkdir()
        self.bus = can.Bus(interface="socketcan", channel=channel, fd=True)
        self._ecus: list[Ecu] = []

    def start(self, name: str, *, manual: bool = True) -> Ecu:
        env = {
            **os.environ,
            "VECU_KEY_DIR": str(self.keys),
            "VECU_NVM_DIR": str(self.nvm[name]),
            "VECU_CAN_IF": self.channel,
        }
        ecu = Ecu(name, env, manual=manual)
        self._ecus.append(ecu)
        return ecu

    def inject(
        self, data: bytes, *, can_id: int | None = None, fd: bool = True, extended: bool = False
    ) -> None:
        self.bus.send(
            can.Message(
                arbitration_id=UNLOCK_CMD["can_id"] if can_id is None else can_id,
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

    def capture(self) -> bytes:
        message: Any = self.bus.recv(timeout=2)
        assert message is not None, "フレームが流れなかった"
        assert message.arbitration_id == UNLOCK_CMD["can_id"]
        return bytes(message.data)

    def close(self) -> None:
        """全部の ECU を止める。kill で切ったもの以外が異常に終わっていたら、テストを落とす。"""
        failures = []
        for ecu in self._ecus:
            try:
                ecu.stop()
            except (OSError, subprocess.TimeoutExpired) as error:
                failures.append(f"{ecu.name} を止められない：{error}")
            if ecu.process.wait() not in (0, -signal.SIGKILL):
                stderr = ecu.process.stderr.read() if ecu.process.stderr else ""
                failures.append(f"{ecu.name} が {ecu.process.returncode} で終わった：{stderr}")
        self.bus.shutdown()
        assert not failures, "\n".join(failures)


@pytest.fixture
def bench(tmp_path: Path) -> Iterator[Bench]:
    channel = f"vc{secrets.token_hex(4)}"
    ip = ["ip", "link"]
    subprocess.run([*ip, "add", channel, "mtu", "72", "type", "vcan"], check=True)
    subprocess.run([*ip, "set", channel, "up"], check=True)
    bench = Bench(channel, tmp_path)
    yield bench
    try:
        bench.close()
    finally:
        subprocess.run([*ip, "del", channel], check=True)


@pytest.fixture
def door(bench: Bench) -> Ecu:
    """ドアが閉まり、施錠されている ecu_b。"""
    ecu = bench.start("ecu_b")
    ecu.send("set door_state 0")
    ecu.tick()
    assert ecu.io["lock_command"] == 0
    return ecu
