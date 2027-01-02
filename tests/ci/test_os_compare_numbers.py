"""2つの OS を比べる道具（tests/os_compare/compare.c）の、小数を使わない換算が正しいか。

割り算も小数も使わない決まりなので、「数を掛けて、右へずらす」で割る。
1000 で割るなら、2 の SHIFT 乗を 1000 で割って切り上げた数を掛ける。
切り上げた分のずれは、割られる数が大きいほど広がるので、いちばん大きい数で確かめる。
"""

import re
from datetime import timedelta
from pathlib import Path

import pytest

SOURCE = (Path(__file__).parents[2] / "tests/os_compare/compare.c").read_text(encoding="utf-8")
LARGEST_NS = 999_999_999  # 1秒に満たない分
UINT64_MAX = 2**64 - 1


def number(name: str) -> int:
    found = re.search(rf"^#define {name} \((\d+)U\)", SOURCE, re.MULTILINE)
    assert found, name
    return int(found[1])


def test_time_keeps_seconds_and_the_rest() -> None:
    """秒を us にした数と、1秒に満たない分を足している。"""
    assert number("US_PER_S") == timedelta(seconds=1) // timedelta(microseconds=1)
    assert "result = ((uint64_t)time.tv_sec * US_PER_S) + part;" in SOURCE


def test_source_multiplies_in_64_bits() -> None:
    """掛ける前に 64 ビットへ広げ、同じ組の数だけずらす。広げる位置を間違えても、警告は出ない。"""
    lines = [line.strip() for line in SOURCE.splitlines() if "_MULTIPLIER" in line and "#define" not in line]
    assert lines == [
        "part = ((uint64_t)time.tv_nsec * THOUSANDTH_MULTIPLIER) >> THOUSANDTH_SHIFT;",
        "most = (uint32_t)(((uint64_t)Wanted * MOST * HUNDREDTH_MULTIPLIER) >> HUNDREDTH_SHIFT);",
    ]


@pytest.mark.parametrize(
    ("name", "divisor", "largest"),
    [("THOUSANDTH", 1000, LARGEST_NS), ("HUNDREDTH", 100, number("MAX_RUNS") * number("MOST"))],
)
def test_multiply_and_shift_equals_division(name: str, divisor: int, largest: int) -> None:
    multiplier, shift = number(f"{name}_MULTIPLIER"), number(f"{name}_SHIFT")
    excess = multiplier * divisor - 2**shift
    # この2つが成り立てば、0 から largest までの全部で、切り捨ての割り算と同じ答えになる
    assert excess >= 0
    assert excess * largest < 2**shift
    assert multiplier * largest <= UINT64_MAX
    for start in range(0, largest, largest // 997):
        edge = start // divisor * divisor  # 答えが変わる境目
        for n in (edge, edge + divisor - 1):
            assert (n * multiplier) >> shift == n // divisor
