"""走行中の解錠を断る（SYS-007、SWR-040〜SWR-043）と、車速の3つのメッセージへの攻撃（TS-008）。

テストの一覧：docs/test-plans/DTE-18.md。1 tick は 10 ms。
5 km/h・200 ms・500 ms は、設定から読まずに、ここに数で書く（設定を変えたら気づくため）。
走行中の攻撃は、直後の解錠の要求が MOVING で断られることを見る（SPEED_UNKNOWN なら、
攻撃を断ったのか、車速が古くなっただけなのかを見分けられない）。
"""

import itertools
import secrets

import pytest
from conftest import START_PAYLOAD, Bench, Ecu, press_and_unlock, protect, share_speed, unprotect

LOCKED, UNLOCKED = 0, 1
MOVING, SPEED_UNKNOWN = 1, 2
UNKNOWN_SPEED = 254
CAN_FD_LENGTHS = [0, 8, 24, 48, 64]
COUNTERS = itertools.count(1)  # 試験が送る UnlockCmd のカウンター

BAD_NAMES = [
    "カウンターの改ざん",
    "暗号文の改ざん",
    "タグの改ざん",
    "なりすまし",
    "大きなカウンター",
    *(f"長さ {n}" for n in CAN_FD_LENGTHS),
]


@pytest.fixture
def key(bench: Bench) -> Ecu:
    return bench.start("ecu_a")


def bad_frame(bench: Bench, name: str, message: str, payload: bytes, extra: bytes = b"") -> tuple[bytes, str]:
    """鍵を知らない攻撃者のフレームと、断る理由。"""
    if name in ("なりすまし", "大きなカウンター"):
        counter = 500 if name == "なりすまし" else 2**64 - 1
        fake = protect(secrets.token_bytes(16), counter, payload, message=message, challenge=extra)
        return fake, "AUTH_FAILED"
    frame = bytearray(protect(bench.key_for(message), 500, payload, message=message, challenge=extra))
    if name.startswith("長さ"):
        return bytes(frame.ljust(64, b"\0")[: int(name.split()[1])]), "LENGTH_INVALID"
    frame[{"カウンターの改ざん": 0, "暗号文の改ざん": 8, "タグの改ざん": 31}[name]] ^= 0x01
    return bytes(frame), "AUTH_FAILED"


def drive(bench: Bench, door: Ecu, kmh: int = 60) -> None:
    """正規の手順で走行中にする。"""
    bench.send_speed(door, kmh)
    door.tick()


def assert_denied(bench: Bench, door: Ecu, reason: int) -> None:
    """正規の解錠の要求が、この理由で1回だけ断られる。2周期進む。"""
    before = len(door.denials)
    bench.unlock(door, next(COUNTERS), speed=None)
    assert door.io["lock_command"] == LOCKED
    assert door.denials[before:] == [reason]


def assert_unlocks_when_stopped(bench: Bench, door: Ecu) -> None:
    bench.unlock(door, next(COUNTERS))
    assert door.io["lock_command"] == UNLOCKED


# ---- 走行中の解錠を断る ----


@pytest.mark.parametrize("kmh", [0, 4])
def test_unlock_when_stopped(bench: Bench, door: Ecu, kmh: int) -> None:
    """SYS-007：5 km/h 未満は、停車とみなして解錠する。"""
    bench.unlock(door, next(COUNTERS), speed=kmh)
    assert door.io["lock_command"] == UNLOCKED
    assert door.denials == []
    assert door.events == []


@pytest.mark.parametrize("kmh", [5, 250])
def test_unlock_is_denied_when_moving(bench: Bench, door: Ecu, kmh: int) -> None:
    """SYS-007・SWR-043：5 km/h 以上は断り、理由を1回出す。停車すれば解錠できる。"""
    drive(bench, door, kmh)
    assert_denied(bench, door, MOVING)
    assert door.events == []
    assert_unlocks_when_stopped(bench, door)


def test_denied_request_does_not_extend_timer(bench: Bench, door: Ecu) -> None:
    """SWR-043：解錠中に走り出し、もう一度頼んでも、最初の解錠から10秒で施錠する。"""
    assert_unlocks_when_stopped(bench, door)
    door.tick(500)
    bench.send_speed(door, 60)
    bench.unlock(door, next(COUNTERS), speed=None)
    assert door.denials == [MOVING]
    door.tick(496)  # 500 + 1 + 2 + 496 = 999
    assert door.io["lock_command"] == UNLOCKED
    door.tick()
    assert door.io["lock_command"] == LOCKED


def test_denied_request_is_not_replayed_after_stop(bench: Bench, door: Ecu) -> None:
    """SWR-043：走行中に断った要求を、停車してから実行しない。"""
    drive(bench, door)
    assert_denied(bench, door, MOVING)
    drive(bench, door, 0)
    door.tick(30)
    assert door.io["lock_command"] == LOCKED
    assert_unlocks_when_stopped(bench, door)


@pytest.mark.parametrize("speed_first", [True, False])
def test_uses_speed_of_same_tick(bench: Bench, door: Ecu, speed_first: bool) -> None:
    """SWR-043：同じ周期に車速と要求が届いたら、届いた順によらず、新しい車速で決める。"""
    for kmh, expected in ((60, LOCKED), (0, UNLOCKED)):
        drive(bench, door, 60 - kmh)
        speed = bench.speed_frame(bench.request_speed_challenge(door), kmh)
        command = protect(bench.key, next(COUNTERS), challenge=bench.request_challenge(door, speed=None))
        frames = [(speed, "VehicleSpeed"), (command, "UnlockCmd")]
        for frame, name in frames if speed_first else reversed(frames):
            bench.inject(frame, name)
        door.tick()
        assert door.io["lock_command"] == expected
    assert door.denials == [MOVING]


def test_two_ecus_moving_then_stopped(bench: Bench, door: Ecu, key: Ecu) -> None:
    """SYS-007：2つの ECU をつなぎ、走行中のキー操作は断り、停車すると解錠する。"""
    press_and_unlock(key, door, 60)
    assert door.io["lock_command"] == LOCKED
    assert door.denials == [MOVING]
    press_and_unlock(key, door, 0)
    assert door.io["lock_command"] == UNLOCKED
    assert door.denials == [MOVING]
    assert (key.event_log, door.event_log) == ([], [])


# ---- 届かない・古い・範囲外 ----


def test_unlock_needs_speed(bench: Bench, door: Ecu) -> None:
    """SWR-042：起動のあと、車速が一度も届かなければ断る。"""
    assert_denied(bench, door, SPEED_UNKNOWN)
    assert_unlocks_when_stopped(bench, door)


@pytest.mark.parametrize(("waited", "in_time"), [(47, True), (48, False)])
def test_speed_age_window_is_500ms(bench: Bench, door: Ecu, waited: int, in_time: bool) -> None:
    """SWR-042：最後の受信から 490 ms は使い、500 ms は使わない。

    200 ms ごとの車速が2回続けて届かないと、3回目を待つ間に切れる、という場面でもある。
    """
    drive(bench, door, 0)
    door.tick(waited)
    bench.unlock(door, next(COUNTERS), speed=None)  # 2周期目に決める
    assert door.io["lock_command"] == (UNLOCKED if in_time else LOCKED)
    assert door.denials == ([] if in_time else [SPEED_UNKNOWN])
    assert_unlocks_when_stopped(bench, door)


def test_one_lost_speed_is_tolerated(bench: Bench, door: Ecu) -> None:
    """SWR-042：200 ms ごとの車速が1回おきに届かなくても（400 ms 空いても）、ずっと解錠できる。"""
    for _ in range(4):
        drive(bench, door, 0)
        for _ in range(3):
            door.tick(10)
            bench.unlock(door, next(COUNTERS), speed=None)
            assert door.io["lock_command"] == UNLOCKED
        door.tick(2)  # 受け取ってから 38 周期。次に受け取るのは 40 周期目
    assert door.denials == []
    assert door.event_log == []


@pytest.mark.parametrize("value", [251, 253, 255])
def test_undefined_speed_becomes_unknown(bench: Bench, door: Ecu, value: int) -> None:
    """SWR-042：認証に通った範囲外の値では、前の「停車中」を使い続けない。"""
    drive(bench, door, 0)
    drive(bench, door, value)
    assert door.speed_events == ["PAYLOAD_INVALID"]
    assert_denied(bench, door, SPEED_UNKNOWN)
    assert_unlocks_when_stopped(bench, door)


def test_received_unknown_speed_denies_unlock(bench: Bench, door: Ecu) -> None:
    """SWR-042：「分からない」が届いたら、前の「停車中」を使い続けない。誤りではないので記録しない。"""
    drive(bench, door, 0)
    drive(bench, door, UNKNOWN_SPEED)
    assert door.speed_events == []
    assert_denied(bench, door, SPEED_UNKNOWN)
    assert_unlocks_when_stopped(bench, door)


@pytest.mark.parametrize("value", ["abc", "-1", "251", "255", "256", "4294967296", ""])
def test_invalid_speed_input_denies_unlock(bench: Bench, door: Ecu, key: Ecu, value: str) -> None:
    """SWR-040：読めない・範囲外の入力が来たら、前の「停車中」でなく「分からない」を送る。"""
    share_speed(key, door)
    bench.sent()
    share_speed(key, door, value)
    assert key.event_log == [("IO_INVALID", "vehicle_speed")]
    frames = dict(bench.frames(speed=True))
    challenge = unprotect(bench.speed_key, frames["SpeedChallenge"], "SpeedChallenge")[1]
    payload = unprotect(bench.speed_key, frames["VehicleSpeed"], "VehicleSpeed", challenge)[1]
    assert payload == bytes([UNKNOWN_SPEED]) + bytes(7)
    key.send("set key_input 1")
    for ecu in (key, door, key, door):
        ecu.tick()
    assert door.io["lock_command"] == LOCKED
    assert door.denials == [SPEED_UNKNOWN]
    press_and_unlock(key, door)
    assert door.io["lock_command"] == UNLOCKED


def test_speed_is_sent_every_200ms(bench: Bench, door: Ecu, key: Ecu) -> None:
    """SWR-040：入力がなくても、200 ms ごとに送る。起動のあとの値は「分からない」。"""
    key.tick(20)
    for _ in range(3):
        assert bench.sent(speed=True) == ["SpeedStart"]
        door.tick()
        key.tick()
        frames = bench.frames(speed=True)
        assert [name for name, _ in frames] == ["SpeedChallenge", "VehicleSpeed"]
        challenge = unprotect(bench.speed_key, frames[0][1], "SpeedChallenge")[1]
        payload = unprotect(bench.speed_key, frames[1][1], "VehicleSpeed", challenge)[1]
        assert payload[0] == UNKNOWN_SPEED
        key.tick(18)
        assert bench.sent(speed=True) == []
        key.tick()
    assert key.event_log == []


# ---- 車速（VehicleSpeed）への攻撃 ----


def test_speed_replay(bench: Bench, door: Ecu) -> None:
    """TS-008：録っておいた「停車中」を、走行中に再送する。"""
    recorded = bench.send_speed(door, 0)
    door.tick()
    drive(bench, door)
    bench.inject(recorded, "VehicleSpeed")
    assert_denied(bench, door, MOVING)
    assert door.speed_events == ["FRESHNESS_FAILED"]
    assert_unlocks_when_stopped(bench, door)


@pytest.mark.parametrize("new_challenge", [False, True])
def test_held_speed_is_rejected_later(bench: Bench, door: Ecu, new_challenge: bool) -> None:
    """TS-008：一度も届いていない本物の「停車中」を、走行中に流す。カウンターは、どの正規の値より新しい。"""
    challenge = bench.request_speed_challenge(door)
    held = protect(bench.speed_key, 10000, bytes(8), message="VehicleSpeed", challenge=challenge)
    drive(bench, door)
    current = bench.request_speed_challenge(door) if new_challenge else b""
    bench.inject(held, "VehicleSpeed")
    assert_denied(bench, door, MOVING)
    assert door.speed_events == ["AUTH_FAILED" if new_challenge else "CHALLENGE_MISSING"]
    if new_challenge:  # 断ったあとも、同じ問いへの正規の答えは通る
        bench.inject(bench.speed_frame(current, 0), "VehicleSpeed")
        door.tick()
        assert len(door.speed_events) == 1
    assert_unlocks_when_stopped(bench, door)


@pytest.mark.parametrize(("waited", "in_time"), [(18, True), (19, False)])
def test_speed_challenge_window_is_200ms(bench: Bench, door: Ecu, waited: int, in_time: bool) -> None:
    """SWR-041：問いへの答えは、190 ms は通り、200 ms は断る。"""
    frame = bench.speed_frame(bench.request_speed_challenge(door), 0)
    door.tick(waited)
    bench.inject(frame, "VehicleSpeed")
    bench.unlock(door, next(COUNTERS), speed=None)
    assert door.io["lock_command"] == (UNLOCKED if in_time else LOCKED)
    assert door.speed_events == ([] if in_time else ["CHALLENGE_MISSING"])
    assert door.denials == ([] if in_time else [SPEED_UNKNOWN])
    assert_unlocks_when_stopped(bench, door)


@pytest.mark.parametrize("name", [*BAD_NAMES, "平文"])
def test_speed_attacks(bench: Bench, door: Ecu, name: str) -> None:
    """TS-008：改ざん・なりすまし・長さ違い・平文。問いが有効な間に流し、認証まで進めて断らせる。"""
    drive(bench, door)
    challenge = bench.request_speed_challenge(door)
    if name == "平文":
        frame, event = bytes(8), "LENGTH_INVALID"
    else:
        frame, event = bad_frame(bench, name, "VehicleSpeed", bytes(8), challenge)
    bench.inject(frame, "VehicleSpeed")
    assert_denied(bench, door, MOVING)
    assert door.speed_events == [event]
    assert_unlocks_when_stopped(bench, door)


@pytest.mark.parametrize("active", [False, True])
@pytest.mark.parametrize("kind", ["なし", "全部0", "使い終わった値"])
def test_speed_without_challenge(bench: Bench, door: Ecu, kind: str, active: bool) -> None:
    """SWR-041：有効な問いに答えていない、鍵の正しい「停車中」を流す。"""
    used = bench.request_speed_challenge(door)
    bench.inject(bench.speed_frame(used, 60), "VehicleSpeed")
    door.tick()
    if active:
        bench.request_speed_challenge(door)
    challenge = {"なし": b"", "全部0": bytes(8), "使い終わった値": used}[kind]
    bench.inject(bench.speed_frame(challenge, 0), "VehicleSpeed")
    assert_denied(bench, door, MOVING)
    assert door.speed_events == ["AUTH_FAILED" if active else "CHALLENGE_MISSING"]
    assert_unlocks_when_stopped(bench, door)


@pytest.mark.parametrize("extra", ["解錠の問い", "車速の問い"])
@pytest.mark.parametrize("made_for", ["UnlockCmd", "VehicleSpeed"])
def test_unlock_frame_is_not_speed(bench: Bench, door: Ecu, made_for: str, extra: str) -> None:
    """TS-008：解錠の要求（中身は 1）を「1 km/h」として通す・解錠の問いを車速の答えに使う。

    鍵が違うだけで断られると、番号と問いの取り違えを確かめられないので、流す先の鍵で作る。
    """
    drive(bench, door)
    speed_challenge = bench.request_speed_challenge(door)
    unlock_challenge = bench.request_challenge(door, speed=None)
    challenge = unlock_challenge if extra == "解錠の問い" else speed_challenge
    bench.inject(protect(bench.speed_key, 500, message=made_for, challenge=challenge), "VehicleSpeed")
    if (made_for, extra) == ("VehicleSpeed", "車速の問い"):  # 正しい組み合わせだけが通る
        bench.unlock(door, next(COUNTERS), speed=None)
        assert door.io["lock_command"] == UNLOCKED
        assert door.speed_events == []
        return
    assert_denied(bench, door, MOVING)
    assert door.speed_events == ["AUTH_FAILED"]
    assert_unlocks_when_stopped(bench, door)


@pytest.mark.parametrize(
    ("made_for", "extra"),
    [("VehicleSpeed", "車速の問い"), ("VehicleSpeed", "解錠の問い"), ("UnlockCmd", "車速の問い")],
)
def test_speed_frame_is_not_unlock(bench: Bench, door: Ecu, made_for: str, extra: str) -> None:
    """TS-008：停車中に、「1 km/h」の車速を解錠の要求（中身は 1）として通す・車速の問いを解錠に使う。"""
    drive(bench, door, 0)
    speed_challenge = bench.request_speed_challenge(door)
    unlock_challenge = bench.request_challenge(door, speed=None)
    challenge = unlock_challenge if extra == "解錠の問い" else speed_challenge
    bench.inject(protect(bench.key, 100, message=made_for, challenge=challenge), "UnlockCmd")
    door.tick()
    assert door.io["lock_command"] == LOCKED
    assert door.events == ["AUTH_FAILED"]
    assert door.denials == []
    assert_unlocks_when_stopped(bench, door)


@pytest.mark.parametrize(("waited", "result", "denials"), [(5, UNLOCKED, []), (6, LOCKED, [SPEED_UNKNOWN])])
def test_rejected_speed_does_not_refresh_age(
    bench: Bench, door: Ecu, waited: int, result: int, denials: list[int]
) -> None:
    """SWR-042：断ったフレームは、前に受け取った車速も、その古さも変えない。"""
    recorded = bench.send_speed(door, 0)
    door.tick()  # ここで受け取る
    door.tick(39)
    challenge = bench.request_speed_challenge(door)
    bad, _ = bad_frame(bench, "タグの改ざん", "VehicleSpeed", bytes([60]) + bytes(7), challenge)
    bench.inject(bad, "VehicleSpeed")
    bench.inject(recorded, "VehicleSpeed")
    door.tick(2)
    assert door.speed_events == ["AUTH_FAILED", "FRESHNESS_FAILED"]
    door.tick(waited)
    bench.unlock(door, next(COUNTERS), speed=None)  # 39 + 1 + 2 + 5 + 2 = 49 周期目に決める
    assert door.io["lock_command"] == result
    assert door.denials == denials
    assert_unlocks_when_stopped(bench, door)


def test_unsaved_speed_is_not_used(bench: Bench, door: Ecu) -> None:
    """SWR-042：カウンターを保存できなければ、車速も渡さない。保存できるようになれば、また使う。"""
    drive(bench, door)
    counter = bench.nvm["ecu_b"] / f"counter_ecu_b_{0x140}.bin"
    saved = counter.rename(counter.with_suffix(".saved"))
    counter.mkdir()  # ファイルの代わりのフォルダ。コンテナは root なので、権限では失敗させられない
    drive(bench, door, 0)
    assert_denied(bench, door, MOVING)
    assert door.speed_events == ["NVM_WRITE_FAILED"]
    counter.rmdir()
    saved.rename(counter)
    assert_unlocks_when_stopped(bench, door)


def test_speed_replay_after_restart(bench: Bench, door: Ecu) -> None:
    """TS-008：電源を入れ直すと「分からない」から始まり、録っておいた「停車中」も通らない。"""
    recorded = bench.send_speed(door, 0)
    door.tick()
    door.kill()
    restarted = bench.start("ecu_b")
    restarted.send("set door_state 0")
    bench.inject(recorded, "VehicleSpeed")
    assert_denied(bench, restarted, SPEED_UNKNOWN)
    assert restarted.speed_events == ["FRESHNESS_FAILED"]
    assert_unlocks_when_stopped(bench, restarted)


def test_speed_flood(bench: Bench, door: Ecu) -> None:
    """TS-008：車速と開始の合図へのでたらめを大量に流しても、車速は変わらず、あとの正規の車速が通る。"""
    drive(bench, door)
    bench.request_speed_challenge(door)
    rounds = 100
    for _ in range(rounds):
        bench.inject(secrets.token_bytes(32), "VehicleSpeed")
        bench.inject(secrets.token_bytes(32), "SpeedStart")
    door.tick(5)  # 1周期に読むのは64個まで
    assert len(door.speed_events) == 2 * rounds
    assert "CHALLENGE_MISSING" not in door.speed_events  # 問いが有効な間に、認証まで進めて断っている
    assert_denied(bench, door, MOVING)
    assert_unlocks_when_stopped(bench, door)


def test_speed_other_frame_kinds(bench: Bench, door: Ecu) -> None:
    """TS-008：従来の CAN のフレームと、拡張 ID のフレームは読まない。"""
    drive(bench, door)
    challenge = bench.request_speed_challenge(door)
    bench.inject(bytes(8), "VehicleSpeed", fd=False)
    bench.inject(bench.speed_frame(challenge, 0), "VehicleSpeed", extended=True)
    bench.inject(bench.speed_start_frame(), "SpeedStart", extended=True)
    assert_denied(bench, door, MOVING)
    assert door.speed_events == []
    assert_unlocks_when_stopped(bench, door)


# ---- 開始の合図（SpeedStart）への攻撃：ecu_b は問いを送らない ----


@pytest.mark.parametrize("name", BAD_NAMES)
def test_speed_start_attacks(bench: Bench, door: Ecu, name: str) -> None:
    """TS-008：断った合図では、問いを出さず、有効な問いも変えない。"""
    challenge = bench.request_speed_challenge(door)
    frame, event = bad_frame(bench, name, "SpeedStart", START_PAYLOAD)
    bench.inject(frame, "SpeedStart")
    door.tick()
    assert door.speed_events == [event]
    assert bench.sent(speed=True) == []
    bench.inject(bench.speed_frame(challenge, 0), "VehicleSpeed")
    bench.unlock(door, next(COUNTERS), speed=None)
    assert door.io["lock_command"] == UNLOCKED


def test_speed_start_replay(bench: Bench, door: Ecu) -> None:
    """TS-008：録った合図の再送。"""
    frame = bench.speed_start_frame()
    for expected in (["SpeedChallenge"], []):
        bench.inject(frame, "SpeedStart")
        door.tick()
        assert bench.sent(speed=True) == expected
    assert door.speed_events == ["FRESHNESS_FAILED"]
    assert_unlocks_when_stopped(bench, door)


def test_speed_start_undefined_payload(bench: Bench, door: Ecu) -> None:
    """TS-008：認証に通っても、中身が全部 0 でなければ、問いを出さない。"""
    frame = protect(bench.speed_key, 1, bytes(7) + b"\x01", message="SpeedStart")
    bench.inject(frame, "SpeedStart")
    door.tick()
    assert door.speed_events == ["PAYLOAD_INVALID"]
    assert bench.sent(speed=True) == []
    bench.speed_counter = 1
    assert_unlocks_when_stopped(bench, door)


def test_held_speed_start_gives_no_speed(bench: Bench, door: Ecu) -> None:
    """TS-008：一度も届いていない合図をあとで流すと問いは出るが、それだけでは車速は決まらない。"""
    held = bench.speed_start_frame()
    door.tick(100)
    bench.inject(held, "SpeedStart")
    door.tick()
    assert bench.sent(speed=True) == ["SpeedChallenge"]
    assert_denied(bench, door, SPEED_UNKNOWN)
    assert_unlocks_when_stopped(bench, door)


# ---- 問い（SpeedChallenge）への攻撃：ecu_a は答えない ----


def next_period(ecu_a: Ecu) -> None:
    ecu_a.tick(20 - ecu_a.now % 20)


def assert_answers(bench: Bench, key: Ecu, counter: int, kmh: int) -> None:
    """正規の問いには、今の車速を答える。"""
    value = secrets.token_bytes(8)
    bench.inject(protect(bench.speed_key, counter, value, message="SpeedChallenge"), "SpeedChallenge")
    key.tick()
    ((name, frame),) = bench.frames(speed=True)
    assert name == "VehicleSpeed"
    assert unprotect(bench.speed_key, frame, name, value)[1] == bytes([kmh]) + bytes(7)


@pytest.mark.parametrize("name", BAD_NAMES)
def test_speed_challenge_attacks(bench: Bench, key: Ecu, name: str) -> None:
    """TS-008：待っている間に、改ざん・なりすまし・長さ違いの問いが届いても答えない。"""
    key.send("set vehicle_speed 7")
    next_period(key)
    assert bench.sent(speed=True) == ["SpeedStart"]
    frame, event = bad_frame(bench, name, "SpeedChallenge", secrets.token_bytes(8))
    bench.inject(frame, "SpeedChallenge")
    key.tick()
    assert key.speed_events == [event]
    assert bench.sent(speed=True) == []
    assert_answers(bench, key, 1, 7)


@pytest.mark.parametrize("restart", [False, True])
def test_speed_challenge_replay(bench: Bench, key: Ecu, restart: bool) -> None:
    """TS-008：前に答えた問いを、次に待っている間に流す。ecu_a を入れ直しても答えない。"""
    replayed = protect(bench.speed_key, 1, secrets.token_bytes(8), message="SpeedChallenge")
    next_period(key)
    bench.sent()
    bench.inject(replayed, "SpeedChallenge")
    key.tick()
    assert bench.sent(speed=True) == ["VehicleSpeed"]
    if restart:
        key.kill()
        key = bench.start("ecu_a")
    key.send("set vehicle_speed 7")
    next_period(key)
    bench.sent()
    bench.inject(replayed, "SpeedChallenge")
    key.tick()
    assert key.speed_events == ["FRESHNESS_FAILED"]
    assert bench.sent(speed=True) == []
    assert_answers(bench, key, 2, 7)


def test_held_challenge_gets_current_speed(bench: Bench, door: Ecu, key: Ecu) -> None:
    """TS-008：止めておいた本物の問いをあとで流す。ecu_a が答えるのは今の車速で、ecu_b も受け取らない。"""
    held_value = bench.request_speed_challenge(door)  # ecu_a にはまだ流れていない問いとみなす
    held = protect(bench.speed_key, 9, held_value, message="SpeedChallenge")
    door.tick(30)
    key.tick()  # 仮想 CAN では ecu_a にも届いているので、待っていない間に読み捨てさせる
    key.send("set vehicle_speed 60")
    next_period(key)
    bench.sent()
    bench.inject(held, "SpeedChallenge")
    key.tick()
    ((name, frame),) = bench.frames(speed=True)
    assert unprotect(bench.speed_key, frame, name, held_value)[1][0] == 60
    door.tick()
    assert "CHALLENGE_MISSING" in door.speed_events or "AUTH_FAILED" in door.speed_events
    bench.speed_counter = 1000  # ecu_a が使った番号より先
    assert_denied(bench, door, SPEED_UNKNOWN)
    assert_unlocks_when_stopped(bench, door)


def test_missing_speed_challenge_is_reported_each_time(bench: Bench, key: Ecu) -> None:
    """SWR-041：問いが届かなければ、1回の送信ごとに記録し、次の周期にまた頼む。"""
    for count in range(3):
        next_period(key)
        assert key.speed_events == ["CHALLENGE_TIMEOUT"] * count
        assert bench.sent(speed=True) == ["SpeedStart"]
    assert key.events == []
