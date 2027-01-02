"""錠の確かめの時間（SWR-053）が、入力の期限と、出力の場所を空けておく時間（SWR-044）に合うこと。"""

import re
from pathlib import Path

import yaml

ROOT = Path(__file__).resolve().parents[2]


def test_lock_check_fits_deadline_and_kept_space() -> None:
    """期限以下だと、届いていない値で「動かない」と決める。空けておく時間以上だと、場所を取られて指示が書けない。"""
    source = (ROOT / "bsw/platform/EcuM_Output.c").read_text(encoding="utf-8")
    kept = re.search(r"#define KEEP_SPACE_MS \((\d+)U\)", source)
    assert kept
    config = yaml.safe_load((ROOT / "config/system.yaml").read_text(encoding="utf-8"))
    (swc,) = config["ecus"]["ecu_b"]["swcs"]
    params = {p["name"]: p["value"] for p in swc["params"]}
    ports = {p["name"]: p for p in swc["ports"]}
    (period,) = (r["period_ms"] for r in swc["runnables"])
    assert params["LOCK_CHECK_MS"] % period == 0
    assert ports["LockInput"]["max_age_ms"] < params["LOCK_CHECK_MS"] < int(kept[1])
