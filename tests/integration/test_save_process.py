"""カウンターを保存する、別のプロセス（SWR-013・024・047・048）。テストの一覧：docs/test-plans/DTE-79.md。

「止める」は強制終了（SIGKILL）。残っているかは、終わったあとの残骸（状態 Z）を除いて数える。
"""

import os
import signal
import socket
import subprocess
import time
from pathlib import Path

import pytest
from conftest import (
    BUILD,
    LOCKED,
    MESSAGES,
    SUFFIX,
    UNLOCKED,
    Bench,
    Ecu,
    SlowSave,
    door_closed,
    press_and_unlock,
    protect,
)
from key_tool import UPDATE, update_payload

LOCK_REASON = "保存先の錠を取れない"
START_REASON = "保存の処理を始められない"
STOP_REASON = "保存の処理が終わらない"
FAIL_START = Path(__file__).with_name("fail_start.c")
SETUP_LIMIT_S = 20  # 準備が終わるまで待つ上限。Ecu.wait_for と同じ。正しければ、すぐ終わる
BIGGEST = 64 * 1024 * 1024  # これより大きい領域は、メモリーの検査が取る影の領域


def counter_file(bench: Bench, ecu: str, message: str) -> Path:
    return bench.nvm[ecu] / f"counter_{ecu}_{MESSAGES[message]['data_id']}.bin"


def count_messages(ecu: str) -> int:
    """その ECU が送るか受けるメッセージの数。保存のプロセスは、1つに1つ。"""
    return sum(ecu in (m["sender"], *m["receivers"]) for m in MESSAGES.values())


def stored(path: Path) -> int:
    """壊れていない欄のうち、大きいほうの値。仕様の形から読む。"""
    content = path.read_bytes()
    pairs = [(content[at : at + 8], content[at + 8 : at + 16]) for at in (0, 4096)]
    valid = [value for value, inverted in pairs if bytes(b ^ 0xFF for b in value) == inverted]
    return max(int.from_bytes(value, "little") for value in valid)


def is_running(pid: int) -> bool:
    try:
        return Path(f"/proc/{pid}/stat").read_text().rpartition(")")[2].split()[0] != "Z"
    except (FileNotFoundError, ProcessLookupError):
        return False


def savers(bench: Bench, name: str) -> list[int]:
    """この試験台の ECU の、動いている保存のプロセス。ECU 自身は、中を見せない設定なので、ここに入らない。"""
    mark = f"VECU_NVM_DIR={bench.nvm[name]}".encode()
    program = f"{name}{SUFFIX}".encode()
    found = []
    for folder in Path("/proc").iterdir():
        if folder.name.isdigit():
            try:
                variables = (folder / "environ").read_bytes().split(b"\0")
                command = (folder / "cmdline").read_bytes().split(b"\0")[0]
            except OSError:
                continue
            if mark in variables and command.endswith(program) and is_running(int(folder.name)):
                found.append(int(folder.name))
    return found


def wait_until_gone(pids: list[int], seconds: float) -> None:
    end = time.monotonic() + seconds
    while any(is_running(pid) for pid in pids):
        assert time.monotonic() < end, "保存のプロセスが残っている"
        time.sleep(0.01)


def stop_savers(bench: Bench, name: str) -> None:
    pids = savers(bench, name)
    assert pids
    for pid in pids:
        os.kill(pid, signal.SIGKILL)
    wait_until_gone(pids, 5)


def assert_unlocks(bench: Bench, ecu_a: Ecu, door: Ecu) -> None:
    press_and_unlock(ecu_a, door)
    assert door.io["lock_command"] == UNLOCKED, bench.history(door)


def run_once(environment: dict[str, str]) -> subprocess.CompletedProcess[bytes]:
    """ecu_b を起動し、起動できたらすぐ終わらせる。"""
    return subprocess.run(
        [str(BUILD / f"ecu_b{SUFFIX}"), "--manual"],
        env=environment,
        input=b"quit\n",
        capture_output=True,
        timeout=20,
        check=False,
    )


# ---- 途中で止まる ----


def test_stopped_save_process_refuses_but_relocks(bench: Bench, key: Ecu, door: Ecu) -> None:
    """SWR-013・SYS-002：保存できない要求は断る。再施錠は続ける。起動し直せば戻る。"""
    assert_unlocks(bench, key, door)
    stop_savers(bench, "ecu_b")
    door.tick(999)
    assert door.io["lock_command"] == UNLOCKED
    door.tick()
    assert door.io["lock_command"] == LOCKED
    press_and_unlock(key, door)
    door.tick(2)
    assert door.io["lock_command"] == LOCKED
    assert ("NVM_WRITE_FAILED", "UnlockStart") in door.event_log
    door.stop()
    assert_unlocks(bench, key, door_closed(bench))


def test_stopped_save_process_stops_sending(bench: Bench) -> None:
    """SWR-013：送り手は、保存した分のカウンターしか使わない。使い切ったら送らない。"""
    ecu_a = bench.start("ecu_a")
    ecu_a.send("set vehicle_speed 0")
    ecu_a.tick()
    stop_savers(bench, "ecu_a")
    limit = stored(counter_file(bench, "ecu_a", "SpeedStart"))
    counters: list[int] = []
    last: list[int] = []
    for _ in range(12):  # 1回で 100 個。予約は 1024 個
        ecu_a.tick(100 * 20)
        frames = [data for name, data in bench.frames(speed=True) if name == "SpeedStart"]
        last = [int.from_bytes(data[:8], "big") for data in frames]
        counters += last
    assert counters
    assert len(counters) == len(set(counters))
    assert max(counters) <= limit
    assert not last, "予約した分を使い切ったのに、送り続けている"
    ecu_a.stop()
    assert_unlocks(bench, bench.start("ecu_a"), door_closed(bench))


# ---- 保存のプロセスが持つもの ----


def memory(pid: int) -> bytes:
    """そのプロセスの、書ける領域の中身。"""
    found = bytearray()
    with Path(f"/proc/{pid}/mem").open("rb", buffering=0) as file:
        for line in Path(f"/proc/{pid}/maps").read_text().splitlines():
            addresses, access = line.split()[:2]
            first, last = (int(part, 16) for part in addresses.split("-"))
            if access.startswith("rw") and last - first <= BIGGEST:
                file.seek(first)
                try:
                    found += file.read(last - first)
                except OSError:
                    continue
    return bytes(found)


@pytest.mark.parametrize("name", ["ecu_a", "ecu_b"])
def test_save_process_has_no_keys(bench: Bench, name: str) -> None:
    """SWR-047：保存のプロセスのメモリーに、鍵がない。鍵を読む前に分けるため。"""
    bench.start(name).tick()
    pids = savers(bench, name)
    assert pids
    secrets = [bench.key_for(message) for message in ("UnlockCmd", "VehicleSpeed", UPDATE[name])]
    assert len(set(secrets)) == 3
    for pid in pids:
        content = memory(pid)
        assert str(bench.nvm[name]).encode() in content  # 同じ探し方で、あるはずのものは見つかる
        for secret in secrets:
            assert secret not in content


def open_files(pid: int) -> dict[int, str]:
    """pid が持つ口の、番号と中身。見ている間に閉じた口は、入れない。"""
    found = {}
    for file in Path(f"/proc/{pid}/fd").iterdir():
        try:
            found[int(file.name)] = str(file.readlink())
        except FileNotFoundError:
            continue
    return found


def kinds(files: dict[int, str]) -> tuple[list[str], list[str]]:
    """標準の口（0〜2番）と、ほかの口の種類。パイプなどの後ろに付く番号は除く。"""
    names = {number: name.partition(":[")[0] for number, name in files.items()}
    return [names.pop(number, "") for number in range(3)], sorted(names.values())


def files_after_setup(pids: list[int], expected: tuple[list[str], list[str]]) -> list[dict[int, str]]:
    """持つ口が expected になるまで待つ。ECU は、保存のプロセスの準備を待たずに ready を出すため。

    上限まで待っても違えば、余分な口を持ち続けているとみなして、落とす。
    """
    end = time.monotonic() + SETUP_LIMIT_S
    files = [open_files(pid) for pid in pids]
    while any(kinds(f) != expected for f in files) and time.monotonic() < end:
        time.sleep(0.01)
        files = [open_files(pid) for pid in pids]
    assert [kinds(f) for f in files] == [expected] * len(pids)
    return files


@pytest.mark.parametrize("name", ["ecu_a", "ecu_b"])
def test_save_process_holds_only_its_files(bench: Bench, name: str) -> None:
    """SWR-024：余分な口を持つと、ECU が止まっても、ほかの保存のプロセスに終わりが届かない。"""
    ecu = bench.start(name)
    pids = savers(bench, name)
    assert len(pids) == count_messages(name)
    expected = ["/dev/null", "/dev/null", "pipe"], [str(bench.nvm[name] / f"lock_{name}"), "socket"]
    files = files_after_setup(pids, expected)
    sockets = [file for f in files for file in f.values() if file.startswith("socket:")]
    assert len(set(sockets)) == len(pids)
    ecu.tick()


# ---- 急に止まる ----


@pytest.mark.realtime
def test_save_processes_end_after_kill(bench: Bench, slow_save: SlowSave) -> None:
    """SWR-013・SWR-024：保存の途中で ECU だけが急に止まっても、保存を終えて自分で終わる。"""
    door = bench.start("ecu_b", manual=False)
    pids = savers(bench, "ecu_b")
    slow_save(500)
    bench.inject(bench.start_frame(), "UnlockStart")
    time.sleep(0.2)
    door.kill()
    assert savers(bench, "ecu_b")  # 保存の途中だった
    wait_until_gone(pids, 5)
    assert stored(counter_file(bench, "ecu_b", "UnlockStart")) in (0, 1)
    slow_save(0)
    bench.start("ecu_b", manual=False)


@pytest.mark.realtime
def test_old_save_does_not_overwrite_new_one(
    bench: Bench, slow_save: SlowSave, monkeypatch: pytest.MonkeyPatch
) -> None:
    """SWR-048：急に止まった ECU の、残っていた保存が、起動し直したあとの新しい値を上書きしない。

    上書きすると、次の起動で古い値に戻り、録っておいた鍵の更新のフレームが、もう一度通る。
    """

    def update_frame(counter: int) -> bytes:
        return protect(
            bench.key_for(UPDATE["ecu_b"]), counter, update_payload(bytes(16)), message=UPDATE["ecu_b"]
        )

    slow = bench.env("ecu_b")
    door = bench.start("ecu_b", manual=False)
    slow_save(1000)
    # 停車中と分からないので鍵は替わらないが、認証に通ったカウンターは、両方の欄に保存する
    bench.inject(update_frame(11), UPDATE["ecu_b"])
    time.sleep(0.4)  # 1つ目の欄を書いている間
    door.kill()
    assert savers(bench, "ecu_b")
    fast = {k: v for k, v in slow.items() if k not in ("LD_PRELOAD", "SLOW_FSYNC_FILE")}
    monkeypatch.setattr(bench, "env", lambda _: fast)  # 新しい ECU の保存だけが速い
    door = bench.start("ecu_b", manual=False)
    newer = update_frame(12)
    bench.inject(newer, UPDATE["ecu_b"])
    door.wait_for("event KEY_UPDATE_DENIED")
    time.sleep(2.5)  # 錠がなければ、この間に、残っていた保存が 11 で上書きする
    door.kill()
    door = bench.start("ecu_b", manual=False)
    assert stored(counter_file(bench, "ecu_b", UPDATE["ecu_b"])) == 12
    bench.inject(newer, UPDATE["ecu_b"])
    door.wait_for("event FRESHNESS_FAILED")


# ---- 起動 ----


def old_save(bench: Bench, seconds: float) -> subprocess.Popen[bytes]:
    """前の保存のプロセスの代役：保存先の錠を seconds 秒だけ持つ。"""
    lock = bench.nvm["ecu_b"] / "lock_ecu_b"
    process = subprocess.Popen(
        ["flock", str(lock), "sh", "-c", f"echo locked; exec sleep {seconds}"], stdout=subprocess.PIPE
    )
    assert process.stdout is not None
    assert process.stdout.readline() == b"locked\n"
    return process


@pytest.mark.realtime
@pytest.mark.parametrize(("seconds", "starts"), [(4, True), (7, False)])
def test_start_waits_up_to_five_seconds(bench: Bench, seconds: float, starts: bool) -> None:
    """SWR-048：前の保存が終わるまで、最長5秒待つ。終わらなければ、理由を出して起動しない。"""
    old = old_save(bench, seconds)
    begin = time.monotonic()
    if starts:
        bench.start("ecu_b", manual=False)
        assert 3.5 <= time.monotonic() - begin <= 5
    else:
        with pytest.raises(RuntimeError, match=LOCK_REASON):
            bench.start("ecu_b", manual=False)
        assert 4.9 <= time.monotonic() - begin <= 6.5
    old.wait(timeout=10)
    if not starts:
        bench.start("ecu_b", manual=False)


def test_second_instance_does_not_start(bench: Bench, door: Ecu) -> None:
    """SWR-048：同じ保存先を、同じ名前の ECU が2つ使わない。"""
    with pytest.raises(RuntimeError, match=LOCK_REASON):
        bench.start("ecu_b")
    assert_unlocks(bench, bench.start("ecu_a"), door)
    door.stop()
    bench.start("ecu_b").tick()


def put_socket(path: Path, monkeypatch: pytest.MonkeyPatch) -> None:
    monkeypatch.chdir(path.parent)  # 名前の長さに上限があるので、フォルダの中から作る
    with socket.socket(socket.AF_UNIX) as end:
        end.bind(path.name)
    monkeypatch.undo()


@pytest.mark.parametrize("kind", ["link", "broken link", "pipe", "folder", "socket"])
def test_odd_lock_file_stops_start(bench: Bench, monkeypatch: pytest.MonkeyPatch, kind: str) -> None:
    """SWR-046・SWR-048：錠のファイルが、ふつうのファイルでなければ、待たずに理由を出して終わる。"""
    lock = bench.nvm["ecu_b"] / "lock_ecu_b"
    target = lock.with_name("target")
    if kind == "link":
        target.write_bytes(b"important")
        lock.symlink_to(target)
    elif kind == "broken link":
        lock.symlink_to(target)
    elif kind == "pipe":
        os.mkfifo(lock)
    elif kind == "folder":
        lock.mkdir()
    else:
        put_socket(lock, monkeypatch)
    begin = time.monotonic()
    with pytest.raises(RuntimeError, match=LOCK_REASON):
        bench.start("ecu_b")
    assert time.monotonic() - begin < 3
    assert target.exists() == (kind == "link")  # リンクの先を作らない
    if kind == "folder":
        lock.rmdir()
    else:
        lock.unlink()
    bench.start("ecu_b").tick()


@pytest.fixture(scope="session")
def fail_library(tmp_path_factory: pytest.TempPathFactory) -> Path:
    path = tmp_path_factory.mktemp("fail") / "fail_start.so"
    command = ["gcc", "-D_GNU_SOURCE", "-shared", "-fPIC", "-O2", "-o", str(path), str(FAIL_START)]
    subprocess.run(command, check=True)
    return path


@pytest.mark.parametrize("call", ["fork", "socketpair", "open"])
@pytest.mark.parametrize("at", ["1", "2", "last", "none"])
def test_does_not_start_without_save_process(bench: Bench, fail_library: Path, call: str, at: str) -> None:
    """SWR-024：保存のプロセスを1つでも作れなければ、理由を出して起動しない。作った分も残さない。"""
    environment = {
        **bench.env("ecu_b"),
        "LD_PRELOAD": str(fail_library),
        "FAIL_CALL": call,
        "FAIL_AT": {"last": str(count_messages("ecu_b")), "none": "0"}.get(at, at),
        "ASAN_OPTIONS": "verify_asan_link_order=0",
    }
    result = run_once(environment)
    if at == "none":
        assert result.returncode == 0, result.stderr.decode()
        assert b"ready" in result.stdout
    else:
        assert result.returncode == 1
        assert START_REASON in result.stderr.decode()
        assert b"ready" not in result.stdout
    assert not savers(bench, "ecu_b")
    bench.start("ecu_b").tick()


@pytest.mark.parametrize("cause", ["key", "same key", "counter", "can"])
def test_failed_start_leaves_no_save_process(bench: Bench, cause: str) -> None:
    """SWR-024・SWR-048：残ると、錠が空かず、次の起動が止まる。"""
    environment = bench.env("ecu_b")
    stored_key = bench.key_file("ecu_b")
    before = stored_key.read_bytes()
    counter = counter_file(bench, "ecu_b", "UnlockCmd")
    if cause == "key":
        stored_key.write_bytes(b"\x01")
    elif cause == "same key":
        stored_key.write_bytes(bench.key_file("ecu_b", "SPEED").read_bytes())
    elif cause == "counter":
        counter.write_bytes(b"\x01")
    else:
        environment["VECU_CAN_IF"] = "nosuch0"
    result = run_once(environment)
    reasons = {"key": "鍵を読めない", "same key": "同じ値の鍵", "counter": "カウンターを読めない"}
    assert result.returncode == 1
    assert reasons.get(cause, "を開けない") in result.stderr.decode()
    assert not savers(bench, "ecu_b")
    stored_key.write_bytes(before)
    if cause == "counter":
        counter.unlink()
    bench.start("ecu_b").tick()


# ---- 正常に終わる ----


@pytest.mark.realtime
def test_quit_finishes_saves(bench: Bench, slow_save: SlowSave) -> None:
    """SWR-024：遅い保存の途中で終わらせても、頼んだ保存を終えてから終わる。"""
    door = bench.start("ecu_b", manual=False)
    slow_save(1000)
    bench.inject(bench.start_frame(), "UnlockStart")
    time.sleep(0.2)
    begin = time.monotonic()
    door.stop()
    assert time.monotonic() - begin > 0.4  # 保存の途中だった
    assert not savers(bench, "ecu_b")
    assert stored(counter_file(bench, "ecu_b", "UnlockStart")) == 1


@pytest.mark.realtime
def test_quit_gives_up_on_stuck_save(bench: Bench, slow_save: SlowSave) -> None:
    """SWR-024：保存が終わらなければ、約2秒で諦め、理由と終了コード1で終わる。直れば、また起動して動く。"""
    door = bench.start("ecu_b", manual=False)
    pids = savers(bench, "ecu_b")
    slow_save(8000)
    bench.inject(bench.start_frame(), "UnlockStart")
    time.sleep(0.2)
    door.end_codes = (1,)
    begin = time.monotonic()
    door.stop()
    assert 1.9 <= time.monotonic() - begin <= 4
    assert door.process.returncode == 1
    assert savers(bench, "ecu_b")  # 遅いだけなら終えられるように、強制的には止めない
    wait_until_gone(pids, 15)
    assert STOP_REASON in door.errors()
    assert stored(counter_file(bench, "ecu_b", "UnlockStart")) == 1
    slow_save(0)
    bench.start("ecu_b", manual=False)
