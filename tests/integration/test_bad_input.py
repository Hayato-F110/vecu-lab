"""模擬の入力（標準入力）と、起動の設定の誤り。どれも記録し、動きを変えないか、起動しない。

DTE-36 で、どのテストも通っていなかった場面に足した（docs/test-plans/DTE-36.md）。
"""

from pathlib import Path

import pytest
from conftest import Bench, Ecu, press_and_unlock

LOCKED, UNLOCKED = 0, 1


@pytest.mark.parametrize(
    ("line", "event"),
    [
        ("set lock_command 1", "IO_INVALID"),  # 出力の名前。外から書かせない
        ("set no_such_io 1", "IO_UNKNOWN"),
        ("set " + "d" * 32 + " 1", "IO_UNKNOWN"),
        ("unlock", "COMMAND_INVALID"),
        ("tick", "COMMAND_INVALID"),
        ("tick x", "COMMAND_INVALID"),
        ("", "COMMAND_INVALID"),
        ("quit now", "COMMAND_INVALID"),
        ("quit" + " " * 300, "COMMAND_INVALID"),
    ],
)
def test_unknown_line_is_reported_and_ignored(bench: Bench, door: Ecu, line: str, event: str) -> None:
    """知らない名前・命令は、1回記録するだけ。錠は動かず、そのあとの正規の操作で解錠できる。"""
    before = dict(door.io)
    door.send(line)
    door.tick()
    assert door.events == [event]
    assert door.io == before
    press_and_unlock(bench.start("ecu_a"), door)
    assert door.io["lock_command"] == UNLOCKED


def test_missing_can_interface_stops_start(bench: Bench) -> None:
    """CAN の口が開けなければ起動しない。口があれば、同じ設定で起動する。"""
    channel, bench.channel = bench.channel, "nosuch0"
    with pytest.raises(RuntimeError, match="CAN の口 nosuch0 を開けない"):
        bench.start("ecu_b")
    bench.channel = channel
    bench.start("ecu_b").tick()


def test_too_long_nvm_path_stops_start(bench: Bench) -> None:
    """保存先の名前が長すぎるとき、途中で切った別の場所を使わず、起動しない。"""
    folder = bench.nvm["ecu_b"]
    # 同じフォルダを指す、長い書き方。フォルダは本当にあるので、断る理由は長さだけ
    long_path = Path(str(folder) + f"/../{folder.name}" * 60)
    assert long_path.is_dir()
    bench.nvm["ecu_b"] = long_path
    with pytest.raises(RuntimeError, match="カウンターを読めない"):
        bench.start("ecu_b")
    bench.nvm["ecu_b"] = folder
    bench.start("ecu_b").tick()
