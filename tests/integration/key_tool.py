"""鍵を更新する道具（工場の設備・診断機に当たる）。要求は docs/standard/02-requirements.md の SWR-035。

暗号の決まり：同じ更新専用の鍵で、同じカウンターを2度使わない。2度使うと、2つの新しい鍵の差がバスに漏れる。
そのため、カウンターを保存し終えてからフレームを作る。送り直すときも、新しいカウンターで作り直す。
"""

import os
from collections.abc import Callable
from pathlib import Path

from conftest import KEY_IDS, protect, unprotect
from cryptography.exceptions import InvalidTag

UPDATE = {"ecu_a": "KeyUpdateA", "ecu_b": "KeyUpdateB"}
STATUS = {"ecu_a": "KeyStatusA", "ecu_b": "KeyStatusB"}


def update_payload(new_key: bytes, key_id: int = KEY_IDS["UNLOCK_CMD"], rest: bytes = bytes(7)) -> bytes:
    return bytes([key_id]) + rest + new_key


class KeyTool:
    """update_keys は、ECU の名前 → その ECU の更新専用の鍵。folder に、使ったカウンターを残す。"""

    def __init__(self, folder: Path, update_keys: dict[str, bytes]) -> None:
        self.folder = folder
        self.update_keys = update_keys

    @staticmethod
    def initialize(folder: Path) -> None:
        """道具を初めて使うときに1回だけ呼ぶ。もうあれば、例外で止まる。"""
        for ecu in UPDATE:
            with (folder / f"counter_{ecu}.txt").open("x", encoding="ascii") as file:
                file.write("0")

    def _next_counter(self, ecu: str) -> int:
        path = self.folder / f"counter_{ecu}.txt"
        # ない・壊れているときは、例外で止まる。1 から数え直さない
        counter = int(path.read_text(encoding="ascii")) + 1
        temporary = path.with_suffix(".new")
        with temporary.open("w", encoding="ascii") as file:
            file.write(str(counter))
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
        for _ in range(attempts):
            frame = self.frame(ecu, update_payload(new_key))
            reply = exchange(frame)
            if reply is not None and self.is_proof(ecu, new_key, frame, reply):
                return True
        return False

    @staticmethod
    def is_proof(ecu: str, new_key: bytes, frame: bytes, reply: bytes) -> bool:
        """新しい鍵で復号でき、今送ったフレームのカウンター（先頭の 8 バイト）が入っているか。"""
        try:
            _, payload = unprotect(new_key, reply, STATUS[ecu])
        except InvalidTag:
            return False
        return payload == frame[:8]
