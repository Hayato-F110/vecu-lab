"""鍵を更新する道具（工場の設備・診断機に当たる）。要求は docs/standard/02-requirements.md の SWR-035。

暗号の決まり：同じ更新専用の鍵で、同じカウンターを2度使わない。2度使うと、2つの新しい鍵の差がバスに漏れる。
そのため、カウンターを保存し終えてからフレームを作る。送り直すときも、新しいカウンターで作り直す。
"""

import os
from collections.abc import Callable
from pathlib import Path

from conftest import KEY_IDS, Bench, Ecu, protect, unprotect
from cryptography.exceptions import InvalidTag

UPDATE = {"ecu_a": "KeyUpdateA", "ecu_b": "KeyUpdateB"}
STATUS = {"ecu_a": "KeyStatusA", "ecu_b": "KeyStatusB"}
STATUS_FRAME_LENGTH = 32


def counter_text(counter: int) -> str:
    """値と、符号を反対にした値。数字のまま壊れたことに気づくため。"""
    return f"{counter} {-counter}"


def update_payload(new_key: bytes, key_id: int = KEY_IDS["UNLOCK_CMD"], rest: bytes = bytes(7)) -> bytes:
    return bytes([key_id]) + rest + new_key


class KeyTool:
    """update_keys は、ECU の名前 → その ECU の更新専用の鍵。folder に、使ったカウンターを残す。

    speed_key は、送らないように見分けるためだけに持つ。
    """

    def __init__(self, folder: Path, update_keys: dict[str, bytes], speed_key: bytes) -> None:
        self.folder = folder
        self.update_keys = update_keys
        self.speed_key = speed_key

    @staticmethod
    def initialize(folder: Path) -> None:
        """道具を初めて使うときに1回だけ呼ぶ。1つでもあれば、何も作らずに例外で止まる。"""
        paths = [folder / f"counter_{ecu}.txt" for ecu in UPDATE]
        # 先に全部を見る。順に作ると、片方だけなくなったときに、なくした方を 0 に戻してしまう
        if any(path.exists() for path in paths):
            raise FileExistsError("道具のカウンターが、もうある")
        for path in paths:
            with path.open("x", encoding="ascii") as file:
                file.write(counter_text(0))

    def _next_counter(self, ecu: str) -> int:
        path = self.folder / f"counter_{ecu}.txt"
        # ない・壊れているときは、例外で止まる。1 から数え直さない
        text = path.read_text(encoding="ascii")
        used = int(text.split()[0])
        if text != counter_text(used):
            raise ValueError("道具のカウンターが壊れている")
        counter = used + 1
        temporary = path.with_suffix(".new")
        with temporary.open("w", encoding="ascii") as file:
            file.write(counter_text(counter))
            file.flush()
            os.fsync(file.fileno())
        temporary.replace(path)
        folder = os.open(self.folder, os.O_RDONLY)
        try:
            os.fsync(folder)
        finally:
            os.close(folder)
        return counter

    def frame(self, ecu: str, payload: bytes) -> bytes:
        """KeyUpdate のフレームを1つ作る。カウンターを保存できなければ、例外で止まり、何も作らない。"""
        return protect(self.update_keys[ecu], self._next_counter(ecu), payload, message=UPDATE[ecu])

    def update(
        self,
        ecu: str,
        new_key: bytes,
        exchange: Callable[[bytes], bytes | None],
        attempts: int = 3,
    ) -> bool:
        """替わった証拠（KeyStatus）が来るまで、同じ新しい鍵で送り直す。exchange は、送って、返事を返す。"""
        if new_key in (self.speed_key, *self.update_keys.values()):
            # ECU も断るが、相手の ECU の更新専用の鍵は、道具にしか見分けられない
            raise ValueError("ほかの用途の鍵と同じ値は、解錠用の鍵にできない")
        for _ in range(attempts):
            frame = self.frame(ecu, update_payload(new_key))
            reply = exchange(frame)
            if reply is not None and self.is_proof(ecu, new_key, frame, reply):
                return True
        return False

    @staticmethod
    def is_proof(ecu: str, new_key: bytes, frame: bytes, reply: bytes) -> bool:
        """新しい鍵で復号でき、今送ったフレームのカウンター（先頭の 8 バイト）が入っているか。"""
        if len(reply) != STATUS_FRAME_LENGTH:
            return False
        try:
            _, payload = unprotect(new_key, reply, STATUS[ecu])
        except InvalidTag:
            return False
        return payload == frame[:8]


def exchange(bench: Bench, ecu: Ecu, frame: bytes) -> bytes | None:
    """1フレーム送り、1周期進め、返事があれば返す。"""
    bench.frames()
    bench.inject(frame, UPDATE[ecu.name])
    ecu.tick()
    return dict(bench.frames()).get(STATUS[ecu.name])


def update(bench: Bench, tool: KeyTool, ecu: Ecu, new_key: bytes) -> bool:
    """停車中にしてから、1回だけ更新を送る。"""
    bench.set_speed(ecu)
    return tool.update(ecu.name, new_key, lambda frame: exchange(bench, ecu, frame), 1)
