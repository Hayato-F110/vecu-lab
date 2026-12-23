"""整備の道具：CAN からは鍵を替えられなくなったときに、止めた ECU の鍵を直接書き直す。

実車の「電源を切り、CAN とは別の整備用の端子から書く」に当たる。
手順の説明は docs/standard/06-safety-and-security.md。

順番の決まり：鍵が先、カウンターが後。逆だと、途中で止まったときに「前の鍵のままカウンターが 0」になり、
録っておいた昔のフレームが通る。
"""

import os
import secrets
from collections.abc import Iterator
from pathlib import Path

from conftest import MESSAGES, UPDATE_KEY_NAMES, Bench, key_record

Keys = dict[str, dict[str, bytes]]  # ECU の名前 → 鍵の名前 → 新しい値


def _sync(path: Path) -> None:
    """記憶装置まで書き終える。しないと、電源が落ちたときに、カウンターだけが消えて、鍵が前のまま残りうる。"""
    descriptor = os.open(path, os.O_RDONLY)
    try:
        os.fsync(descriptor)
    finally:
        os.close(descriptor)


def _write_keys(bench: Bench, keys: Keys) -> Iterator[str]:
    for ecu, values in keys.items():
        for key_name, value in values.items():
            path = bench.key_file(ecu, key_name)
            # 途中で止まっても、前の中身か新しい中身のどちらかになるように書く
            temporary = path.with_suffix(".new")
            temporary.write_bytes(key_record(value))
            _sync(temporary)
            temporary.replace(path)
            _sync(path.parent)
            yield path.name


def _clear_counters(bench: Bench, keys: Keys) -> Iterator[str]:
    """新しくした鍵を使うメッセージのカウンターを消す。"""
    for ecu, values in keys.items():
        for message in MESSAGES.values():
            path = bench.nvm[ecu] / f"counter_{ecu}_{message['data_id']}.bin"
            if message["key"] in values and path.exists():
                path.unlink()
                _sync(path.parent)
                yield path.name


def renew_keys(bench: Bench) -> Iterator[str]:
    """両方の ECU を止めてから使う。1つ書くたびに、書いたファイルの名前を返す（途中で止める試験のため）。

    全部の鍵を新しくする。更新専用の鍵を残すと、録っておいた昔の更新で、漏れた鍵に戻される。
    最後まで進めると、試験台の鍵も新しい値になる。
    """
    shared = {"UNLOCK_CMD": secrets.token_bytes(16), "SPEED": secrets.token_bytes(16)}
    keys = {ecu: {**shared, own: secrets.token_bytes(16)} for ecu, own in UPDATE_KEY_NAMES.items()}
    yield from _write_keys(bench, keys)
    yield from _clear_counters(bench, keys)
    bench.key, bench.speed_key = shared["UNLOCK_CMD"], shared["SPEED"]
    for ecu, own in UPDATE_KEY_NAMES.items():
        bench.update_keys[ecu] = keys[ecu][own]
