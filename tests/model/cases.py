"""SmartUnlock のモデルと C に入れる入力の列。

期待する出力は、要求の表（docs/standard/02-requirements.md）から手で書いた。モデルの
出力にも C の出力にも合わせて直さない。食い違ったら、要求に戻ってどれが誤りかを決める。
"""

import random
from typing import NamedTuple

# 入力。ドア：0 = 分からない、1 = 閉、2 = 開。車速：254 = 分からない
UNKNOWN, CLOSED, OPEN = 0, 1, 2
NO_SPEED = 254
# 出力。状態：1 = 施錠、2 = 待ち、3 = 解錠のまま（起動の直後も）。錠：0 = まだ指示していない
LOCKED, WAIT, HOLD = 1, 2, 3
NONE, LOCK, UNLOCK = 0, 1, 2
# 車の状態。C の番号（BswM.h の BSWM_MOTION_*：1 = 走行中、2 = 停車中）とは違う。smart_unlock_csv.c が直す
MOTION_UNKNOWN, MOTION_STOPPED, MOTION_MOVING = 0, 1, 2
# 解錠を断った理由
NO_DENY, DENY_MOVING, DENY_SPEED_UNKNOWN = 0, 1, 2
# 10 ms の周期で 10.00 秒
TEN_SECONDS = 1000


class In(NamedTuple):
    request: int
    door: int
    speed: int


class Out(NamedTuple):
    lock: int
    fault: int
    deny: int
    motion: int
    state: int


class Step(NamedTuple):
    """同じ入力と、同じ期待の出力が続く周期の数。"""

    cycles: int
    given: In
    want: Out


def step(count: int, door: int, lock: int, state: int, *, request: int = 0, speed: int = 0) -> Step:
    """故障・断った理由・車の状態は、入力だけで決まる（SWR-006・043・036）。"""
    fault = 1 if door == UNKNOWN else 0
    motion = MOTION_UNKNOWN if speed == NO_SPEED else (MOTION_MOVING if speed >= 5 else MOTION_STOPPED)
    reason = {MOTION_STOPPED: NO_DENY, MOTION_MOVING: DENY_MOVING, MOTION_UNKNOWN: DENY_SPEED_UNKNOWN}[motion]
    deny = reason if request else NO_DENY
    return Step(count, In(request, door, speed), Out(lock, fault, deny, motion, state))


REQUEST = step(1, CLOSED, UNLOCK, WAIT, request=1)
# 起動では施錠しないので、解錠の要求と10秒で「施錠」にする
START = [REQUEST, step(TEN_SECONDS - 1, CLOSED, UNLOCK, WAIT), step(1, CLOSED, LOCK, LOCKED)]

CASES: dict[str, list[Step]] = {
    "SWR002_start_closed_never_locks": [step(TEN_SECONDS + 1, CLOSED, NONE, HOLD)],
    "SWR002_start_never_locks_after_closing": [
        step(TEN_SECONDS + 1, UNKNOWN, NONE, HOLD),
        step(2, CLOSED, NONE, HOLD),
        step(TEN_SECONDS + 1, OPEN, NONE, HOLD),
        step(1, UNKNOWN, NONE, HOLD),
        step(TEN_SECONDS + 1, CLOSED, NONE, HOLD),
    ],
    "SWR002_locked_stays_when_door_changes": [
        *START,
        step(2, OPEN, LOCK, LOCKED),
        step(2, UNKNOWN, LOCK, LOCKED),
        step(2, CLOSED, LOCK, LOCKED),
    ],
    "SWR002_request_at_start_closed": [REQUEST, step(1, CLOSED, UNLOCK, WAIT)],
    "SWR002_request_at_start_unknown": [step(1, UNKNOWN, UNLOCK, WAIT, request=1)],
    "SWR002_request_at_start_open": [
        step(1, OPEN, UNLOCK, HOLD, request=1),
        step(TEN_SECONDS + 1, CLOSED, UNLOCK, HOLD),
    ],
    "SWR002_request_when_locked_open": [
        *START,
        step(1, OPEN, UNLOCK, HOLD, request=1),
        step(2, CLOSED, UNLOCK, HOLD),
    ],
    "SWR003_relocks_at_10s": [
        *START,
        REQUEST,
        step(TEN_SECONDS - 1, CLOSED, UNLOCK, WAIT),
        step(2, CLOSED, LOCK, LOCKED),
    ],
    "SWR003_unknown_in_between_does_not_stop_timer": [
        *START,
        REQUEST,
        step(TEN_SECONDS - 1, UNKNOWN, UNLOCK, WAIT),
        step(1, CLOSED, LOCK, LOCKED),
    ],
    "SWR004_open_cancels": [
        *START,
        REQUEST,
        step(10, CLOSED, UNLOCK, WAIT),
        step(1, OPEN, UNLOCK, HOLD),
        step(TEN_SECONDS + 1, CLOSED, UNLOCK, HOLD),
    ],
    "SWR004_open_at_exactly_10s": [
        *START,
        REQUEST,
        step(TEN_SECONDS - 1, CLOSED, UNLOCK, WAIT),
        step(1, OPEN, UNLOCK, HOLD),
        step(2, CLOSED, UNLOCK, HOLD),
    ],
    "SWR005_request_restarts_10s": [
        *START,
        REQUEST,
        step(500, CLOSED, UNLOCK, WAIT),
        REQUEST,
        step(TEN_SECONDS - 1, CLOSED, UNLOCK, WAIT),
        step(1, CLOSED, LOCK, LOCKED),
    ],
    "SWR005_request_at_exactly_10s": [
        *START,
        REQUEST,
        step(TEN_SECONDS - 1, CLOSED, UNLOCK, WAIT),
        REQUEST,
        step(TEN_SECONDS - 1, CLOSED, UNLOCK, WAIT),
        step(1, CLOSED, LOCK, LOCKED),
    ],
    "SWR005_request_while_waiting_open": [
        *START,
        REQUEST,
        step(1, OPEN, UNLOCK, HOLD, request=1),
        step(TEN_SECONDS + 1, CLOSED, UNLOCK, HOLD),
    ],
    "SWR005_request_from_hold": [
        *START,
        REQUEST,
        step(1, OPEN, UNLOCK, HOLD),
        step(1, OPEN, UNLOCK, HOLD, request=1),
        REQUEST,
        step(TEN_SECONDS - 1, CLOSED, UNLOCK, WAIT),
        step(1, CLOSED, LOCK, LOCKED),
    ],
    "SWR006_unknown_at_10s": [
        *START,
        REQUEST,
        step(TEN_SECONDS - 1, CLOSED, UNLOCK, WAIT),
        step(1, UNKNOWN, UNLOCK, HOLD),
        step(2, CLOSED, UNLOCK, HOLD),
    ],
    "SWR043_speed_boundary": [
        *START,
        step(1, CLOSED, LOCK, LOCKED, request=1, speed=5),
        step(1, CLOSED, LOCK, LOCKED, request=1, speed=250),
        step(1, CLOSED, LOCK, LOCKED, request=1, speed=NO_SPEED),
        step(3, CLOSED, LOCK, LOCKED),
        step(1, CLOSED, UNLOCK, WAIT, request=1, speed=4),
    ],
    "SWR043_denied_at_start_moves_nothing": [
        step(1, UNKNOWN, NONE, HOLD, request=1, speed=5),
        step(1, CLOSED, NONE, HOLD, request=1, speed=NO_SPEED),
        step(TEN_SECONDS + 1, CLOSED, NONE, HOLD),
    ],
    "SWR043_denied_does_not_restart_10s": [
        *START,
        REQUEST,
        step(TEN_SECONDS - 2, CLOSED, UNLOCK, WAIT),
        step(1, CLOSED, UNLOCK, WAIT, request=1, speed=5),
        step(1, CLOSED, LOCK, LOCKED, request=1, speed=NO_SPEED),
    ],
    "SWR043_denied_and_open": [
        *START,
        REQUEST,
        step(1, OPEN, UNLOCK, HOLD, request=1, speed=5),
        step(1, CLOSED, UNLOCK, HOLD, request=1, speed=NO_SPEED),
    ],
    "SWR043_moving_does_not_stop_relock": [
        *START,
        REQUEST,
        step(TEN_SECONDS - 1, CLOSED, UNLOCK, WAIT, speed=250),
        step(1, CLOSED, LOCK, LOCKED, speed=250),
    ],
}

RANDOM_SEEDS = range(20)
RANDOM_CYCLES = 6000


def random_inputs(seed: int) -> list[In]:
    """境目に当たりやすくした、でたらめな列。種が同じなら同じ列になる。"""
    rng = random.Random(seed)  # noqa: S311 （暗号には使わない）
    rows: list[In] = []
    while len(rows) < RANDOM_CYCLES:
        # 要求を1回出し、10秒の前後まで静かに待つ。その直後に入力を細かく動かす
        door = rng.choice([UNKNOWN, CLOSED, CLOSED, OPEN])
        rows.append(In(1, door, rng.choice([0, 4, 4, 5, NO_SPEED])))
        quiet = rng.choice([0, 3, 500, TEN_SECONDS - 3, TEN_SECONDS - 2, TEN_SECONDS])
        rows += [In(0, rng.choice([UNKNOWN, CLOSED]), rng.choice([0, 5]))] * quiet
        rows += [
            In(
                int(rng.random() < 0.15),
                rng.choice([UNKNOWN, CLOSED, CLOSED, OPEN]),
                rng.choice([0, 4, 5, 250, NO_SPEED]),
            )
            for _ in range(rng.randrange(1, 8))
        ]
    return rows[:RANDOM_CYCLES]


def inputs(name: str) -> list[In]:
    return [s.given for s in CASES[name] for _ in range(s.cycles)]


def expected(name: str) -> list[Out]:
    return [s.want for s in CASES[name] for _ in range(s.cycles)]
