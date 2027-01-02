"""模擬の入力（標準入力）と、起動の設定の誤り。どれも記録し、動きを変えないか、起動しない。

ほかのテストが通らない場面を見る（docs/test-plans/DTE-36.md）。
"""

import secrets
import signal
import subprocess
from pathlib import Path

import pytest
from conftest import LOCKED, SPEED_PERIOD_TICKS, UNLOCKED, Bench, Ecu, press_and_unlock


@pytest.mark.parametrize(
    ("line", "event"),
    [
        ("set lock_command 1", "IO_INVALID"),  # 出力の名前。外から書かせない
        ("set lock_fault 1", "IO_INVALID"),
        ("set no_such_io 1", "IO_UNKNOWN"),
        ("set " + "d" * 32 + " 1", "IO_UNKNOWN"),
        ("unlock", "COMMAND_INVALID"),
        ("tick", "COMMAND_INVALID"),
        ("tick x", "COMMAND_INVALID"),
        ("tick -1", "COMMAND_INVALID"),  # 符号なしに直すと、とても大きい回数になる
        ("tick " + "9" * 30, "COMMAND_INVALID"),  # 型に入らない回数
        ("tick 10001", "COMMAND_INVALID"),  # 上限を1つ超えた回数
        (f"tick {2**64 - 1}", "COMMAND_INVALID"),  # 型には入るが、終わらない回数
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


@pytest.mark.parametrize("name", ["nosuch0", "c" * 16])
def test_missing_can_interface_stops_start(bench: Bench, name: str) -> None:
    """CAN の口が開けない・口の名前が長すぎるときは起動しない。口があれば、同じ設定で起動する。"""
    channel, bench.channel = bench.channel, name
    with pytest.raises(RuntimeError, match=f"CAN の口 {name} を開けない"):
        bench.start("ecu_b")
    bench.channel = channel
    bench.start("ecu_b").tick()


CAN_NAME_LIMIT = 15  # Linux の口の名前の上限（文字の終わりの印を含まない）


def test_too_long_can_name_does_not_open_another_bus(bench: Bench) -> None:
    """長すぎる名前を途中で切ると、本当にある別の口の名前になるとき、その口を開かず、起動しない。"""
    # 同時に流すほかのテストと、口の名前が重ならないようにする
    channel, other = bench.channel, "c" + secrets.token_hex(CAN_NAME_LIMIT // 2)
    assert len(other) == CAN_NAME_LIMIT
    bench.link("add", other, "type", "vcan")
    try:
        bench.link("set", other, "up")
        bench.channel = other + "c"
        with pytest.raises(RuntimeError, match=f"CAN の口 {bench.channel} を開けない"):
            bench.start("ecu_b")
        bench.channel = other  # 断った理由は長さだけ。上限ちょうどの名前なら起動する
        bench.start("ecu_b").tick()
    finally:
        bench.channel = channel
        bench.link("del", other)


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


PATH_LIMIT = 512  # bsw/platform/NvM_File.h の NVM_PATH_LENGTH（文字の終わりの印を含む）


@pytest.mark.parametrize("is_set", [False, True])
def test_unusable_nvm_variable_stops_start(
    bench: Bench, monkeypatch: pytest.MonkeyPatch, is_set: bool
) -> None:
    """保存先の環境変数がない・カウンターの名前だけが入らない長さのとき、場所を推測せず、起動しない。"""
    whole = bench.env("ecu_b")
    broken = {name: value for name, value in whole.items() if name != "VECU_NVM_DIR"}
    if is_set:
        # 短いほうの錠の名前は、ちょうど入る。後ろに重なった「/」は、1つと同じ場所を指す
        broken["VECU_NVM_DIR"] = whole["VECU_NVM_DIR"].ljust(PATH_LIMIT - 1 - len("/lock_ecu_b"), "/")
    with monkeypatch.context() as patch:
        patch.setattr(bench, "env", lambda _: broken)
        with pytest.raises(RuntimeError, match="カウンターを読めない"):
            bench.start("ecu_b")
    bench.start("ecu_b").tick()


@pytest.mark.parametrize("manual", [True, pytest.param(False, marks=pytest.mark.realtime)])
def test_closed_input_stops_ecu(bench: Bench, manual: bool) -> None:
    """入力が閉じたら（つないでいた相手が終わったら）、回り続けずに正常に終わる。"""
    ecu = bench.start("ecu_b", manual=manual)
    assert ecu.process.stdin is not None
    ecu.process.stdin.close()
    assert ecu.process.wait(timeout=20) == 0


def test_bench_kills_ecu_that_does_not_stop(bench: Bench) -> None:
    """試験台の守り：入力が閉じたうえに止まらない ECU も、最後に必ず切る。残ると、ほかの試験を遅くする。"""
    ecu = bench.start("ecu_b")
    assert ecu.process.stdin is not None
    ecu.process.send_signal(signal.SIGSTOP)  # 先に止める。閉じるのが先だと、止める前に正常に終わることがある
    ecu.process.stdin.close()
    with pytest.raises(subprocess.TimeoutExpired):
        ecu.stop(timeout=1)
    assert ecu.process.poll() == -signal.SIGKILL


def test_lines_after_quit_are_not_run(door: Ecu) -> None:
    """終わりの命令のあとの行は、同じかたまりで届いても実行しない。"""
    door.send("quit\nset door_state 1\ntick 5")
    assert door.process.wait(timeout=20) == 0
    assert b"done" not in door.output()[0].split(b"done 1\n", 1)[1]


def test_request_is_not_sent_later_when_can_is_down(bench: Bench, door: Ecu) -> None:
    """CAN が止まっている間のキー操作は、記録して捨てる。戻ったあとに、ひとりでに解錠しない。"""
    ecu_a = bench.start("ecu_a")
    bench.link("set", bench.channel, "down")
    ecu_a.send("set key_input 1")
    ecu_a.tick()
    assert "TX_FAILED" in ecu_a.events
    bench.link("set", bench.channel, "up")
    bench.reconnect()
    for _ in range(2 * SPEED_PERIOD_TICKS):
        ecu_a.tick()
        door.tick()
    assert bench.sent() == []
    assert door.io["lock_command"] == LOCKED
    press_and_unlock(ecu_a, door)
    assert door.io["lock_command"] == UNLOCKED
