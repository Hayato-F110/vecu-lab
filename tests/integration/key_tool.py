"""鍵を更新する道具（工場の設備・診断機に当たる）。要求は docs/standard/02-requirements.md の SWR-035。

暗号の決まり：同じ更新専用の鍵で、同じカウンターを2度使わない。2度使うと、2つの新しい鍵の差がバスに漏れる。
そのため、カウンターを保存し終えてからフレームを作る。送り直すときも、新しいカウンターで作り直す。

使う人の入口は update_both。両方の ECU が替わった証拠が届くまで、「終わっていない」とファイルに残す。
届かなかった更新を攻撃者が止めていると、次の更新が成功するまで、あとで流されて通りうるため。
"""

import os
import sys
from collections.abc import Callable
from pathlib import Path

from conftest import KEY_IDS, Bench, Ecu, protect, unprotect
from cryptography.exceptions import InvalidTag

UPDATE = {"ecu_a": "KeyUpdateA", "ecu_b": "KeyUpdateB"}
STATUS = {"ecu_a": "KeyStatusA", "ecu_b": "KeyStatusB"}
STATUS_FRAME_LENGTH = 32
# 更新が終わったかの記録。鍵の値も、鍵から計算した値も書かない
FINISHED, UNFINISHED = "finished\n", "unfinished\n"


def counter_text(counter: int) -> str:
    """値と、符号を反対にした値。数字のまま壊れたことに気づくため。"""
    return f"{counter} {-counter}"


def save(path: Path, text: str) -> None:
    """別の名前に書き、記憶装置まで書き終えてから置き換える。途中で止まっても、前の中身が残る。"""
    temporary = path.with_suffix(".new")
    with temporary.open("w", encoding="ascii") as file:
        file.write(text)
        file.flush()
        os.fsync(file.fileno())
    temporary.replace(path)
    folder = os.open(path.parent, os.O_RDONLY)
    try:
        os.fsync(folder)
    finally:
        os.close(folder)


def update_payload(new_key: bytes, key_id: int = KEY_IDS["UNLOCK_CMD"], rest: bytes = bytes(7)) -> bytes:
    return bytes([key_id]) + rest + new_key


class KeyTool:
    """update_keys は、ECU の名前 → その ECU の更新専用の鍵。

    folder に、使ったカウンターと、更新が終わったかを残す。
    speed_key は、送らないように見分けるためだけに持つ。終わっていない更新があれば、作ったときに知らせる。
    """

    def __init__(self, folder: Path, update_keys: dict[str, bytes], speed_key: bytes) -> None:
        self.folder = folder
        self.update_keys = update_keys
        self.speed_key = speed_key
        self._warn()

    @staticmethod
    def initialize(folder: Path) -> None:
        """道具を初めて使うときに1回だけ呼ぶ。1つでもあれば、何も作らずに例外で止まる。"""
        texts = {folder / f"counter_{ecu}.txt": counter_text(0) for ecu in UPDATE}
        texts |= {folder / f"update_{ecu}.txt": FINISHED for ecu in UPDATE}
        # 先に全部を見る。順に作ると、片方だけなくなったときに、なくした方を 0 に戻してしまう
        if any(path.exists() for path in texts):
            raise FileExistsError("道具のカウンターか記録が、もうある")
        for path, text in texts.items():
            with path.open("x", encoding="ascii") as file:
                file.write(text)

    def _record(self, ecu: str, text: str) -> None:
        save(self.folder / f"update_{ecu}.txt", text)

    def unfinished(self) -> list[str]:
        """更新が終わっていない ECU。記録が1つでもない・壊れているときは、両方とみなす。"""
        texts = {}
        for ecu in UPDATE:
            path = self.folder / f"update_{ecu}.txt"
            texts[ecu] = path.read_bytes().decode("ascii", "replace") if path.is_file() else ""
        if not set(texts.values()) <= {FINISHED, UNFINISHED}:
            return list(UPDATE)
        return [ecu for ecu, text in texts.items() if text == UNFINISHED]

    def _warn(self) -> None:
        names = self.unfinished()
        if names:
            print(
                f"鍵の更新が終わっていない：{'・'.join(names)}。止めておいたフレームが、あとで通りうる。"
                "新しい鍵で、両方の ECU の更新をやり直すこと",
                file=sys.stderr,
            )

    def mark_replaced(self) -> None:
        """整備で、更新専用の鍵を含む全部の鍵を書き直したあとに呼ぶ。

        止めておいたフレームは前の鍵のものなので、もう通らない。カウンターは変えず、続きから数える。
        """
        for ecu in UPDATE:
            self._record(ecu, FINISHED)

    def _used_counter(self, ecu: str) -> int:
        """最後に使ったカウンター。ない・壊れているときは、例外で止まる。1 から数え直さない。"""
        text = (self.folder / f"counter_{ecu}.txt").read_text(encoding="ascii")
        used = int(text.split()[0])
        if text != counter_text(used):
            raise ValueError("道具のカウンターが壊れている")
        return used

    def _next_counter(self, ecu: str) -> int:
        counter = self._used_counter(ecu) + 1
        save(self.folder / f"counter_{ecu}.txt", counter_text(counter))
        return counter

    def frame(self, ecu: str, payload: bytes) -> bytes:
        """KeyUpdate のフレームを1つ作る。カウンターを保存できなければ、例外で止まり、何も作らない。"""
        return protect(self.update_keys[ecu], self._next_counter(ecu), payload, message=UPDATE[ecu])

    def _refuse_other_keys(self, new_key: bytes) -> None:
        if new_key in (self.speed_key, *self.update_keys.values()):
            # ECU も断るが、相手の ECU の更新専用の鍵は、道具にしか見分けられない
            raise ValueError("ほかの用途の鍵と同じ値は、解錠用の鍵にできない")

    def _refuse_missing_keys(self) -> None:
        missing = [ecu for ecu in UPDATE if ecu not in self.update_keys]
        if missing:
            # 記録したあとで気づくと、終わらせようのない「終わっていない」が残る
            raise ValueError(
                f"{'・'.join(missing)} の更新専用の鍵がない。代わりの ECU を付けてから替えること"
            )

    def update_both(self, new_key: bytes, send: Callable[[str, bytes], bytes | None]) -> bool:
        """両方の ECU を、同じ新しい鍵に替える。両方の証拠が届いたときだけ、真を返す。

        send は、ECU の名前とフレームを受け取り、送って、返事を返す。
        やり直すときは、前に替わった ECU も飛ばさない。飛ばすと、2つの ECU の鍵が食い違う。
        """
        self._refuse_missing_keys()
        self._refuse_other_keys(new_key)
        # 1台目の鍵を替えたあとで気づくと、2つの ECU の鍵が食い違い、解錠できなくなる
        for ecu in UPDATE:
            self._used_counter(ecu)
        # 送ったあとに書くと、その間に道具が止まったとき、終わっていないことが残らない
        for ecu in UPDATE:
            self._record(ecu, UNFINISHED)
        try:
            for ecu in UPDATE:
                if self.update(ecu, new_key, lambda frame, name=ecu: send(name, frame)):
                    self._record(ecu, FINISHED)
        finally:
            self._warn()
        return not self.unfinished()

    def update(
        self,
        ecu: str,
        new_key: bytes,
        exchange: Callable[[bytes], bytes | None],
        attempts: int = 3,
    ) -> bool:
        """1台だけを替える部品。終わったかを記録しないので、使う人は呼ばず、update_both を使う。

        替わった証拠（KeyStatus）が来るまで、同じ新しい鍵で送り直す。exchange は、送って、返事を返す。
        """
        self._refuse_other_keys(new_key)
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
