"""2つの ECU の鍵の更新（SYS-006、SWR-030〜SWR-035）と、更新への攻撃（TS-007）。

テストの一覧：docs/test-plans/DTE-14.md。1 tick は 10 ms。
断るテストは、最後に正規の手順で更新でき、解錠できることを確かめる。
"""

import secrets
from pathlib import Path

import pytest
from conftest import (
    MESSAGES,
    START_PAYLOAD,
    UPDATE_KEY_NAMES,
    Bench,
    Ecu,
    key_record,
    press_and_unlock,
    protect,
    share_speed,
    unprotect,
)
from cryptography.exceptions import InvalidTag
from key_tool import STATUS, UPDATE, KeyTool, update_payload

LOCKED, UNLOCKED = 0, 1
ECUS = ["ecu_a", "ecu_b"]


@pytest.fixture
def tool(bench: Bench, tmp_path: Path) -> KeyTool:
    folder = tmp_path / "tool"
    folder.mkdir()
    KeyTool.initialize(folder)
    return KeyTool(folder, bench.update_keys)


@pytest.fixture
def key(bench: Bench) -> Ecu:
    return bench.start("ecu_a")


def exchange(bench: Bench, ecu: Ecu, frame: bytes) -> bytes | None:
    """1フレーム送り、1周期進め、返事があれば返す。"""
    bench.frames()
    bench.inject(frame, UPDATE[ecu.name])
    ecu.tick()
    return dict(bench.frames()).get(STATUS[ecu.name])


def update(bench: Bench, tool: KeyTool, ecu: Ecu, new_key: bytes) -> bool:
    return tool.update(ecu.name, new_key, lambda frame: exchange(bench, ecu, frame), 1)


def assert_update_and_unlock(bench: Bench, tool: KeyTool, key: Ecu, door: Ecu) -> None:
    """正規の手順で、両方を新しい鍵に替え、キーの操作で解錠できる。"""
    new_key = secrets.token_bytes(16)
    assert update(bench, tool, key, new_key)
    assert update(bench, tool, door, new_key)
    bench.key = new_key
    press_and_unlock(key, door)
    assert door.io["lock_command"] == UNLOCKED


def assert_unlocks_and_relocks(key: Ecu, door: Ecu) -> None:
    press_and_unlock(key, door)
    assert door.io["lock_command"] == UNLOCKED
    door.tick(1000)
    assert door.io["lock_command"] == LOCKED


def door_closed(bench: Bench) -> Ecu:
    door = bench.start("ecu_b")
    door.send("set door_state 0")
    door.tick()
    assert door.io["lock_command"] == LOCKED
    return door


# ---- 正規の更新 ----


def test_unlock_with_new_key_after_update(bench: Bench, tool: KeyTool, key: Ecu, door: Ecu) -> None:
    """SYS-006：両方を更新したあと、新しい鍵で解錠し、10秒で施錠する。"""
    old_key = bench.key
    assert_update_and_unlock(bench, tool, key, door)
    frames = dict(bench.frames())
    assert set(frames) == {"UnlockStart", "UnlockChallenge", "UnlockCmd"}
    challenge = unprotect(bench.key, frames["UnlockChallenge"], "UnlockChallenge")[1]
    for name, frame in frames.items():
        extra = challenge if name == "UnlockCmd" else b""
        unprotect(bench.key, frame, name, extra)
        with pytest.raises(InvalidTag):
            unprotect(old_key, frame, name, extra)
    door.tick(999)
    assert door.io["lock_command"] == UNLOCKED
    door.tick()
    assert door.io["lock_command"] == LOCKED
    assert key.events == ["KEY_UPDATED"]
    assert door.events == ["KEY_UPDATED"]


def test_old_key_frames_are_rejected(bench: Bench, tool: KeyTool, key: Ecu, door: Ecu) -> None:
    """SWR-033：前の鍵で作った3種類のフレームを、認証の失敗として断る。"""
    old_key, new_key = bench.key, secrets.token_bytes(16)
    assert update(bench, tool, key, new_key)
    assert update(bench, tool, door, new_key)
    bench.key = new_key

    bench.inject(protect(old_key, 500, START_PAYLOAD, message="UnlockStart"), "UnlockStart")
    door.tick()
    assert door.events == ["KEY_UPDATED", "AUTH_FAILED"]

    share_speed(key, door)
    key.send("set key_input 1")
    key.tick()
    bench.inject(protect(old_key, 500, bytes(8), message="UnlockChallenge"), "UnlockChallenge")
    key.tick()  # 待っている間に、前の鍵の問いが届く
    assert key.events == ["KEY_UPDATED", "AUTH_FAILED"]
    door.tick()
    key.tick()
    door.tick()
    assert door.io["lock_command"] == UNLOCKED
    door.tick(1000)
    assert door.io["lock_command"] == LOCKED

    bench.start_counter = bench.speed_counter = 100  # ecu_a が使った番号より先
    challenge = bench.request_challenge(door)
    bench.inject(protect(old_key, 500, challenge=challenge))
    door.tick()
    assert door.events == ["KEY_UPDATED", "AUTH_FAILED", "AUTH_FAILED"]
    assert door.io["lock_command"] == LOCKED
    bench.inject(protect(new_key, 500, challenge=challenge))
    door.tick()
    assert door.io["lock_command"] == UNLOCKED


def test_old_key_speed_is_rejected(bench: Bench, tool: KeyTool, door: Ecu) -> None:
    """SWR-033・SWR-042：鍵を替えたら、前の鍵の車速と合図は断る。受け取り済みの車速は、500 ms まで使う。"""
    old_key, new_key = bench.key, secrets.token_bytes(16)
    bench.send_speed(door, 60)
    door.tick()
    assert update(bench, tool, door, new_key)
    bench.key = new_key
    challenge = bench.request_speed_challenge(door)
    old = protect(old_key, 500, bytes(8), message="VehicleSpeed", challenge=challenge)
    bench.inject(old, "VehicleSpeed")
    bench.inject(protect(old_key, 500, START_PAYLOAD, message="SpeedStart"), "SpeedStart")
    bench.unlock(door, speed=None)
    assert door.speed_events == ["AUTH_FAILED", "AUTH_FAILED"]
    assert door.io["lock_command"] == LOCKED
    assert door.denials == [1]  # 走行中（MOVING）のまま。「分からない」にもなっていない
    bench.unlock(door, 1001)
    assert door.io["lock_command"] == UNLOCKED


def test_challenge_before_update_is_dead(bench: Bench, tool: KeyTool, door: Ecu) -> None:
    """SWR-033：更新の前に出した問いには、有効な時間の中で、新しい鍵で答えても通らない。"""
    challenge = bench.request_challenge(door)
    new_key = secrets.token_bytes(16)
    assert update(bench, tool, door, new_key)
    bench.key = new_key
    bench.inject(protect(new_key, 1, challenge=challenge))
    door.tick()
    assert door.events == ["KEY_UPDATED", "CHALLENGE_MISSING"]
    assert door.io["lock_command"] == LOCKED
    bench.unlock(door)
    assert door.io["lock_command"] == UNLOCKED


@pytest.mark.parametrize("first", ECUS)
def test_one_side_updated_then_recovers(bench: Bench, tool: KeyTool, key: Ecu, door: Ecu, first: str) -> None:
    """片方だけ替わった間は解錠しない。もう片方を替えると直る。"""
    new_key = secrets.token_bytes(16)
    one, other = (key, door) if first == "ecu_a" else (door, key)
    assert update(bench, tool, one, new_key)
    press_and_unlock(key, door)
    assert door.io["lock_command"] == LOCKED
    assert door.events[-1] == "AUTH_FAILED"
    assert update(bench, tool, other, new_key)
    press_and_unlock(key, door)
    assert door.io["lock_command"] == UNLOCKED


def test_new_key_survives_restart(bench: Bench, tool: KeyTool, key: Ecu, door: Ecu) -> None:
    """SWR-031：電源を急に切っても、新しい鍵で起動し、前の鍵を断る。"""
    old_key = bench.key
    assert_update_and_unlock(bench, tool, key, door)
    key.kill()
    door.kill()
    key, door = bench.start("ecu_a"), door_closed(bench)
    bench.inject(protect(old_key, 9000, START_PAYLOAD, message="UnlockStart"), "UnlockStart")
    door.tick()
    assert door.events == ["AUTH_FAILED"]
    press_and_unlock(key, door)
    assert door.io["lock_command"] == UNLOCKED


def test_update_keeps_counters(bench: Bench, tool: KeyTool, key: Ecu, door: Ecu) -> None:
    """SWR-033：使ったカウンターは、送り手も受け手も、0 に戻らない。"""
    press_and_unlock(key, door)
    before = {name: int.from_bytes(frame[:8], "big") for name, frame in bench.frames()}
    assert set(before) == {"UnlockStart", "UnlockChallenge", "UnlockCmd"}
    door.tick(1000)
    new_key = secrets.token_bytes(16)
    assert update(bench, tool, door, new_key)
    bench.key = new_key
    replayed = protect(new_key, before["UnlockStart"], START_PAYLOAD, message="UnlockStart")
    bench.inject(replayed, "UnlockStart")
    door.tick()
    assert door.events == ["KEY_UPDATED", "FRESHNESS_FAILED"]
    assert update(bench, tool, key, new_key)
    press_and_unlock(key, door)
    assert door.io["lock_command"] == UNLOCKED
    after = {name: int.from_bytes(frame[:8], "big") for name, frame in bench.frames()}
    assert all(after[name] > before[name] for name in before)


def test_update_does_not_change_lock_or_timer(bench: Bench, tool: KeyTool, door: Ecu) -> None:
    """SWR-033：解錠して10秒を数えている間に更新しても、元の時刻に施錠する。"""
    bench.unlock(door)
    door.tick(500)
    assert update(bench, tool, door, secrets.token_bytes(16))
    assert door.io["lock_command"] == UNLOCKED
    door.tick(498)
    assert door.io["lock_command"] == UNLOCKED
    door.tick()
    assert door.io["lock_command"] == LOCKED


def test_status_proves_new_key(bench: Bench, tool: KeyTool, key: Ecu, door: Ecu) -> None:
    """SWR-034：返事は新しい鍵で復号でき、中身は、受け入れた更新のカウンター。"""
    new_key = secrets.token_bytes(16)
    for ecu in (key, door):
        for counter in (1, 2):  # 2回目は、同じ鍵での送り直し
            reply = exchange(bench, ecu, tool.frame(ecu.name, update_payload(new_key)))
            assert reply is not None
            assert len(reply) == 32
            assert unprotect(new_key, reply, STATUS[ecu.name])[1] == counter.to_bytes(8, "big")
            with pytest.raises(InvalidTag):
                unprotect(bench.key, reply, STATUS[ecu.name])


# ---- 途中で止まる・保存に失敗する ----


def test_store_failure_then_retry(bench: Bench, tool: KeyTool, key: Ecu, door: Ecu) -> None:
    """SWR-031：保存できなければ、前の鍵のまま動き、返事をしない。直ったあとの送り直しで替わる。"""
    block = bench.key_file("ecu_b").with_suffix(".new")
    block.mkdir()  # 一時ファイルと同じ名前のフォルダ。コンテナは root なので、権限では失敗させられない
    new_key = secrets.token_bytes(16)
    assert not update(bench, tool, door, new_key)
    assert door.events == ["KEY_STORE_FAILED"]
    assert_unlocks_and_relocks(key, door)  # どちらも前の鍵で動いている
    block.rmdir()
    assert update(bench, tool, door, new_key)
    assert update(bench, tool, key, new_key)
    assert_unlocks_and_relocks(key, door)


def test_kill_during_update_then_retry(bench: Bench, tool: KeyTool, key: Ecu, door: Ecu) -> None:
    """SWR-031：更新の途中で電源を切っても、起動し直して、もう一度更新すれば解錠できる。"""
    new_key = secrets.token_bytes(16)
    assert update(bench, tool, key, new_key)
    bench.inject(tool.frame("ecu_b", update_payload(new_key)), "KeyUpdateB")
    door.send("tick 1")
    door.kill()
    door = door_closed(bench)
    assert update(bench, tool, door, new_key)
    assert_unlocks_and_relocks(key, door)


@pytest.mark.parametrize("which", ["解錠用", "更新専用"])
@pytest.mark.parametrize("damage", ["なし", "0 バイト", "16 バイト", "31 バイト", "33 バイト", "1ビット"])
def test_broken_key_stops_start(bench: Bench, which: str, damage: str) -> None:
    """SWR-032：鍵がない・長さが違う・1ビットでも壊れているときは、起動しない。"""
    path = bench.key_file("ecu_b", "UNLOCK_CMD" if which == "解錠用" else UPDATE_KEY_NAMES["ecu_b"])
    record = path.read_bytes()
    if damage == "なし":
        path.unlink()
    elif damage == "1ビット":
        path.write_bytes(bytes([record[0] ^ 1]) + record[1:])
    else:
        path.write_bytes((record + b"\0")[: int(damage.split()[0])])
    with pytest.raises(RuntimeError, match="鍵を読めない"):
        bench.start("ecu_b")
    path.write_bytes(record)
    door = door_closed(bench)
    bench.unlock(door)
    assert door.io["lock_command"] == UNLOCKED


# ---- 更新への攻撃（TS-007） ----


def bad_updates(bench: Bench, name: str) -> dict[str, tuple[bytes, str]]:
    """攻撃の名前 →（フレーム、断る理由）。カウンターは、どれも正規の次の値より新しい。"""
    other = next(e for e in ECUS if e != name)
    payload = update_payload(secrets.token_bytes(16))

    def crafted(with_key: bytes) -> bytes:
        return protect(with_key, 500, payload, message=UPDATE[name])

    def flipped(position: int) -> bytes:
        frame = bytearray(crafted(bench.update_keys[name]))
        frame[position] ^= 0x01
        return bytes(frame)

    return {
        "カウンターの改ざん": (flipped(0), "AUTH_FAILED"),
        "鍵の番号の改ざん": (flipped(8), "AUTH_FAILED"),
        "新しい鍵の改ざん": (flipped(16), "AUTH_FAILED"),
        "タグの改ざん": (flipped(47), "AUTH_FAILED"),
        "なりすまし": (crafted(secrets.token_bytes(16)), "AUTH_FAILED"),
        "解錠用の鍵で作った更新": (crafted(bench.key), "AUTH_FAILED"),
        "別の ECU 向けの更新": (
            protect(bench.update_keys[other], 500, payload, message=UPDATE[other]),
            "AUTH_FAILED",
        ),
        "平文": ((500).to_bytes(8, "big") + payload + bytes(16), "AUTH_FAILED"),
        **{f"長さ {n}": (flipped(0).ljust(64, b"\0")[:n], "LENGTH_INVALID") for n in (0, 8, 32, 64)},
    }


BAD_NAMES = [
    "カウンターの改ざん",
    "鍵の番号の改ざん",
    "新しい鍵の改ざん",
    "タグの改ざん",
    "なりすまし",
    "解錠用の鍵で作った更新",
    "別の ECU 向けの更新",
    "平文",
    *(f"長さ {n}" for n in (0, 8, 32, 64)),
]


def assert_update_rejected(bench: Bench, ecu: Ecu, frame: bytes, event: str) -> None:
    stored = bench.key_file(ecu.name).read_bytes()
    before = len(ecu.events)
    assert exchange(bench, ecu, frame) is None
    assert ecu.events[before:] == [event]
    assert bench.key_file(ecu.name).read_bytes() == stored


@pytest.mark.parametrize("target", ECUS)
@pytest.mark.parametrize("name", BAD_NAMES)
def test_update_attacks(bench: Bench, tool: KeyTool, key: Ecu, door: Ecu, target: str, name: str) -> None:
    """SWR-030：認証されていない更新を断る。前の鍵のまま動き、正規の更新は通る。"""
    frame, event = bad_updates(bench, target)[name]
    assert_update_rejected(bench, key if target == "ecu_a" else door, frame, event)
    assert_unlocks_and_relocks(key, door)
    assert_update_and_unlock(bench, tool, key, door)


def undefined_payloads(bench: Bench, name: str) -> dict[str, bytes]:
    new_key = secrets.token_bytes(16)
    return {
        "番号が 0": update_payload(new_key, 0),
        "番号が更新専用の鍵": update_payload(new_key, 2 if name == "ecu_a" else 3),
        "ない番号": update_payload(new_key, 255),
        "残りが 0 でない": update_payload(new_key, rest=bytes(6) + b"\x01"),
        "更新専用の鍵と同じ値": update_payload(bench.update_keys[name]),
    }


@pytest.mark.parametrize("target", ECUS)
@pytest.mark.parametrize(
    "name", ["番号が 0", "番号が更新専用の鍵", "ない番号", "残りが 0 でない", "更新専用の鍵と同じ値"]
)
def test_update_undefined_payload(
    bench: Bench, tool: KeyTool, key: Ecu, door: Ecu, target: str, name: str
) -> None:
    """SWR-030：認証に通っても、中身が決まりと違えば断る。"""
    frame = tool.frame(target, undefined_payloads(bench, target)[name])
    assert_update_rejected(bench, key if target == "ecu_a" else door, frame, "PAYLOAD_INVALID")
    assert_unlocks_and_relocks(key, door)
    assert_update_and_unlock(bench, tool, key, door)


@pytest.mark.parametrize("target", ECUS)
def test_update_replay_does_not_roll_back(
    bench: Bench, tool: KeyTool, key: Ecu, door: Ecu, target: str
) -> None:
    """SWR-012・SWR-030：録った更新・止めておいた更新を次の更新のあとに流しても、前の鍵に戻らない。"""
    ecu = key if target == "ecu_a" else door
    recorded = tool.frame(target, update_payload(secrets.token_bytes(16)))
    assert exchange(bench, ecu, recorded) is not None
    held = tool.frame(target, update_payload(secrets.token_bytes(16)))  # 届かないように止めた
    assert_update_and_unlock(bench, tool, key, door)
    door.tick(1000)
    for frame in (recorded, held):
        assert_update_rejected(bench, ecu, frame, "FRESHNESS_FAILED")
    ecu.kill()
    if target == "ecu_a":
        key = ecu = bench.start("ecu_a")
    else:
        door = ecu = door_closed(bench)
    for frame in (recorded, held):
        assert_update_rejected(bench, ecu, frame, "FRESHNESS_FAILED")
    assert_unlocks_and_relocks(key, door)


def test_rejected_update_changes_nothing(bench: Bench, tool: KeyTool, key: Ecu, door: Ecu) -> None:
    """SWR-030：断った更新は、出した問い・待っている操作・錠・10秒のタイマーを変えない。"""

    def attack(ecu: Ecu) -> None:
        for frame, _ in bad_updates(bench, ecu.name).values():
            bench.inject(frame, UPDATE[ecu.name])
        for payload in undefined_payloads(bench, ecu.name).values():
            bench.inject(tool.frame(ecu.name, payload), UPDATE[ecu.name])

    share_speed(key, door)
    key.send("set key_input 1")
    key.tick()
    attack(key)
    key.tick()  # 待っている操作に対して
    door.tick()  # 開始の合図を受けて、問いを出す
    attack(door)
    door.tick()  # 出した問いに対して
    key.tick()
    door.tick()
    assert door.io["lock_command"] == UNLOCKED
    door.tick(500)
    attack(door)
    door.tick(499)
    assert door.io["lock_command"] == UNLOCKED
    door.tick()
    assert door.io["lock_command"] == LOCKED
    count = len(bad_updates(bench, "ecu_a")) + len(undefined_payloads(bench, "ecu_a"))
    assert len(key.events) == count
    assert len(door.events) == 2 * count
    assert_update_and_unlock(bench, tool, key, door)


# ---- 鍵が外に出ない ----


def test_keys_never_appear_in_output(bench: Bench, tool: KeyTool, key: Ecu, door: Ecu) -> None:
    """SWR-034：更新・断り・保存の失敗・起動の失敗のどれでも、鍵が出力とバスに出ない。"""
    sent: list[bytes] = []  # ECU が送ったフレーム（試験が流したものは入らない）
    keys = [bench.key, *bench.update_keys.values()]
    for ecu in (key, door):
        block = bench.key_file(ecu.name).with_suffix(".new")
        block.mkdir()
        valid = update_payload(secrets.token_bytes(16))
        for payload in (valid, *undefined_payloads(bench, ecu.name).values()):
            keys.append(payload[8:])
            bench.inject(tool.frame(ecu.name, payload), UPDATE[ecu.name])
        for frame, _ in bad_updates(bench, ecu.name).values():
            bench.inject(frame, UPDATE[ecu.name])
        ecu.tick()
        assert ecu.events[0] == "KEY_STORE_FAILED"
        block.rmdir()
        reply = exchange(bench, ecu, tool.frame(ecu.name, valid))
        assert reply is not None
        sent.append(reply)
    assert_update_and_unlock(bench, tool, key, door)
    sent += [frame for _, frame in bench.frames(speed=None)]
    keys.append(bench.key)
    for ecu in (key, door):
        ecu.stop()
    record = key_record(bench.key)
    bench.key_file("ecu_b").write_bytes(record[:-1] + bytes([record[-1] ^ 1]))
    with pytest.raises(RuntimeError, match="鍵を読めない") as failure:
        bench.start("ecu_b")
    texts = [*key.output(), *door.output(), str(failure.value).encode(), *sent]
    assert sum(text.count(b"KEY_UPDATED") for text in texts) == 4  # 出力を本当に集めている
    for value in keys:
        for form in (value, value.hex().encode(), value.hex().upper().encode()):
            assert not any(form in text for text in texts)


# ---- 更新の道具（SWR-035） ----


def test_tool_never_reuses_counter(bench: Bench, tool: KeyTool, key: Ecu, door: Ecu) -> None:
    """道具を起動し直しても、送り直しても、同じカウンターを使わない。保存できなければ送らない。"""
    counters = [tool.frame("ecu_b", update_payload(bench.key))[:8] for _ in range(3)]
    restarted = KeyTool(tool.folder, bench.update_keys)
    sent: list[bytes] = []

    def lost(frame: bytes) -> bytes | None:
        sent.append(frame)
        return None

    assert not restarted.update("ecu_b", secrets.token_bytes(16), lost)
    assert len(sent) == 3
    counters += [frame[:8] for frame in sent]
    assert counters == [n.to_bytes(8, "big") for n in range(1, 7)]
    block = tool.folder / "counter_ecu_b.new"
    block.mkdir()
    with pytest.raises(OSError):
        restarted.update("ecu_b", secrets.token_bytes(16), lost)
    assert len(sent) == 3
    block.rmdir()
    counter = tool.folder / "counter_ecu_b.txt"
    saved = counter.read_text(encoding="ascii")
    counter.unlink()  # 別の PC に移した・消した。1 から数え直さずに止まる
    with pytest.raises(FileNotFoundError):
        restarted.update("ecu_b", secrets.token_bytes(16), lost)
    assert len(sent) == 3
    with pytest.raises(FileExistsError):
        KeyTool.initialize(tool.folder)  # 片方だけなくなったときも、初期化できない
    assert not counter.exists()
    counter.write_text(saved.replace("6", "2", 1), encoding="ascii")  # 数字のまま壊れた
    with pytest.raises(ValueError, match="壊れている"):
        restarted.update("ecu_b", secrets.token_bytes(16), lost)
    assert len(sent) == 3
    counter.write_text(saved, encoding="ascii")
    with pytest.raises(FileExistsError):
        KeyTool.initialize(tool.folder)  # 使い始めたあとは、初期化できない
    assert_update_and_unlock(bench, restarted, key, door)


def test_tool_rejects_false_proof(bench: Bench, tool: KeyTool, door: Ecu) -> None:
    """前の更新への返事・前の鍵で作った返事では、完了にしない。"""
    new_key = secrets.token_bytes(16)
    old = exchange(bench, door, tool.frame("ecu_b", update_payload(new_key)))
    assert old is not None
    assert not tool.update("ecu_b", new_key, lambda _: old, 1)
    assert not tool.update(
        "ecu_b", new_key, lambda frame: protect(bench.key, 9, frame[:8], message="KeyStatusB"), 1
    )
    for length in (0, 7, 8, 31, 33):  # 長さの違う偽の返事で、道具を止めさせない
        assert not tool.update("ecu_b", new_key, lambda _, n=length: bytes(n), 1)
    assert update(bench, tool, door, new_key)


@pytest.mark.parametrize("target", ECUS)
def test_tool_refuses_update_only_keys(bench: Bench, tool: KeyTool, target: str) -> None:
    """SWR-035：どちらかの ECU の更新専用の鍵と同じ値は、送らない。相手の分は、ECU には見分けられない。"""
    for value in bench.update_keys.values():
        with pytest.raises(ValueError, match="更新専用の鍵"):
            tool.update(target, value, lambda _: pytest.fail("送ってしまった"))


def test_key_messages_are_the_expected_ones() -> None:
    """02-requirements.md の番号。設定から読まずに書く。"""
    ids = {name: (m["can_id"], m["data_id"], m["key"]) for name, m in MESSAGES.items()}
    assert ids["KeyUpdateA"] == (0x130, 0x0130, "KEY_UPDATE_A")
    assert ids["KeyUpdateB"] == (0x131, 0x0131, "KEY_UPDATE_B")
    assert ids["KeyStatusA"] == (0x132, 0x0132, "UNLOCK_CMD")
    assert ids["KeyStatusB"] == (0x133, 0x0133, "UNLOCK_CMD")
