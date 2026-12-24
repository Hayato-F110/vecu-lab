"""止めておいたフレームをあとで流す攻撃（TS-006）と、問いのやり取りに使う2つのメッセージへの攻撃。

テストの一覧：docs/test-plans/DTE-13.md。どのテストも、最後に正規の手順で解錠できることを確かめる。
1 tick は 10 ms。200 ms という期限は、設定から読まずに、ここに数で書く（設定を変えたら気づくため）。
"""

import secrets

import pytest
from conftest import MESSAGES, START_PAYLOAD, Bench, Ecu, press_and_unlock, protect, share_speed

LOCKED, UNLOCKED = 0, 1
CAN_FD_LENGTHS = [0, 8, 24, 48, 64]


@pytest.fixture
def key(bench: Bench) -> Ecu:
    return bench.start("ecu_a")


def press(ecu_a: Ecu) -> None:
    ecu_a.send("set key_input 1")
    ecu_a.tick()


def assert_rejected(door: Ecu, event: str) -> None:
    before = len(door.events)
    door.tick()
    assert door.io["lock_command"] == LOCKED
    assert door.events[before:] == [event]


def assert_unlocks(bench: Bench, door: Ecu, counter: int = 1000) -> None:
    bench.unlock(door, counter)
    assert door.io["lock_command"] == UNLOCKED


# ---- 止めておいた解錠のフレーム ----


def test_held_frame_is_rejected_later(bench: Bench, door: Ecu) -> None:
    """SWR-021：届かないように止めた正規のフレームを、あとで初めて流す。"""
    held = protect(bench.key, 1, challenge=bench.request_challenge(door))
    door.tick(100)
    bench.send_speed(door)
    bench.inject(held)
    assert_rejected(door, "CHALLENGE_MISSING")
    assert_unlocks(bench, door)


@pytest.mark.parametrize(("waited", "expected"), [(18, UNLOCKED), (19, LOCKED)])
def test_challenge_window_is_200ms(bench: Bench, door: Ecu, waited: int, expected: int) -> None:
    """SWR-021：190 ms は通り、200 ms は断る。フレームを読むのは、待ったあとの次の周期。"""
    frame = protect(bench.key, 1, challenge=bench.request_challenge(door))
    door.tick(waited)
    bench.inject(frame)
    door.tick()
    assert door.io["lock_command"] == expected
    assert_unlocks(bench, door)


def test_held_frame_does_not_extend_timer(bench: Bench, door: Ecu) -> None:
    """SWR-012・SWR-021：解錠中に期限切れのフレームを流しても、元の時刻に施錠する。"""
    held = protect(bench.key, 2, challenge=bench.request_challenge(door))
    bench.unlock(door, 1)  # 新しい問いで解錠。held は、もっと新しいカウンターを持つ
    door.tick(898)
    bench.send_speed(door)
    bench.inject(held)
    door.tick(100)
    assert door.events == ["CHALLENGE_MISSING"]
    assert door.io["lock_command"] == UNLOCKED
    door.tick()
    assert door.io["lock_command"] == LOCKED
    assert_unlocks(bench, door)


def test_held_frame_is_rejected_after_restart(bench: Bench, door: Ecu) -> None:
    """SWR-021：電源を入れ直しても、前の問いは生き返らない。"""
    held = protect(bench.key, 1, challenge=bench.request_challenge(door))
    door.kill()
    restarted = bench.start("ecu_b")
    restarted.send("set door_state 0")
    bench.send_speed(restarted)
    bench.inject(held)
    assert_rejected(restarted, "CHALLENGE_MISSING")
    assert_unlocks(bench, restarted)


def test_old_response_is_rejected_under_new_challenge(bench: Bench, door: Ecu) -> None:
    """SWR-021：次の問いが有効な間に流す（古い応答）。同じ問いへの正規の応答は通る。"""
    held = protect(bench.key, 1, challenge=bench.request_challenge(door))
    door.tick(100)
    challenge = bench.request_challenge(door)
    bench.inject(held)
    assert_rejected(door, "AUTH_FAILED")
    bench.inject(protect(bench.key, 1, challenge=challenge))  # カウンターも進んでいない
    door.tick()
    assert door.io["lock_command"] == UNLOCKED


@pytest.mark.parametrize("kind", ["なし", "全部0", "使い終わった値"])
def test_command_without_challenge(bench: Bench, door: Ecu, kind: str) -> None:
    """SWR-021：問いを頼まずに、鍵の正しい要求を流す。"""
    challenge = {"なし": b"", "全部0": bytes(8)}.get(kind)
    if challenge is None:
        challenge = bench.request_challenge(door)
        bench.inject(protect(bench.key, 1, challenge=challenge))
        door.tick()
        assert door.io["lock_command"] == UNLOCKED
        door.tick(1000)
        assert door.io["lock_command"] == LOCKED
    bench.send_speed(door)
    bench.inject(protect(bench.key, 2, challenge=challenge))
    assert_rejected(door, "CHALLENGE_MISSING")
    assert_unlocks(bench, door)


def test_challenges_differ(bench: Bench, door: Ecu) -> None:
    """SWR-020：本物の乱数で、問いが毎回ちがう。電源を入れ直しても同じ列にならない。"""
    times = 5
    values = [bench.request_challenge(door) for _ in range(times)]
    door.kill()
    restarted = bench.start("ecu_b")
    restarted.send("set door_state 0")
    values += [bench.request_challenge(restarted) for _ in range(times)]
    assert len(set(values)) == 2 * times
    assert_unlocks(bench, restarted)


# ---- 開始の合図（UnlockStart）への攻撃：ecu_b は問いを送らない ----


def bad_starts(bench: Bench) -> dict[str, tuple[bytes, str]]:
    """攻撃の名前 →（フレーム、断る理由）。カウンターは、どれも正規の次の値より新しい。"""

    def flipped(position: int) -> bytes:
        frame = bytearray(protect(bench.key, 500, START_PAYLOAD, message="UnlockStart"))
        frame[position] ^= 0x01
        return bytes(frame)

    return {
        "カウンターの改ざん": (flipped(0), "AUTH_FAILED"),
        "暗号文の改ざん": (flipped(8), "AUTH_FAILED"),
        "タグの改ざん": (flipped(31), "AUTH_FAILED"),
        "なりすまし": (
            protect(secrets.token_bytes(16), 500, START_PAYLOAD, message="UnlockStart"),
            "AUTH_FAILED",
        ),
        **{f"長さ {n}": (flipped(0).ljust(64, b"\0")[:n], "LENGTH_INVALID") for n in CAN_FD_LENGTHS},
    }


BAD_NAMES = [
    "カウンターの改ざん",
    "暗号文の改ざん",
    "タグの改ざん",
    "なりすまし",
    *(f"長さ {n}" for n in CAN_FD_LENGTHS),
]


@pytest.mark.parametrize("name", BAD_NAMES)
def test_start_attacks(bench: Bench, door: Ecu, name: str) -> None:
    """SWR-010・011・015：改ざん・なりすまし・長さ違い。"""
    frame, event = bad_starts(bench)[name]
    bench.inject(frame, "UnlockStart")
    assert_rejected(door, event)
    assert bench.sent() == []
    assert_unlocks(bench, door)


def test_start_replay(bench: Bench, door: Ecu) -> None:
    """SWR-012：録った開始の合図をもう一度流す。"""
    frame = bench.start_frame()
    bench.inject(frame, "UnlockStart")
    door.tick()
    assert bench.sent() == ["UnlockChallenge"]
    bench.inject(frame, "UnlockStart")
    assert_rejected(door, "FRESHNESS_FAILED")
    assert bench.sent() == []
    assert_unlocks(bench, door)


def test_start_undefined_payload(bench: Bench, door: Ecu) -> None:
    """SWR-015：認証に通っても、中身が全部 0 でなければ、問いを出さない。"""
    bench.inject(protect(bench.key, 1, bytes(7) + b"\x01", message="UnlockStart"), "UnlockStart")
    assert_rejected(door, "PAYLOAD_INVALID")
    assert bench.sent() == []
    bench.start_counter = 1
    assert_unlocks(bench, door)


def test_rejected_start_keeps_challenge(bench: Bench, door: Ecu) -> None:
    """SWR-020：断った開始の合図では、有効な問いが変わらない（正規の応答を締め出させない）。"""
    replayed = bench.start_frame()
    bench.inject(replayed, "UnlockStart")
    door.tick()
    challenge = bench.request_challenge(door)
    bench.inject(replayed, "UnlockStart")
    frames = bad_starts(bench)
    for frame, _ in frames.values():
        bench.inject(frame, "UnlockStart")
    door.tick()
    assert door.events == ["FRESHNESS_FAILED", *(event for _, event in frames.values())]
    bench.inject(protect(bench.key, 1, challenge=challenge))
    door.tick()
    assert door.io["lock_command"] == UNLOCKED


# ---- 問い（UnlockChallenge）への攻撃：ecu_a は答えない ----


def challenge_frame(key: bytes, counter: int) -> bytes:
    return protect(key, counter, secrets.token_bytes(8), message="UnlockChallenge")


def bad_challenges(bench: Bench) -> dict[str, tuple[bytes, str]]:
    def flipped(position: int) -> bytes:
        frame = bytearray(challenge_frame(bench.key, 500))
        frame[position] ^= 0x01
        return bytes(frame)

    return {
        "カウンターの改ざん": (flipped(0), "AUTH_FAILED"),
        "暗号文の改ざん": (flipped(8), "AUTH_FAILED"),
        "タグの改ざん": (flipped(31), "AUTH_FAILED"),
        "なりすまし": (challenge_frame(secrets.token_bytes(16), 500), "AUTH_FAILED"),
        **{f"長さ {n}": (flipped(0).ljust(64, b"\0")[:n], "LENGTH_INVALID") for n in CAN_FD_LENGTHS},
    }


@pytest.mark.parametrize("name", BAD_NAMES)
def test_challenge_attacks(bench: Bench, door: Ecu, key: Ecu, name: str) -> None:
    """SWR-022：待っている間に、改ざん・なりすまし・長さ違いの問いが届いても答えない。

    断った問いでは操作を取り消さず、同じ操作のまま、本物の問いに答えて解錠する。
    """
    frame, event = bad_challenges(bench)[name]
    share_speed(key, door)
    press(key)
    assert bench.sent() == ["UnlockStart"]
    bench.inject(frame, "UnlockChallenge")
    key.tick()
    assert key.events == [event]
    assert bench.sent() == []
    door.tick()
    key.tick()
    door.tick()
    assert door.io["lock_command"] == UNLOCKED


def test_challenge_replay(bench: Bench, door: Ecu, key: Ecu) -> None:
    """SWR-012：前の操作で録った問いを、次の操作の直後に流す。"""
    press_and_unlock(key, door)
    replayed = bench.capture("UnlockChallenge")
    door.tick(1000)
    assert door.io["lock_command"] == LOCKED
    share_speed(key, door)
    press(key)
    bench.sent()
    bench.inject(replayed, "UnlockChallenge")
    key.tick()
    assert key.events == ["FRESHNESS_FAILED"]
    assert bench.sent() == []
    door.tick()
    key.tick()
    door.tick()
    assert door.io["lock_command"] == UNLOCKED


def test_held_start_does_not_make_ecu_a_answer(bench: Bench, key: Ecu) -> None:
    """SWR-022：止めておいた開始の合図をあとで流し、ecu_b に問いを出させても、ecu_a は答えない。"""
    press(key)  # ecu_b はまだ動いていないので、届いていない
    held = bench.capture("UnlockStart")
    key.tick(100)
    assert key.events == ["CHALLENGE_TIMEOUT"]
    door = bench.start("ecu_b")
    door.send("set door_state 0")
    bench.inject(held, "UnlockStart")
    door.tick()
    assert bench.sent() == ["UnlockChallenge"]
    key.tick()
    assert key.events == ["CHALLENGE_TIMEOUT", "CHALLENGE_UNEXPECTED"]
    assert bench.sent() == []
    door.tick()
    assert door.io["lock_command"] == LOCKED
    press_and_unlock(key, door)
    assert door.io["lock_command"] == UNLOCKED


def test_no_challenge_gives_up_and_recovers(bench: Bench, key: Ecu) -> None:
    """SWR-023：問いが届かなければあきらめて1回だけ記録し、あとの操作は普通に解錠できる。"""
    press(key)
    key.tick(100)
    assert key.events == ["CHALLENGE_TIMEOUT"]
    assert bench.sent() == ["UnlockStart"]
    door = bench.start("ecu_b")
    door.send("set door_state 0")
    door.tick()
    press_and_unlock(key, door)
    assert door.io["lock_command"] == UNLOCKED


@pytest.mark.parametrize(("waited", "expected"), [(18, ["UnlockCmd"]), (19, [])])
def test_answer_window_is_200ms(bench: Bench, key: Ecu, waited: int, expected: list[str]) -> None:
    """SWR-022：キー操作の周期から数えて、190 ms の問いには答え、200 ms の問いには答えない。

    周期の中の順（時計を進める → 受信 → SWC）でずれやすいので、単体だけでなく ECU を動かして確かめる。
    """
    press(key)
    bench.sent()
    key.tick(waited)
    bench.inject(protect(bench.key, 1, bytes(range(8)), message="UnlockChallenge"), "UnlockChallenge")
    key.tick()
    assert bench.sent() == expected
    assert key.events == ([] if expected else ["CHALLENGE_UNEXPECTED", "CHALLENGE_TIMEOUT"])
    door = bench.start("ecu_b")
    door.send("set door_state 0")
    door.tick()
    press_and_unlock(key, door)  # 試験が問いのカウンター 1 を使ったので、ecu_b の最初の問いは断られる
    press_and_unlock(key, door)
    assert door.io["lock_command"] == UNLOCKED


def test_gives_up_exactly_at_200ms(key: Ecu) -> None:
    """SWR-023：190 ms では記録せず、200 ms で1回だけ記録する。"""
    press(key)
    key.tick(19)
    assert key.events == []
    key.tick()
    assert key.events == ["CHALLENGE_TIMEOUT"]


def test_new_messages_are_the_expected_ones() -> None:
    """02-requirements.md「フレームの形」の番号。設定から読まずに書く。"""
    ids = {name: (m["can_id"], m["data_id"]) for name, m in MESSAGES.items()}
    assert ids["UnlockStart"] == (0x121, 0x0121)
    assert ids["UnlockChallenge"] == (0x122, 0x0122)
    assert ids["VehicleSpeed"] == (0x140, 0x0140)
    assert ids["SpeedStart"] == (0x141, 0x0141)
    assert ids["SpeedChallenge"] == (0x142, 0x0142)
    commands = {name for name, m in MESSAGES.items() if "challenge" in m}
    assert commands == {"UnlockCmd", "VehicleSpeed"}  # 問いで守る要求
