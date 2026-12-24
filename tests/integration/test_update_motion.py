"""走行中・車速が分からないときは、鍵の更新を断る（SWR-036、TS-007・TS-008）。

テストの一覧：docs/test-plans/DTE-38.md。1 tick は 10 ms。
5 km/h・500 ms は、設定から読まずに、ここに数で書く（設定を変えたら気づくため）。
断るテストは、出来事がちょうど理由1つで、返事がなく、鍵のファイルが変わらないことを見る。
"""

import secrets
from pathlib import Path

import pytest
from conftest import SPEED_PERIOD_TICKS, START_PAYLOAD, Bench, Ecu, press_and_unlock, protect, unprotect
from key_tool import KeyTool, exchange, update, update_payload
from maintenance import renew_keys
from test_key_update import (
    assert_unlocks_and_relocks,
    assert_update_and_unlock,
    bad_updates,
    door_closed,
    undefined_payloads,
)

LOCKED, UNLOCKED = 0, 1
ECUS = ["ecu_a", "ecu_b"]
MOVING = "KEY_UPDATE_DENIED_MOVING"
SPEED_UNKNOWN = "KEY_UPDATE_DENIED_SPEED_UNKNOWN"
UNLOCK_SPEED_UNKNOWN = 2  # 解錠を断った理由


@pytest.fixture
def tool(bench: Bench, tmp_path: Path) -> KeyTool:
    folder = tmp_path / "tool"
    folder.mkdir()
    KeyTool.initialize(folder)
    return KeyTool(folder, bench.update_keys, bench.speed_key)


@pytest.fixture
def ecus(bench: Bench) -> dict[str, Ecu]:
    return {"ecu_a": bench.start("ecu_a"), "ecu_b": door_closed(bench)}


def new_frame(tool: KeyTool, target: str) -> bytes:
    """正しい鍵の更新。"""
    return tool.frame(target, update_payload(secrets.token_bytes(16)))


def assert_denied(bench: Bench, ecu: Ecu, frame: bytes, reason: str) -> None:
    """1周期進む。"""
    stored = bench.key_file(ecu.name).read_bytes()
    before = len(ecu.events)
    assert exchange(bench, ecu, frame) is None
    assert ecu.events[before:] == [reason]
    assert bench.key_file(ecu.name).read_bytes() == stored


def assert_both_work(bench: Bench, tool: KeyTool, ecus: dict[str, Ecu]) -> None:
    assert_update_and_unlock(bench, tool, ecus["ecu_a"], ecus["ecu_b"])


def assert_door_works(bench: Bench, tool: KeyTool, door: Ecu) -> None:
    """ecu_a がいないとき。停車中なら更新でき、新しい鍵で解錠できる。"""
    new_key = secrets.token_bytes(16)
    assert update(bench, tool, door, new_key)
    bench.key = new_key
    bench.unlock(door)
    assert door.io["lock_command"] == UNLOCKED


def run(ecus: dict[str, Ecu], ticks: int) -> None:
    """2つの ECU の時間を、交互に進める。車速が届き続ける。"""
    for _ in range(ticks):
        ecus["ecu_a"].tick()
        ecus["ecu_b"].tick()


def next_period(ecu_a: Ecu) -> None:
    ecu_a.tick(SPEED_PERIOD_TICKS - ecu_a.now % SPEED_PERIOD_TICKS)


# ---- 停車中だけ、鍵を替える ----


@pytest.mark.parametrize("target", ECUS)
@pytest.mark.parametrize("kmh", [0, 4])
def test_updates_when_stopped(
    bench: Bench, tool: KeyTool, ecus: dict[str, Ecu], target: str, kmh: int
) -> None:
    """SWR-036：5 km/h 未満なら替える。"""
    new_key = secrets.token_bytes(16)
    bench.set_speed(ecus[target], kmh)
    frame = tool.frame(target, update_payload(new_key))
    reply = exchange(bench, ecus[target], frame)
    assert reply is not None
    assert tool.is_proof(target, new_key, frame, reply)
    assert ecus[target].events == ["KEY_UPDATED"]
    assert bench.key_file(target).read_bytes()[:16] == new_key


@pytest.mark.parametrize("target", ECUS)
@pytest.mark.parametrize("kmh", [5, 250])
def test_denied_when_moving(bench: Bench, tool: KeyTool, ecus: dict[str, Ecu], target: str, kmh: int) -> None:
    """SWR-036：5 km/h 以上なら替えない。"""
    bench.set_speed(ecus[target], kmh)
    assert_denied(bench, ecus[target], new_frame(tool, target), MOVING)
    assert_both_work(bench, tool, ecus)


@pytest.mark.parametrize("target", ECUS)
def test_denied_without_any_speed(bench: Bench, tool: KeyTool, ecus: dict[str, Ecu], target: str) -> None:
    """SWR-036：車速が一度も入っていなければ替えない。"""
    ecus[target].tick(3)
    assert_denied(bench, ecus[target], new_frame(tool, target), SPEED_UNKNOWN)
    assert_both_work(bench, tool, ecus)


@pytest.mark.parametrize("value", ["251", "abc"])
def test_invalid_input_does_not_keep_stopped(bench: Bench, tool: KeyTool, value: str) -> None:
    """SWR-036：ecu_a の入力が読めなくなったら、前の「停車中」を使い続けない。"""
    key = bench.start("ecu_a")
    bench.set_speed(key, 0)
    bench.set_speed(key, value)
    assert key.events == ["IO_INVALID"]
    assert_denied(bench, key, new_frame(tool, "ecu_a"), SPEED_UNKNOWN)
    assert update(bench, tool, key, secrets.token_bytes(16))


@pytest.mark.parametrize("value", [251, 254])
def test_unknown_speed_does_not_keep_stopped(bench: Bench, tool: KeyTool, door: Ecu, value: int) -> None:
    """SWR-036：範囲外の車速と「分からない」が届いたら、前の「停車中」を使い続けない。"""
    bench.set_speed(door, 0)
    bench.set_speed(door, value)
    assert_denied(bench, door, new_frame(tool, "ecu_b"), SPEED_UNKNOWN)
    assert_door_works(bench, tool, door)


@pytest.mark.parametrize(("waited", "in_time"), [(49, True), (50, False)])
def test_old_speed_is_not_used(bench: Bench, tool: KeyTool, door: Ecu, waited: int, in_time: bool) -> None:
    """SWR-036・SWR-042：前の周期の知らせを使うので、最後の車速から 500 ms は替え、510 ms は断る。"""
    bench.set_speed(door, 0)
    door.tick(waited)
    frame = new_frame(tool, "ecu_b")
    if in_time:
        assert exchange(bench, door, frame) is not None
        assert door.events == ["KEY_UPDATED"]
    else:
        assert_denied(bench, door, frame, SPEED_UNKNOWN)
        assert_door_works(bench, tool, door)


@pytest.mark.parametrize("target", ECUS)
def test_uses_motion_of_previous_tick(bench: Bench, tool: KeyTool, target: str) -> None:
    """SWR-036：走り出した車速と同じ周期の更新は、前の周期の「停車中」で決める。次の周期からは断る。"""
    ecu = bench.start("ecu_a") if target == "ecu_a" else door_closed(bench)
    bench.set_speed(ecu, 0)
    if target == "ecu_a":
        ecu.send("set vehicle_speed 60")
    else:
        bench.inject(bench.speed_frame(bench.request_speed_challenge(ecu), 60), "VehicleSpeed")
    assert exchange(bench, ecu, new_frame(tool, target)) is not None
    assert_denied(bench, ecu, new_frame(tool, target), MOVING)
    assert ecu.events == ["KEY_UPDATED", MOVING]
    assert update(bench, tool, ecu, secrets.token_bytes(16))


def test_first_tick_after_start_is_unknown(bench: Bench, tool: KeyTool) -> None:
    """SWR-036：起動してから SWC が初めて知らせるまでは「分からない」。"""
    key = bench.start("ecu_a")
    key.send("set vehicle_speed 0")
    assert_denied(bench, key, new_frame(tool, "ecu_a"), SPEED_UNKNOWN)
    assert exchange(bench, key, new_frame(tool, "ecu_a")) is not None


# ---- 断ったときは、何も変えない ----


@pytest.mark.parametrize("target", ECUS)
def test_denied_update_is_dropped(bench: Bench, tool: KeyTool, ecus: dict[str, Ecu], target: str) -> None:
    """SWR-036：断った更新は捨てる。停車しても、電源を入れ直しても、前の鍵のまま。"""
    stored = bench.key_file(target).read_bytes()
    bench.set_speed(ecus[target], 60)
    assert_denied(bench, ecus[target], new_frame(tool, target), MOVING)
    ecus["ecu_a"].send("set vehicle_speed 0")
    run(ecus, 100)
    assert bench.key_file(target).read_bytes() == stored
    assert ecus[target].events == [MOVING]
    assert_unlocks_and_relocks(ecus["ecu_a"], ecus["ecu_b"])
    for ecu in ecus.values():
        ecu.kill()
    restarted = {"ecu_a": bench.start("ecu_a"), "ecu_b": door_closed(bench)}
    assert_unlocks_and_relocks(restarted["ecu_a"], restarted["ecu_b"])
    assert_both_work(bench, tool, restarted)


def test_denied_update_keeps_unlock_challenge(bench: Bench, tool: KeyTool, door: Ecu) -> None:
    """SWR-036：出した解錠の問いは、断ったあとも有効。"""
    bench.set_speed(door, 60)
    challenge = bench.request_challenge(door, speed=None)
    assert_denied(bench, door, new_frame(tool, "ecu_b"), MOVING)
    bench.send_speed(door, 0)
    bench.inject(protect(bench.key, 1, challenge=challenge))
    door.tick()
    assert door.io["lock_command"] == UNLOCKED
    assert door.events == [MOVING]
    assert_door_works(bench, tool, door)


def test_denied_update_keeps_waiting_operation(bench: Bench, tool: KeyTool) -> None:
    """SWR-036：待っているキーの操作は、断ったあとも続く。"""
    key = bench.start("ecu_a")
    bench.set_speed(key, 60)
    key.send("set key_input 1")
    key.tick()
    assert_denied(bench, key, new_frame(tool, "ecu_a"), MOVING)
    value = secrets.token_bytes(8)
    bench.inject(protect(bench.key, 1, value, message="UnlockChallenge"), "UnlockChallenge")
    key.tick()
    unprotect(bench.key, dict(bench.frames())["UnlockCmd"], "UnlockCmd", value)
    assert key.events == [MOVING]
    assert update(bench, tool, key, secrets.token_bytes(16))


def test_denied_update_keeps_lock_and_timer(bench: Bench, tool: KeyTool, door: Ecu) -> None:
    """SWR-036：解錠して10秒を数えている間に断っても、元の時刻に施錠する。"""
    bench.unlock(door, 1)
    door.tick(500)
    bench.set_speed(door, 60)
    assert_denied(bench, door, new_frame(tool, "ecu_b"), MOVING)
    door.tick(496)  # 500 + 3（車速に2、更新に1）+ 496 = 999
    assert door.io["lock_command"] == UNLOCKED
    door.tick()
    assert door.io["lock_command"] == LOCKED
    assert_door_works(bench, tool, door)


def test_denied_update_keeps_speed_challenge(bench: Bench, tool: KeyTool, door: Ecu) -> None:
    """SWR-036：ecu_b が出した車速の問いは、断ったあとも有効。"""
    bench.set_speed(door, 60)
    challenge = bench.request_speed_challenge(door)
    assert_denied(bench, door, new_frame(tool, "ecu_b"), MOVING)
    bench.inject(bench.speed_frame(challenge, 0), "VehicleSpeed")
    door.tick()
    assert door.speed_events == []
    assert exchange(bench, door, new_frame(tool, "ecu_b")) is not None  # 届いた「停車中」で替わる


def test_denied_update_keeps_waiting_speed(bench: Bench, tool: KeyTool) -> None:
    """SWR-036：ecu_a は、断ったあとも、車速の問いを待ち続けて答える。"""
    key = bench.start("ecu_a")
    bench.set_speed(key, 60)
    next_period(key)
    assert_denied(bench, key, new_frame(tool, "ecu_a"), MOVING)
    value = secrets.token_bytes(8)
    bench.inject(protect(bench.speed_key, 1, value, message="SpeedChallenge"), "SpeedChallenge")
    key.tick()
    answer = dict(bench.frames(speed=True))["VehicleSpeed"]
    assert unprotect(bench.speed_key, answer, "VehicleSpeed", value)[1][0] == 60
    assert key.speed_events == []
    assert update(bench, tool, key, secrets.token_bytes(16))


# ---- 攻撃 ----


@pytest.mark.parametrize("target", ECUS)
def test_denied_update_cannot_be_replayed(
    bench: Bench, tool: KeyTool, ecus: dict[str, Ecu], target: str
) -> None:
    """TS-007：走行中に断られた更新を録っておき、停車してから流す。"""
    frame = new_frame(tool, target)
    bench.set_speed(ecus[target], 60)
    assert_denied(bench, ecus[target], frame, MOVING)
    bench.set_speed(ecus[target], 0)
    assert_denied(bench, ecus[target], frame, "FRESHNESS_FAILED")
    assert_unlocks_and_relocks(ecus["ecu_a"], ecus["ecu_b"])
    assert_both_work(bench, tool, ecus)


@pytest.mark.parametrize("target", ECUS)
def test_attacks_while_moving_keep_their_reason(
    bench: Bench, tool: KeyTool, ecus: dict[str, Ecu], target: str
) -> None:
    """TS-007：偽の鍵・改ざん・再送・決まりにない中身は、走行中でも、今と同じ理由で断る。"""
    ecu = ecus[target]
    recorded = new_frame(tool, target)
    bench.set_speed(ecu, 0)
    assert exchange(bench, ecu, recorded) is not None
    bench.set_speed(ecu, 60)
    attacks = [
        (recorded, "FRESHNESS_FAILED"),
        *bad_updates(bench, target).values(),
        *(
            (tool.frame(target, payload), "PAYLOAD_INVALID")
            for payload in undefined_payloads(bench, target).values()
        ),
    ]
    for frame, reason in attacks:
        assert_denied(bench, ecu, frame, reason)
    bench.set_speed(ecu, 60)
    assert_denied(bench, ecu, new_frame(tool, target), MOVING)  # まだ走行中だった
    ecus["ecu_b"].tick()  # ecu_a だけを長く進めたので、たまった車速の合図を先に読ませる
    assert_both_work(bench, tool, ecus)


def test_unlock_key_cannot_make_speed(bench: Bench, tool: KeyTool, door: Ecu) -> None:
    """TS-008：解錠用の鍵が漏れても、「停車中」を偽って、鍵を替えたり解錠したりできない。"""
    challenge = bench.request_speed_challenge(door)
    fake = protect(bench.key, 500, bytes(8), message="VehicleSpeed", challenge=challenge)
    bench.inject(fake, "VehicleSpeed")
    bench.inject(protect(bench.key, 500, START_PAYLOAD, message="SpeedStart"), "SpeedStart")
    door.tick()
    assert door.speed_events == ["AUTH_FAILED", "AUTH_FAILED"]
    assert_denied(bench, door, new_frame(tool, "ecu_b"), SPEED_UNKNOWN)
    bench.unlock(door, 1, speed=None)
    assert door.io["lock_command"] == LOCKED
    assert door.denials == [UNLOCK_SPEED_UNKNOWN]
    assert_door_works(bench, tool, door)


def test_unlock_key_cannot_make_speed_challenge(bench: Bench, tool: KeyTool) -> None:
    """TS-008：解錠用の鍵で作った車速の問いには、ecu_a は答えない。"""
    key = bench.start("ecu_a")
    next_period(key)
    bench.sent()
    value = secrets.token_bytes(8)
    bench.inject(protect(bench.key, 500, value, message="SpeedChallenge"), "SpeedChallenge")
    key.tick()
    assert key.speed_events == ["AUTH_FAILED"]
    assert bench.sent(speed=True) == []
    bench.inject(protect(bench.speed_key, 1, value, message="SpeedChallenge"), "SpeedChallenge")
    key.tick()
    assert bench.sent(speed=True) == ["VehicleSpeed"]
    assert update(bench, tool, key, secrets.token_bytes(16))


# ---- 片方だけ替わった間も、車速が届く ----


@pytest.mark.parametrize("first", ECUS)
def test_speed_flows_between_updates(bench: Bench, tool: KeyTool, ecus: dict[str, Ecu], first: str) -> None:
    """SYS-006：片方だけ鍵を替えて時間がたっても、車速が届き、もう片方も替えられる。"""
    other = next(name for name in ECUS if name != first)
    new_key = secrets.token_bytes(16)
    assert update(bench, tool, ecus[first], new_key)
    run(ecus, 100)
    press_and_unlock(ecus["ecu_a"], ecus["ecu_b"])
    assert ecus["ecu_b"].io["lock_command"] == LOCKED
    assert [ecu.speed_events for ecu in ecus.values()] == [[], []]
    assert update(bench, tool, ecus[other], new_key)
    press_and_unlock(ecus["ecu_a"], ecus["ecu_b"])
    assert ecus["ecu_b"].io["lock_command"] == UNLOCKED


def test_resend_after_lost_status(bench: Bench, tool: KeyTool, ecus: dict[str, Ecu]) -> None:
    """SWR-035・SWR-036：ecu_b は替わったが返事だけが届かないとき、時間がたっても、送り直しに返事が来る。"""
    new_key = secrets.token_bytes(16)
    ecus["ecu_a"].send("set vehicle_speed 0")
    bench.set_speed(ecus["ecu_b"])
    assert exchange(bench, ecus["ecu_b"], tool.frame("ecu_b", update_payload(new_key))) is not None  # 捨てる
    run(ecus, 100)
    assert exchange(bench, ecus["ecu_b"], tool.frame("ecu_b", update_payload(new_key))) is not None
    assert ecus["ecu_b"].events == ["KEY_UPDATED", "KEY_UPDATED"]
    assert update(bench, tool, ecus["ecu_a"], new_key)
    press_and_unlock(ecus["ecu_a"], ecus["ecu_b"])
    assert ecus["ecu_b"].io["lock_command"] == UNLOCKED


@pytest.mark.parametrize(("waited", "in_time"), [(46, True), (47, False)])
def test_speed_before_update_is_still_used(
    bench: Bench, tool: KeyTool, door: Ecu, waited: int, in_time: bool
) -> None:
    """SWR-033・SWR-042：鍵を替えても、受け取り済みの車速は、500 ms になるまで解錠に使う。"""
    new_key = secrets.token_bytes(16)
    bench.set_speed(door, 0)
    assert exchange(bench, door, tool.frame("ecu_b", update_payload(new_key))) is not None
    bench.key = new_key
    door.tick(waited)
    bench.unlock(door, 1, speed=None)  # 1 + waited + 2 = 49 か 50 周期目に決める
    assert door.io["lock_command"] == (UNLOCKED if in_time else LOCKED)
    assert door.denials == ([] if in_time else [UNLOCK_SPEED_UNKNOWN])


# ---- 整備：CAN からは替えられなくなったときに、鍵を書き直す ----


def replace_ecu_a(bench: Bench, ecus: dict[str, Ecu]) -> dict[str, Ecu]:
    """ecu_a を、前と同じ鍵だけを書いた新品に取り替える（カウンターがない）。"""
    ecus["ecu_a"].stop()
    for path in bench.nvm["ecu_a"].iterdir():
        path.unlink()
    return {**ecus, "ecu_a": bench.start("ecu_a")}


def stop_all(ecus: dict[str, Ecu]) -> None:
    for ecu in ecus.values():
        ecu.stop()


def test_new_ecu_a_blocks_update_until_maintenance(bench: Bench, tool: KeyTool, ecus: dict[str, Ecu]) -> None:
    """ecu_a を取り替えると、ecu_b に車速が届かず、CAN からは鍵を替えられない。整備の手順で直る。"""
    run(ecus, 100)
    ecus = replace_ecu_a(bench, ecus)
    ecus["ecu_b"].tick(50)  # 前の車速が古くなる
    assert not update(bench, tool, ecus["ecu_b"], secrets.token_bytes(16))
    assert "FRESHNESS_FAILED" in ecus["ecu_b"].speed_events
    assert ecus["ecu_b"].events == [SPEED_UNKNOWN]
    stop_all(ecus)
    for _ in renew_keys(bench):
        pass
    ecus = {"ecu_a": bench.start("ecu_a"), "ecu_b": door_closed(bench)}
    assert_unlocks_and_relocks(ecus["ecu_a"], ecus["ecu_b"])
    tool.speed_key = bench.speed_key
    assert_both_work(bench, tool, ecus)
    assert [ecu.speed_events for ecu in ecus.values()] == [[], []]


def record(bench: Bench, ecus: dict[str, Ecu]) -> dict[str, bytes]:
    """解錠と車速の、6種類のフレームを録る。"""
    bench.frames()
    press_and_unlock(ecus["ecu_a"], ecus["ecu_b"])
    assert ecus["ecu_b"].io["lock_command"] == UNLOCKED
    frames = dict(bench.frames(speed=None))
    assert set(frames) == {
        "UnlockStart",
        "UnlockChallenge",
        "UnlockCmd",
        "SpeedStart",
        "SpeedChallenge",
        "VehicleSpeed",
    }
    return frames


def wait_for_challenges(bench: Bench, key: Ecu) -> None:
    """ecu_a を、解錠と車速の両方の問いを待っているところまで進める。"""
    key.tick(SPEED_PERIOD_TICKS - 1)
    key.send("set key_input 1")
    key.tick()
    assert {name for name, _ in bench.frames(speed=None)} == {"SpeedStart", "UnlockStart"}


def test_old_frames_fail_after_maintenance(bench: Bench, ecus: dict[str, Ecu]) -> None:
    """TS-006・TS-008：整備の前に録ったフレームは、カウンターを消したあとも、認証で断る。"""
    for _ in range(3):  # 整備のあとのカウンターより新しいフレームにする。古いと、認証の前に断られる
        old = record(bench, ecus)
    stop_all(ecus)
    for _ in renew_keys(bench):
        pass

    key = bench.start("ecu_a")
    wait_for_challenges(bench, key)
    for name in ("UnlockChallenge", "SpeedChallenge"):
        bench.inject(old[name], name)
    key.tick()
    assert (key.events, key.speed_events) == (["AUTH_FAILED"], ["AUTH_FAILED"])
    assert bench.frames(speed=None) == []
    key.stop()

    door = door_closed(bench)
    bench.request_speed_challenge(door)
    bench.request_challenge(door, speed=None)
    before = len(door.event_log)
    for name in ("SpeedStart", "UnlockStart", "VehicleSpeed", "UnlockCmd"):
        bench.inject(old[name], name)
    door.tick()
    assert [event for event, _ in door.event_log[before:]] == ["AUTH_FAILED"] * 4
    assert door.io["lock_command"] == LOCKED
    bench.unlock(door, 1001)
    assert door.io["lock_command"] == UNLOCKED


def test_old_update_fails_after_lost_counters(bench: Bench, tool: KeyTool, ecus: dict[str, Ecu]) -> None:
    """TS-007：カウンターがなくなった ecu_b を整備したあと、録っておいた更新で、漏れた鍵へ戻せない。"""
    door = ecus["ecu_b"]
    old = new_frame(tool, "ecu_b")  # この中の鍵が、あとで漏れたとする
    bench.set_speed(door)
    assert exchange(bench, door, old) is not None
    assert update(bench, tool, door, secrets.token_bytes(16))
    stop_all(ecus)
    for path in bench.nvm["ecu_b"].iterdir():
        path.unlink()
    for _ in renew_keys(bench):
        pass
    tool.speed_key = bench.speed_key

    door = door_closed(bench)
    bench.set_speed(door)
    assert_denied(bench, door, old, "AUTH_FAILED")
    assert_door_works(bench, tool, door)


def test_interrupted_maintenance_is_safe(bench: Bench, tool: KeyTool, ecus: dict[str, Ecu]) -> None:
    """手順をどこで止めて起動しても、録った昔のフレームは通らない。やり直すと直る。"""
    cut = 0
    finished = False
    while not finished:
        cut += 1
        old = record(bench, ecus)
        stop_all(ecus)
        steps = renew_keys(bench)
        written = [name for _, name in zip(range(cut), steps, strict=False)]
        finished = len(written) < cut

        key, door = bench.start("ecu_a"), door_closed(bench)
        wait_for_challenges(bench, key)
        for name, frame in old.items():
            bench.inject(frame, name)
        key.tick()
        door.tick(2)
        assert door.io["lock_command"] == LOCKED, written
        sent = {name for name, _ in bench.frames(speed=None)}
        assert not sent & {"UnlockCmd", "VehicleSpeed"}, written
        stop_all({"ecu_a": key, "ecu_b": door})

        for _ in renew_keys(bench):
            pass
        ecus = {"ecu_a": bench.start("ecu_a"), "ecu_b": door_closed(bench)}
        assert_unlocks_and_relocks(ecus["ecu_a"], ecus["ecu_b"])
    assert cut > 14  # 鍵6つと、カウンターの書き込みごとに止めた
    tool.speed_key = bench.speed_key
    assert_both_work(bench, tool, ecus)
