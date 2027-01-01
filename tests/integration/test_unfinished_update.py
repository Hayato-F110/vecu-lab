"""更新の道具が、終わっていない鍵の更新を覚えること（SWR-035）と、止めておいた更新への守り（TS-007）。

テストの一覧：docs/test-plans/DTE-91.md。1 tick は 10 ms。
"""

import os
import secrets
import signal
from collections.abc import Callable
from pathlib import Path

import pytest
from conftest import UNLOCKED, Bench, Ecu, door_closed, press_and_unlock
from key_tool import UPDATE, KeyTool, exchange, update_payload
from maintenance import renew_keys
from test_save_process import counter_file, savers, wait_until_gone

ECUS = ["ecu_a", "ecu_b"]
# 記録の中身は、この2つのどちらか（tests の側で、道具と別に書く）
FINISHED, UNFINISHED = "finished\n", "unfinished\n"
WARNING = "止めておいたフレームが、あとで通りうる"

Send = Callable[[str, bytes], bytes | None]


def records(tool: KeyTool) -> dict[str, str]:
    return {ecu: (tool.folder / f"update_{ecu}.txt").read_text(encoding="ascii") for ecu in ECUS}


def restart(bench: Bench, tool: KeyTool) -> KeyTool:
    """道具を終わらせて、同じフォルダで始め直す。"""
    return KeyTool(tool.folder, bench.update_keys, bench.speed_key)


def sender(bench: Bench, ecus: dict[str, Ecu], lost: tuple[str, ...] = (), held: list | None = None) -> Send:
    """両方の ECU に送る。lost の ECU には届けず、held に残す（攻撃者が止めておく）。"""
    for ecu in ecus.values():
        bench.set_speed(ecu)

    def send(name: str, frame: bytes) -> bytes | None:
        if name in lost:
            if held is not None:
                held.append((name, frame))
            return None
        return exchange(bench, ecus[name], frame)

    return send


def unused(name: str, frame: bytes) -> bytes | None:
    pytest.fail(f"{name} に送ってしまった：{len(frame)} バイト")


def finish(bench: Bench, tool: KeyTool, ecus: dict[str, Ecu]) -> None:
    """正規の手順でやり直し、両方が新しい鍵になって、解錠できる。"""
    new_key = secrets.token_bytes(16)
    assert tool.update_both(new_key, sender(bench, ecus))
    bench.key = new_key
    assert set(records(tool).values()) == {FINISHED}
    press_and_unlock(ecus["ecu_a"], ecus["ecu_b"])
    assert ecus["ecu_b"].io["lock_command"] == UNLOCKED


def assert_refused(bench: Bench, ecu: Ecu, frame: bytes) -> None:
    """停車中に流しても、番号が古いので断る。"""
    bench.set_speed(ecu)
    before = len(ecu.events)
    assert exchange(bench, ecu, frame) is None
    assert ecu.events[before:] == ["FRESHNESS_FAILED"]


@pytest.fixture
def ecus(key: Ecu, door: Ecu) -> dict[str, Ecu]:
    return {"ecu_a": key, "ecu_b": door}


# ---- 終わっていないことを覚える ----


@pytest.mark.parametrize("lost", [("ecu_a",), ("ecu_b",), ("ecu_a", "ecu_b")])
def test_unfinished_update_is_remembered(
    bench: Bench,
    tool: KeyTool,
    ecus: dict[str, Ecu],
    capfd: pytest.CaptureFixture[str],
    lost: tuple[str, ...],
) -> None:
    """届かなかった ECU だけが、失敗のあとも、道具を始め直したあとも、終わっていないと残る。"""
    capfd.readouterr()
    assert not tool.update_both(secrets.token_bytes(16), sender(bench, ecus, lost))
    expected = {ecu: UNFINISHED if ecu in lost else FINISHED for ecu in ECUS}
    assert records(tool) == expected
    first = capfd.readouterr().err
    restarted = restart(bench, tool)
    second = capfd.readouterr().err
    for text in (first, second):
        assert WARNING in text
        assert [ecu in text for ecu in ECUS] == [ecu in lost for ecu in ECUS]
    assert records(restarted) == expected
    finish(bench, restarted, ecus)


@pytest.mark.parametrize("broken", ECUS)
def test_error_while_sending_leaves_unfinished(
    bench: Bench, tool: KeyTool, ecus: dict[str, Ecu], capfd: pytest.CaptureFixture[str], broken: str
) -> None:
    """送る途中の例外（線が抜けた など）は、そのまま伝わり、終わっていないことが残る。"""
    usual = sender(bench, ecus)

    def send(name: str, frame: bytes) -> bytes | None:
        if name == broken:
            raise OSError("線が抜けた")
        return usual(name, frame)

    capfd.readouterr()
    with pytest.raises(OSError, match="線が抜けた"):
        tool.update_both(secrets.token_bytes(16), send)
    assert records(tool)[broken] == UNFINISHED
    assert records(tool)["ecu_b"] == UNFINISHED  # ecu_a で止まれば、ecu_b には送っていない
    text = capfd.readouterr().err
    assert broken in text and WARNING in text
    finish(bench, restart(bench, tool), ecus)


def test_unfinished_is_written_before_sending(bench: Bench, tool: KeyTool, ecus: dict[str, Ecu]) -> None:
    """1つ目のフレームを送る時点で、両方の ECU が「終わっていない」と書かれている。"""
    usual = sender(bench, ecus)
    seen: list[dict[str, str]] = []

    def send(name: str, frame: bytes) -> bytes | None:
        seen.append(records(tool))
        return usual(name, frame)

    assert tool.update_both(secrets.token_bytes(16), send)
    assert seen[0] == dict.fromkeys(ECUS, UNFINISHED)


@pytest.mark.parametrize("name", ECUS)
def test_no_send_when_record_fails(bench: Bench, tool: KeyTool, ecus: dict[str, Ecu], name: str) -> None:
    """記録を書けなければ、何も送らない。"""
    block = tool.folder / f"update_{name}.new"
    block.mkdir()
    with pytest.raises(OSError):
        tool.update_both(secrets.token_bytes(16), unused)
    block.rmdir()
    finish(bench, tool, ecus)


def test_update_both_refuses_other_keys(bench: Bench, tool: KeyTool, ecus: dict[str, Ecu]) -> None:
    """ほかの用途の鍵と同じ値は、記録も送信もせずに断る。"""
    for value in (bench.speed_key, *bench.update_keys.values()):
        with pytest.raises(ValueError, match="ほかの用途の鍵"):
            tool.update_both(value, unused)
        assert set(records(tool).values()) == {FINISHED}
    finish(bench, tool, ecus)


@pytest.mark.parametrize("text", [None, "5", "5 -4"])
@pytest.mark.parametrize("name", ECUS)
def test_broken_counter_changes_no_key(
    bench: Bench, tool: KeyTool, ecus: dict[str, Ecu], name: str, text: str | None
) -> None:
    """道具のカウンターが片方でもない・壊れていれば、どちらの ECU にも送らない。戻せば、替えられる。

    送ってから気づくと、片方の鍵だけが替わり、解錠できなくなる。
    """
    path = tool.folder / f"counter_{name}.txt"
    before = path.read_text(encoding="ascii")
    path.rename(path.with_suffix(".kept"))
    if text is not None:
        path.write_text(text, encoding="ascii")
    with pytest.raises((FileNotFoundError, ValueError, IndexError)):
        tool.update_both(secrets.token_bytes(16), unused)
    assert set(records(tool).values()) == {FINISHED}
    path.write_text(before, encoding="ascii")
    finish(bench, tool, ecus)


@pytest.mark.parametrize("gone", ECUS)
def test_update_both_needs_both_keys(bench: Bench, tool: KeyTool, ecus: dict[str, Ecu], gone: str) -> None:
    """片方の ECU を手放して、鍵を消した道具は、記録も送信もせずに断る。代わりを付ければ、替えられる。"""
    left = {ecu: key for ecu, key in bench.update_keys.items() if ecu != gone}
    with pytest.raises(ValueError, match=f"{gone} の更新専用の鍵がない"):
        KeyTool(tool.folder, left, bench.speed_key).update_both(secrets.token_bytes(16), unused)
    assert set(records(tool).values()) == {FINISHED}
    finish(bench, tool, ecus)


def test_finished_update_is_quiet(
    bench: Bench, tool: KeyTool, ecus: dict[str, Ecu], capfd: pytest.CaptureFixture[str]
) -> None:
    """終わったら、道具を始め直しても、知らせは出ない。"""
    capfd.readouterr()
    finish(bench, tool, ecus)
    restart(bench, tool)
    assert capfd.readouterr().err == ""


@pytest.mark.parametrize("name", ECUS)
@pytest.mark.parametrize("damage", ["なし", "空", "途中まで", "1文字違い"])
def test_broken_record_is_unfinished(
    bench: Bench,
    tool: KeyTool,
    ecus: dict[str, Ecu],
    capfd: pytest.CaptureFixture[str],
    name: str,
    damage: str,
) -> None:
    """片方の記録が読めなければ、両方を、終わっていないとみなす。"""
    path = tool.folder / f"update_{name}.txt"
    if damage == "なし":
        path.unlink()
    else:
        broken = {"空": "", "途中まで": FINISHED[:-1], "1文字違い": "f" + FINISHED[:-1]}[damage]
        path.write_text(broken, encoding="ascii")
    capfd.readouterr()
    restarted = restart(bench, tool)
    text = capfd.readouterr().err
    assert all(ecu in text for ecu in ECUS) and WARNING in text
    finish(bench, restarted, ecus)


def test_initialize_refuses_existing_record(tool: KeyTool) -> None:
    """カウンターも記録も、1つでも残っていれば、初めて使う形に戻さない。"""
    for path in tool.folder.glob("*.txt"):
        if path.name != "update_ecu_b.txt":
            path.unlink()
    with pytest.raises(FileExistsError):
        KeyTool.initialize(tool.folder)
    assert [path.name for path in tool.folder.glob("*.txt")] == ["update_ecu_b.txt"]


def test_tool_never_shows_keys(
    bench: Bench, tool: KeyTool, ecus: dict[str, Ecu], capfd: pytest.CaptureFixture[str]
) -> None:
    """失敗しても、鍵の値も、鍵から計算した値も、記録・画面に出ない。"""
    capfd.readouterr()
    new_key = secrets.token_bytes(16)
    assert not tool.update_both(new_key, sender(bench, ecus, ("ecu_b",)))
    restart(bench, tool)
    with pytest.raises(ValueError, match="ほかの用途の鍵") as failure:
        tool.update_both(bench.speed_key, unused)
    assert records(tool) == {"ecu_a": FINISHED, "ecu_b": UNFINISHED}  # 決まった2つの文だけ
    names = {f"{kind}_{ecu}.txt" for kind in ("counter", "update") for ecu in ECUS}
    files = [path for path in tool.folder.iterdir() if path.is_file()]
    assert {path.name for path in files} == names
    shown = capfd.readouterr()
    texts = [*(path.read_bytes() for path in files), shown.out.encode(), shown.err.encode()]
    texts.append(str(failure.value).encode())
    for value in (new_key, bench.key, bench.speed_key, *bench.update_keys.values()):
        for form in (value, value.hex().encode(), value.hex().upper().encode()):
            assert not any(form in text for text in texts)


# ---- やり直したあとは、止めておいた更新が通らない ----


def test_held_update_is_rejected_after_retry(bench: Bench, tool: KeyTool, ecus: dict[str, Ecu]) -> None:
    """TS-007：止めておいた更新は、送り直しの分も含めて、やり直しが終わったあとは断る。"""
    held: list[tuple[str, bytes]] = []
    assert not tool.update_both(secrets.token_bytes(16), sender(bench, ecus, ("ecu_a", "ecu_b"), held))
    assert [name for name, _ in held] == ["ecu_a"] * 3 + ["ecu_b"] * 3
    finish(bench, restart(bench, tool), ecus)
    ecus["ecu_b"].tick(1000)
    for name, frame in held:
        assert_refused(bench, ecus[name], frame)
    press_and_unlock(ecus["ecu_a"], ecus["ecu_b"])
    assert ecus["ecu_b"].io["lock_command"] == UNLOCKED


@pytest.mark.parametrize("lost", ECUS)
def test_half_retry_keeps_unfinished(bench: Bench, tool: KeyTool, ecus: dict[str, Ecu], lost: str) -> None:
    """やり直しも片方だけなら、終わっていないと残る。届かなかった側では、古い更新がまだ通る（残る弱さ）。"""
    held: list[tuple[str, bytes]] = []
    assert not tool.update_both(secrets.token_bytes(16), sender(bench, ecus, ("ecu_a", "ecu_b"), held))
    assert not tool.update_both(secrets.token_bytes(16), sender(bench, ecus, (lost,)))
    assert records(tool) == {ecu: UNFINISHED if ecu == lost else FINISHED for ecu in ECUS}
    for name, frame in held:
        if name != lost:
            assert_refused(bench, ecus[name], frame)
    first = next(frame for name, frame in held if name == lost)
    assert exchange(bench, ecus[lost], first) is not None
    assert ecus[lost].events[-1] == "KEY_UPDATED"
    finish(bench, restart(bench, tool), ecus)


@pytest.mark.parametrize("first", ECUS)
def test_restart_retries_both(bench: Bench, tool: KeyTool, ecus: dict[str, Ecu], first: str) -> None:
    """前に成功した側も、飛ばさずにやり直す。飛ばすと、2つの ECU の鍵が食い違う。"""
    other = next(name for name in ECUS if name != first)
    assert not tool.update_both(secrets.token_bytes(16), sender(bench, ecus, (other,)))
    usual = sender(bench, ecus)
    asked: list[str] = []

    def send(name: str, frame: bytes) -> bytes | None:
        asked.append(name)
        return usual(name, frame)

    bench.key = secrets.token_bytes(16)
    assert restart(bench, tool).update_both(bench.key, send)
    assert asked == ECUS
    press_and_unlock(ecus["ecu_a"], ecus["ecu_b"])
    assert ecus["ecu_b"].io["lock_command"] == UNLOCKED


@pytest.mark.parametrize("name", ECUS)
def test_held_update_after_failed_save(bench: Bench, tool: KeyTool, ecus: dict[str, Ecu], name: str) -> None:
    """番号の保存に失敗した更新も、やり直しのあとは断る。"""
    ecu = ecus[name]
    frame = tool.frame(name, update_payload(secrets.token_bytes(16)))
    bench.set_speed(ecu)
    path = counter_file(bench, name, UPDATE[name])
    block = path.with_suffix(".moved")
    if path.exists():
        path.rename(block)
    path.mkdir()
    assert exchange(bench, ecu, frame) is None
    ecu.tick(2)
    assert "NVM_WRITE_FAILED" in ecu.events and "KEY_UPDATED" not in ecu.events
    path.rmdir()
    if block.exists():
        block.rename(path)
    finish(bench, tool, ecus)
    assert_refused(bench, ecu, frame)


# ---- 番号を保存し終える前に、電源を切られたとき（AP-030） ----


def start_again(bench: Bench, name: str) -> Ecu:
    return bench.start("ecu_a") if name == "ecu_a" else door_closed(bench)


def files(folder: Path) -> dict[str, bytes]:
    return {path.name: path.read_bytes() for path in sorted(folder.iterdir()) if path.is_file()}


def cut_before_save(bench: Bench, ecu: Ecu, frame: bytes) -> None:
    """保存のプロセスを止めてから更新を流し、番号を保存し終える前に、電源を切る。"""
    bench.set_speed(ecu)
    pids = savers(bench, ecu.name)
    assert pids
    before = files(bench.nvm[ecu.name]), bench.key_file(ecu.name).read_bytes()
    try:
        for pid in pids:
            os.kill(pid, signal.SIGSTOP)
        bench.inject(frame, UPDATE[ecu.name])
        ecu.tick()
        assert "KEY_UPDATED" not in ecu.events
        assert (files(bench.nvm[ecu.name]), bench.key_file(ecu.name).read_bytes()) == before
    finally:
        ecu.kill()
        for pid in pids:
            os.kill(pid, signal.SIGKILL)
        wait_until_gone(pids, 5)


@pytest.mark.parametrize("name", ECUS)
def test_update_cut_before_save(bench: Bench, tool: KeyTool, ecus: dict[str, Ecu], name: str) -> None:
    """保存の前に電源を切ると、録った更新が、起動のあとに通る（残る弱さ）。道具がやり直せば、もう通らない。"""
    frame = tool.frame(name, update_payload(secrets.token_bytes(16)))
    cut_before_save(bench, ecus[name], frame)
    ecus[name] = start_again(bench, name)
    bench.set_speed(ecus[name])
    assert exchange(bench, ecus[name], frame) is not None
    assert ecus[name].events[-1] == "KEY_UPDATED"
    finish(bench, tool, ecus)
    assert_refused(bench, ecus[name], frame)


@pytest.mark.parametrize("name", ECUS)
def test_retry_after_cut_rejects_recorded_update(
    bench: Bench, tool: KeyTool, ecus: dict[str, Ecu], name: str
) -> None:
    """同じように切られても、先に道具がやり直せば、録った更新を断る。"""
    frame = tool.frame(name, update_payload(secrets.token_bytes(16)))
    cut_before_save(bench, ecus[name], frame)
    ecus[name] = start_again(bench, name)
    finish(bench, tool, ecus)
    assert_refused(bench, ecus[name], frame)
    press_and_unlock(ecus["ecu_a"], ecus["ecu_b"])
    assert ecus["ecu_b"].io["lock_command"] == UNLOCKED


# ---- 整備で、鍵を書き直したあと ----


def test_replaced_keys_clear_only_the_record(
    bench: Bench, tool: KeyTool, ecus: dict[str, Ecu], capfd: pytest.CaptureFixture[str]
) -> None:
    """全部の鍵を書き直したら、知らせだけを止める。カウンターは続きから数え、前の鍵の更新は通らない。"""
    held: list[tuple[str, bytes]] = []
    assert not tool.update_both(secrets.token_bytes(16), sender(bench, ecus, ("ecu_a", "ecu_b"), held))
    for ecu in ecus.values():
        ecu.stop()
    list(renew_keys(bench))
    counters = {ecu: (tool.folder / f"counter_{ecu}.txt").read_text(encoding="ascii") for ecu in ECUS}
    restarted = restart(bench, tool)
    restarted.mark_replaced()
    assert set(records(restarted).values()) == {FINISHED}
    assert counters == {ecu: (tool.folder / f"counter_{ecu}.txt").read_text(encoding="ascii") for ecu in ECUS}
    capfd.readouterr()
    restarted = restart(bench, tool)
    assert capfd.readouterr().err == ""
    ecus = {name: start_again(bench, name) for name in ECUS}
    for name, frame in held:
        bench.set_speed(ecus[name])
        assert exchange(bench, ecus[name], frame) is None
        assert ecus[name].events[-1] == "AUTH_FAILED"
    finish(bench, restarted, ecus)
