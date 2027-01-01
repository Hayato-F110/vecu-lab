"""ECU が止まったあとに進める番号の上限（1秒分）が、どの期限よりも長いこと。

短いと、止まる前に読んだ古い値が、期限切れにならずに残る。
"""

import re
from pathlib import Path

from vecugen.model import HOLD_LIMIT_MS

ROOT = Path(__file__).resolve().parents[2]


def test_skipped_time_is_longer_than_every_deadline() -> None:
    source = (ROOT / "bsw/platform/EcuM.c").read_text(encoding="utf-8")
    limit = re.search(r"#define SKIP_LIMIT_MS \((\d+)U\)", source)
    assert limit
    config = (ROOT / "config/system.yaml").read_text(encoding="utf-8")
    deadlines = [int(value) for value in re.findall(r"(?:timeout_ms|max_age_ms): (\d+)", config)]
    assert deadlines
    assert max(*deadlines, HOLD_LIMIT_MS) < int(limit[1])
