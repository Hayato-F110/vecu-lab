"""整備の道具：CAN からは鍵を替えられなくなったときに、止めた ECU の鍵を直接書き直す。

実車の「電源を切り、CAN とは別の整備用の端子から書く」に当たる。
手順の説明は docs/standard/06-safety-and-security.md。

順番の決まり：鍵が先、カウンターが後。逆だと、途中で止まったときに「前の鍵のままカウンターが 0」になり、
録っておいた昔のフレームが通る。
"""

import secrets
from collections.abc import Iterator
from pathlib import Path

from conftest import MESSAGES, UPDATE_KEY_NAMES, Bench, key_record

RENEWED = {"UNLOCK_CMD", "SPEED"}


def _write(path: Path, content: bytes) -> None:
    """途中で止まっても、前の中身か新しい中身のどちらかになるように書く。"""
    temporary = path.with_suffix(".new")
    temporary.write_bytes(content)
    temporary.replace(path)


def renew_keys(bench: Bench, new_ecu: str | None = None) -> Iterator[str]:
    """両方の ECU を止めてから使う。1つ書くたびに、書いたファイルの名前を返す（途中で止める試験のため）。

    new_ecu は、新品に取り替えた ECU。更新専用の鍵も新しくする。最後まで進めると、試験台の鍵も新しい値になる。
    """
    unlock_key, speed_key, update_key = (secrets.token_bytes(16) for _ in range(3))
    for name in UPDATE_KEY_NAMES:
        values = {"UNLOCK_CMD": unlock_key, "SPEED": speed_key}
        if name == new_ecu:
            values[UPDATE_KEY_NAMES[name]] = update_key
        for key_name, value in values.items():
            path = bench.key_file(name, key_name)
            _write(path, key_record(value))
            yield path.name
    for name in UPDATE_KEY_NAMES:
        renewed = RENEWED | ({UPDATE_KEY_NAMES[name]} if name == new_ecu else set())
        for message in MESSAGES.values():
            path = bench.nvm[name] / f"counter_{name}_{message['data_id']}.bin"
            if message["key"] in renewed and path.exists():
                path.unlink()
                yield path.name
    bench.key, bench.speed_key = unlock_key, speed_key
    if new_ecu is not None:
        bench.update_keys[new_ecu] = update_key
