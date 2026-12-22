"""生成器のテスト：正しい設定は通り、誤った設定は理由つきで断る。"""

import copy
from collections.abc import Callable
from pathlib import Path
from typing import Any

import pytest
import yaml
from vecugen import cli
from vecugen.generate import render, write_all
from vecugen.model import MAX_MESSAGES, ConfigError, load

ROOT = Path(__file__).resolve().parents[2]
CONFIG = ROOT / "config/system.yaml"
SCHEMA = ROOT / "config/schema/system.schema.json"


@pytest.fixture
def config() -> dict[str, Any]:
    return load(CONFIG, SCHEMA)


def reload(config: dict[str, Any], tmp_path: Path) -> dict[str, Any]:
    path = tmp_path / "system.yaml"
    path.write_text(yaml.safe_dump(config, allow_unicode=True), encoding="utf-8")
    return load(path, SCHEMA)


def second_message(c: dict[str, Any], **changes: Any) -> None:
    c["messages"].append(
        {**copy.deepcopy(c["messages"][0]), "name": "Other", "can_id": 1, "data_id": 1, **changes}
    )


def port(c: dict[str, Any], ecu: str, name: str) -> dict[str, Any]:
    return next(p for p in c["ecus"][ecu]["swcs"][0]["ports"] if p["name"] == name)


# 名前 → （設定の壊し方、誤りの文に入るはずの言葉）
BROKEN: dict[str, tuple[Callable[[dict[str, Any]], Any], str]] = {
    "知らない項目": (lambda c: c.update(extra=1), "extra"),
    "鍵の値を書いた": (lambda c: c["keys"][0].update(value="00"), "value"),
    "鍵の指定がない": (lambda c: c["messages"][0].pop("key"), "key"),
    "知らない鍵": (lambda c: c["messages"][0].update(key="NOPE"), "鍵 NOPE がない"),
    "標準の範囲を超える CAN ID": (lambda c: c["messages"][0].update(can_id=0x800), "2047"),
    "CAN ID の重なり": (lambda c: second_message(c, can_id=0x120), "can_id 288 が重なっている"),
    "data_id の重なり": (lambda c: second_message(c, data_id=0x120), "data_id 288 が重なっている"),
    "送り手が受け手にもある": (lambda c: c["messages"][0]["receivers"].append("ecu_a"), "受け手にもある"),
    "いない ECU": (lambda c: c["messages"][0].update(receivers=["ecu_z"]), "ECU ecu_z がない"),
    "信号がはみ出す": (lambda c: c["messages"][0]["signals"][0].update(byte=8), "はみ出す"),
    "周期が tick の倍数でない": (
        lambda c: c["ecus"]["ecu_b"]["swcs"][0]["runnables"][0].update(period_ms=15),
        "倍数でない",
    ),
    "1つのメッセージに複数の信号": (
        lambda c: c["messages"][0]["signals"].append({"name": "x", "type": "KeyRequest", "byte": 1}),
        "信号は1つだけ",
    ),
    "1つの ECU のメッセージが多すぎる": (
        lambda c: [second_message(c, name=f"M{i}", can_id=i, data_id=i) for i in range(MAX_MESSAGES)],
        "メッセージが 9 個",
    ),
    "時間の値が Runnable の周期の倍数でない": (
        lambda c: c["ecus"]["ecu_b"]["swcs"][0]["params"][0].update(value=10005),
        "RELOCK_TIMEOUT_MS",
    ),
    "読めない値の印（255）を型の値に使った": (
        lambda c: c["types"][0]["values"].update(OTHER=255),
        "254",
    ),
    "受け手でない ECU が受ける": (
        lambda c: port(c, "ecu_a", "UnlockRequest").update(direction="in"),
        "受け手でない",
    ),
    "送り手でない ECU が送る": (
        lambda c: port(c, "ecu_b", "UnlockRequest").update(direction="out"),
        "送り手でない",
    ),
    "型の違い": (lambda c: port(c, "ecu_b", "UnlockRequest").update(type="DoorState"), "信号の型"),
    "initial がない": (lambda c: port(c, "ecu_b", "DoorInput").pop("initial"), "initial が要る"),
    "型にない initial": (lambda c: port(c, "ecu_b", "DoorInput").update(initial="HALF"), "HALF"),
    "io と signal の両方": (
        lambda c: port(c, "ecu_b", "DoorInput").update(signal="UnlockCmd.request"),
        "ports",
    ),
    "C の名前にならない名前": (
        lambda c: c["ecus"]["ecu_b"]["swcs"][0].update(name="Bad; int x"),
        "Bad; int x",
    ),
}


def test_current_config_is_valid(config: dict[str, Any]) -> None:
    assert set(config["ecus"]) == {"ecu_a", "ecu_b"}


@pytest.mark.parametrize("name", BROKEN)
def test_broken_config_is_rejected(name: str, config: dict[str, Any], tmp_path: Path) -> None:
    breaker, expected = BROKEN[name]
    breaker(config)
    with pytest.raises(ConfigError, match=expected):
        reload(config, tmp_path)


def test_duplicate_yaml_key_is_rejected(tmp_path: Path) -> None:
    path = tmp_path / "system.yaml"
    path.write_text(CONFIG.read_text(encoding="utf-8") + "\ntick_ms: 20\n", encoding="utf-8")
    with pytest.raises(ConfigError, match="tick_ms が2回ある"):
        load(path, SCHEMA)


def test_message_limit_matches_c_code() -> None:
    header = (ROOT / "bsw/include/Bsw.h").read_text(encoding="utf-8")
    assert f"#define BSW_MAX_MESSAGES ({MAX_MESSAGES}U)" in header


def test_runnable_period_reaches_c_code(config: dict[str, Any]) -> None:
    config["ecus"]["ecu_b"]["swcs"][0]["runnables"][0]["period_ms"] = 20
    assert "#define SMARTUNLOCK_STEP_PERIOD_MS ((uint32_t)20U)" in render(config, "ecu_b")["Rte.h"]


def test_invalid_state_from_can_becomes_unknown(config: dict[str, Any], tmp_path: Path) -> None:
    """CAN で受ける状態も、読めない値なら前の値を残さず「分からない」にする。"""
    second_message(config, sender="ecu_a", signals=[{"name": "door", "type": "DoorState", "byte": 0}])
    door = port(config, "ecu_b", "DoorInput")
    del door["io"]
    door["signal"] = "Other.door"
    code = render(reload(config, tmp_path), "ecu_b")["Rte.c"]
    on_message = code[code.index("Rte_OnMessage(") : code.index("Rte_OnIo(")]
    assert "Buffer_SmartUnlock_DoorInput = DOORSTATE_UNKNOWN;" in on_message


def test_only_sender_transmits(config: dict[str, Any]) -> None:
    assert ".isTx = true" in render(config, "ecu_a")["Bsw_Cfg.c"]
    assert ".isTx = false" in render(config, "ecu_b")["Bsw_Cfg.c"]


def test_yaml_value_reaches_c_code(config: dict[str, Any]) -> None:
    assert "#define SMARTUNLOCK_RELOCK_TIMEOUT_MS ((uint32_t)10000U)" in render(config, "ecu_b")["Rte.h"]
    config["ecus"]["ecu_b"]["swcs"][0]["params"][0]["value"] = 5000
    assert "#define SMARTUNLOCK_RELOCK_TIMEOUT_MS ((uint32_t)5000U)" in render(config, "ecu_b")["Rte.h"]


def test_ecu_a_does_not_know_door_or_lock(config: dict[str, Any]) -> None:
    header = render(config, "ecu_a")["Rte.h"]
    assert "KeyRequest_t" in header
    assert "DoorState_t" not in header
    assert "LockCommand_t" not in header


def test_same_config_gives_same_code_and_is_not_rewritten(config: dict[str, Any], tmp_path: Path) -> None:
    assert len(write_all(config, tmp_path)) == 6
    assert write_all(config, tmp_path) == []


def test_cli_reports_error_with_exit_code(tmp_path: Path, capsys: pytest.CaptureFixture[str]) -> None:
    bad = tmp_path / "bad.yaml"
    bad.write_text("schema_version: 1\n", encoding="utf-8")
    assert cli.main(["check", "--config", str(bad), "--schema", str(SCHEMA)]) == 1
    assert "設定の誤り" in capsys.readouterr().err
    assert cli.main(["check", "--config", str(CONFIG), "--schema", str(SCHEMA)]) == 0
