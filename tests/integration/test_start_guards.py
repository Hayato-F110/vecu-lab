"""起動の周りの守り：閉じた標準入力・保存のファイルの種類・入力の行・メモリーの中の鍵。

先に再現した結果は docs/test-plans/DTE-69.md の1章。
"""

import os
import subprocess
import time
from collections.abc import Callable
from pathlib import Path

import pytest
from conftest import BUILD, LOCKED, MESSAGES, SUFFIX, UNLOCKED, Bench, Ecu, press_and_unlock

TICK_LIMIT = 10000


def counter_file(bench: Bench, ecu: str, message: str) -> Path:
    return bench.nvm[ecu] / f"counter_{ecu}_{MESSAGES[message]['data_id']}.bin"


def test_can_frame_is_not_read_as_input(bench: Bench, door: Ecu) -> None:
    """SWR-045：標準入力を閉じて起動しても、CAN のフレームの中身を、入力の行として動かさない。

    閉じたままだと、CAN の口が0番（標準入力の番号）になる。入力が閉じたときと同じに、正常に終わる。
    """
    frame = b"\nset key_input 1\n".ljust(64, b"\n")
    program = str(BUILD / f"ecu_a{SUFFIX}")
    process = subprocess.Popen(["sh", "-c", 'exec "$0" <&-', program], env=bench.env("ecu_a"))
    try:
        end = time.monotonic() + 10
        while process.poll() is None and time.monotonic() < end:
            bench.inject(frame)
            time.sleep(0.05)
        assert "UnlockStart" not in bench.sent()
        assert process.poll() == 0
    finally:
        process.kill()
        process.wait()
    door.tick()
    assert door.io["lock_command"] == LOCKED
    press_and_unlock(bench.start("ecu_a"), door)
    assert door.io["lock_command"] == UNLOCKED


def put_link(path: Path, content: bytes) -> Path:
    """別のファイルを指すリンクを置き、その別のファイルを返す。"""
    target = path.with_name("target")
    target.write_bytes(content)
    path.symlink_to(target)
    return target


@pytest.mark.parametrize("kind", ["link", "pipe", "half"])
def test_leftover_new_file_is_replaced(bench: Bench, door: Ecu, kind: str) -> None:
    """SWR-046：仮のファイル（.new）の名前に何かが残っていても、作り直して保存する。リンクの先は変えない。"""
    bench.start("ecu_a").stop()
    stored = counter_file(bench, "ecu_a", "UnlockStart")
    before = stored.read_bytes()
    new = stored.with_suffix(".new")
    target = None
    if kind == "link":
        target = put_link(new, b"important")
    elif kind == "pipe":
        os.mkfifo(new)
    else:
        new.write_bytes(before[:100])
    ecu_a = bench.start("ecu_a")
    assert not new.is_symlink()
    assert not new.exists()
    assert not stored.is_symlink()
    assert stored.read_bytes() != before
    if target is not None:
        assert target.read_bytes() == b"important"
    press_and_unlock(ecu_a, door)
    assert door.io["lock_command"] == UNLOCKED


def put_full_pipe(path: Path, content: bytes) -> Callable[[], None]:
    """正しい中身を入れた名前付きパイプを置き、片付ける関数を返す。長さだけでは、ふつうのファイルと見分けられない。"""
    os.mkfifo(path)
    reader = os.open(path, os.O_RDONLY | os.O_NONBLOCK)  # 開いている間、中身が残る
    writer = os.open(path, os.O_WRONLY)
    assert os.write(writer, content) == len(content)
    os.close(writer)
    return lambda: os.close(reader)


@pytest.mark.parametrize("kind", ["link", "broken link", "folder", "pipe", "full pipe"])
@pytest.mark.parametrize(("what", "reason"), [("key", "鍵を読めない"), ("counter", "カウンターを読めない")])
def test_odd_stored_file_stops_start(bench: Bench, what: str, reason: str, kind: str) -> None:
    """SWR-046：保存のファイルが、ふつうのファイルでなければ、理由を出してすぐ終わる。

    行き先のないリンクを「ファイルがない＝工場出荷の状態」とみなすと、カウンターが 0 に戻り、再送が通る。
    """
    bench.start("ecu_b").stop()
    path = bench.key_file("ecu_b") if what == "key" else counter_file(bench, "ecu_b", "UnlockCmd")
    content = path.read_bytes()
    path.unlink()
    clean = None
    if kind == "link":
        put_link(path, content)
    elif kind == "broken link":
        path.symlink_to(path.with_name("nothing"))
    elif kind == "folder":
        path.mkdir()
    elif kind == "pipe":
        os.mkfifo(path)
    else:
        clean = put_full_pipe(path, content)
    with pytest.raises(RuntimeError, match=reason):
        bench.start("ecu_b")
    if clean is not None:
        clean()
    if kind == "folder":
        path.rmdir()
    else:
        path.unlink()
    path.write_bytes(content)
    bench.start("ecu_b").tick()


@pytest.mark.parametrize(
    ("line", "event"),
    [("set door_state 0", "IO_INVALID"), ("tick 1", "COMMAND_INVALID"), ("quit", "COMMAND_INVALID")],
)
def test_zero_byte_in_line_is_rejected(bench: Bench, door: Ecu, line: str, event: str) -> None:
    """SWR-015：行の途中に値 0 の文字があれば、その前だけを読んで受け入れることをしない。"""
    now = door.now
    door.send(f"{line}\0junk")
    door.tick()
    assert door.now == now + 1
    assert door.events == [event]
    # 故障は変わったときだけ出るので、一度も起きていなければ行がない
    assert door.io.get("door_fault", 0) == (1 if event == "IO_INVALID" else 0)
    door.send("set door_state 0")
    press_and_unlock(bench.start("ecu_a"), door)
    assert door.io.get("door_fault", 0) == 0
    assert door.io["lock_command"] == UNLOCKED


def test_tick_limit(door: Ecu) -> None:
    """SWR-015：進める回数は、上限ちょうどまで受け入れる。1つ超えた数は test_bad_input.py が見る。"""
    now = door.now
    door.send(f"tick {TICK_LIMIT}")
    assert int(door.wait_for("done", timeout=60).split()[1]) == now + TICK_LIMIT


def can_look_inside(pid: int) -> bool:
    """ほかのプロセスから中をのぞけるか。のぞけないプロセスは、異常終了の記録も作られない（prctl(2)）。"""
    try:
        Path(f"/proc/{pid}/exe").readlink()
    except PermissionError:
        return False
    return True


def test_memory_is_not_dumped(door: Ecu) -> None:
    """SWR-047：動いている ECU は、異常終了の記録（メモリーの写し。鍵が入る）を取らせない。"""
    ordinary = subprocess.Popen(["sleep", "60"])
    try:
        assert can_look_inside(ordinary.pid)
    finally:
        ordinary.kill()
        ordinary.wait()
    assert not can_look_inside(door.process.pid)


@pytest.mark.parametrize(("has_can", "code", "said"), [(True, 0, "ready"), (False, 1, "を開けない")])
def test_keys_are_gone_after_run(bench: Bench, has_can: bool, code: int, said: str) -> None:
    """SWR-047：正常に終わったあとも、鍵を読んでから起動に失敗したあとも、鍵が使えなくなっている。

    keys_after_run.c は、ECU と同じ EcuM_Run を呼び、戻ってから、鍵で暗号化してみる。
    """
    environment = bench.env("ecu_b")
    if not has_can:
        environment["VECU_CAN_IF"] = "nosuch0"
    result = subprocess.run(
        [str(BUILD / "keys_after_run"), "--manual"],
        env=environment,
        input=b"quit\n",
        capture_output=True,
        timeout=20,
        check=False,
    )
    output = (result.stdout + result.stderr).decode()
    assert said in output
    assert "鍵：使えない" in output
    assert "待っている中身：消す" in output
    assert result.returncode == code
