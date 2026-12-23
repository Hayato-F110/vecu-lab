"""生成器のテスト：正しい設定は通り、誤った設定は理由つきで断る。"""

import copy
from collections.abc import Callable
from pathlib import Path
from typing import Any

import pytest
import yaml
from vecugen import cli
from vecugen.generate import render, write_all
from vecugen.model import CHALLENGE_BYTES, KEY_STATUS_BYTES, KEY_UPDATE_BYTES, MAX_MESSAGES, ConfigError, load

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
    plain = {k: v for k, v in copy.deepcopy(c["messages"][0]).items() if k != "challenge"}
    c["messages"].append({**plain, "name": "Other", "can_id": 1, "data_id": 1, **changes})


def message(c: dict[str, Any], name: str) -> dict[str, Any]:
    return next(m for m in c["messages"] if m["name"] == name)


def challenge(c: dict[str, Any]) -> dict[str, Any]:
    part: dict[str, Any] = message(c, "UnlockCmd")["challenge"]
    return part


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
        "メッセージが 13 個",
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


# 問い（チャレンジ・レスポンス）の書き方の誤り（DTE-13 のテストの一覧 #25・#26）
BROKEN_CHALLENGE: dict[str, tuple[Callable[[dict[str, Any]], Any], str]] = {
    "ないメッセージ": (lambda c: challenge(c).update(start="Nope"), "メッセージ Nope がない"),
    "開始の合図の向きが逆": (
        lambda c: message(c, "UnlockStart").update(sender="ecu_b", receivers=["ecu_a"]),
        "UnlockStart の送り手・受け手",
    ),
    "問いの向きが逆": (
        lambda c: message(c, "UnlockChallenge").update(sender="ecu_a", receivers=["ecu_b"]),
        "UnlockChallenge の送り手・受け手",
    ),
    "受け手が2つ": (
        lambda c: (
            c["ecus"].update(ecu_c=copy.deepcopy(c["ecus"]["ecu_b"])),
            message(c, "UnlockCmd")["receivers"].append("ecu_c"),
        ),
        "受け手は1つだけ",
    ),
    "中身が 8 バイトでない": (
        lambda c: message(c, "UnlockChallenge").update(payload_bytes=24),
        "UnlockChallenge の中身は 8 バイト",
    ),
    "開始の合図と問いが同じ": (lambda c: challenge(c).update(challenge="UnlockStart"), "使い回し"),
    "2つのメッセージで使い回す": (
        lambda c: second_message(c, challenge=copy.deepcopy(challenge(c))),
        "使い回し",
    ),
    "自分自身を使う": (lambda c: challenge(c).update(start="UnlockCmd"), "UnlockCmd に信号"),
    "開始の合図が、自分の challenge を持つ": (
        lambda c: message(c, "UnlockStart").update(challenge=copy.deepcopy(challenge(c))),
        "UnlockStart は自分の challenge を持てない",
    ),
    "開始の合図に信号がある": (
        lambda c: message(c, "UnlockStart").update(signals=[{"name": "x", "type": "KeyRequest", "byte": 0}]),
        "UnlockStart に信号",
    ),
    "時間が周期の倍数でない": (lambda c: challenge(c).update(timeout_ms=205), "timeout_ms"),
    "時間が 0": (lambda c: challenge(c).update(timeout_ms=0), "minimum"),
    "使われない、信号のないメッセージ": (lambda c: second_message(c, signals=[]), "信号がない"),
}


def update(c: dict[str, Any]) -> dict[str, Any]:
    part: dict[str, Any] = message(c, "KeyUpdateA")["key_update"]
    return part


# 鍵の更新の書き方の誤り（DTE-14 のテストの一覧 #22〜#24a）
BROKEN_UPDATE: dict[str, tuple[Callable[[dict[str, Any]], Any], str]] = {
    "同じ ECU の同じ鍵に、更新の道が2つ": (
        lambda c: (
            c["keys"].append({"id": 9, "name": "KEY_UPDATE_C"}),
            c["messages"].append(
                {**message(c, "KeyUpdateB"), "name": "U2", "can_id": 1, "data_id": 1, "key": "KEY_UPDATE_C"}
                | {"key_update": {"target": "UNLOCK_CMD", "status": "S2"}}
            ),
            c["messages"].append({**message(c, "KeyStatusB"), "name": "S2", "can_id": 2, "data_id": 2}),
        ),
        "ecu_b の UNLOCK_CMD の更新 が重なっている",
    ),
    "更新の送り手が ECU": (
        lambda c: (
            message(c, "KeyUpdateB").update(sender="ecu_a"),
            message(c, "KeyStatusB").update(receivers=["ecu_a"]),
        ),
        "KeyUpdateB の key_update：送り手は externals の道具だけ",
    ),
    "片方の ECU だけに更新がある": (
        lambda c: c.update(
            messages=[m for m in c["messages"] if m["name"] not in ("KeyUpdateA", "KeyStatusA")]
        ),
        "ecu_a に、鍵 UNLOCK_CMD の更新がない",
    ),
    "書いていない道具": (lambda c: c.pop("externals"), "ECU key_tool がない"),
    "道具の名前が ECU と重なる": (
        lambda c: c["externals"].append("ecu_a"),
        "externals の ecu_a が ECU と重なる",
    ),
    "ECU が使わないメッセージ": (
        lambda c: (
            c["externals"].append("logger"),
            second_message(c, sender="key_tool", receivers=["logger"]),
        ),
        "Other：ECU が送り手にも受け手にもない",
    ),
    "ない鍵を替える": (lambda c: update(c).update(target="NOPE"), "鍵 NOPE がない"),
    "自分自身を替える": (
        lambda c: update(c).update(target="KEY_UPDATE_A"),
        "更新専用の鍵 KEY_UPDATE_A は替えられない",
    ),
    "ほかの更新専用の鍵を替える": (
        lambda c: update(c).update(target="KEY_UPDATE_B"),
        "更新専用の鍵 KEY_UPDATE_B は替えられない",
    ),
    "その ECU が使っていない鍵を替える": (
        lambda c: (
            c["keys"].append({"id": 9, "name": "UNUSED"}),
            update(c).update(target="UNUSED"),
            message(c, "KeyStatusA").update(key="UNUSED"),
        ),
        "ecu_a は、鍵 UNUSED を使っていない",
    ),
    "ない返事": (lambda c: update(c).update(status="Nope"), "メッセージ Nope がない"),
    "返事の送り手が、更新を受ける ECU でない": (
        lambda c: message(c, "KeyStatusA").update(sender="ecu_b"),
        "KeyStatusA の送り手・受け手",
    ),
    "2つの更新が同じ返事を使う": (lambda c: update(c).update(status="KeyStatusB"), "使い回し"),
    "返事が、替える鍵を使っていない": (
        lambda c: message(c, "KeyStatusA").update(key="KEY_UPDATE_A"),
        "KeyStatusA の鍵は UNLOCK_CMD",
    ),
    "返事の中身が 8 バイトでない": (
        lambda c: message(c, "KeyStatusA").update(payload_bytes=24),
        "KeyStatusA の中身は 8 バイト",
    ),
    "更新の中身が 24 バイトでない": (
        lambda c: message(c, "KeyUpdateA").update(payload_bytes=40),
        "中身は 24 バイト",
    ),
    "更新の受け手が2つ": (
        lambda c: message(c, "KeyUpdateA")["receivers"].append("ecu_b"),
        "受け手は1つの ECU だけ",
    ),
    "更新に信号がある": (
        lambda c: message(c, "KeyUpdateA").update(signals=[{"name": "x", "type": "KeyRequest", "byte": 0}]),
        "KeyUpdateA に信号",
    ),
    "返事に信号がある": (
        lambda c: message(c, "KeyStatusA").update(signals=[{"name": "x", "type": "KeyRequest", "byte": 0}]),
        "KeyStatusA に信号",
    ),
    "更新が、問いも使う": (
        lambda c: message(c, "KeyUpdateA").update(challenge=copy.deepcopy(challenge(c))),
        "KeyUpdateA は challenge と一緒に使えない",
    ),
    "問いのメッセージを、返事に使う": (lambda c: update(c).update(status="UnlockStart"), "使い回し"),
    "更新専用の鍵を、ほかのメッセージでも使う": (
        lambda c: second_message(c, key="KEY_UPDATE_A"),
        "更新専用の鍵 KEY_UPDATE_A を、ほかのメッセージでも使っている",
    ),
    "2つの ECU で、同じ更新専用の鍵を使う": (
        lambda c: message(c, "KeyUpdateB").update(key="KEY_UPDATE_A"),
        "更新専用の鍵 KEY_UPDATE_A を、ほかのメッセージでも使っている",
    ),
}


def test_current_config_is_valid(config: dict[str, Any]) -> None:
    assert set(config["ecus"]) == {"ecu_a", "ecu_b"}


@pytest.mark.parametrize("name", [*BROKEN, *BROKEN_CHALLENGE, *BROKEN_UPDATE])
def test_broken_config_is_rejected(name: str, config: dict[str, Any], tmp_path: Path) -> None:
    breaker, expected = {**BROKEN, **BROKEN_CHALLENGE, **BROKEN_UPDATE}[name]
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
    assert f"#define CHALLENGE_LENGTH ({CHALLENGE_BYTES}U)" in header
    assert f"#define KEYM_UPDATE_LENGTH ({KEY_UPDATE_BYTES}U)" in header
    assert f"#define KEYM_STATUS_LENGTH ({KEY_STATUS_BYTES}U)" in header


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


def config_line(config: dict[str, Any], ecu: str, name: str) -> str:
    return next(line for line in render(config, ecu)["Bsw_Cfg.c"].splitlines() if f'.name = "{name}"' in line)


def test_only_sender_transmits(config: dict[str, Any]) -> None:
    assert ".isTx = true" in config_line(config, "ecu_a", "UnlockCmd")
    assert ".isTx = false" in config_line(config, "ecu_b", "UnlockCmd")
    assert ".isTx = false" in config_line(config, "ecu_a", "UnlockChallenge")


def test_challenge_reaches_c_code(config: dict[str, Any]) -> None:
    """SWR-021：200 ms は、10 ms の周期で 20 回。値を YAML から読まずに確かめる。"""
    for ecu in ("ecu_a", "ecu_b"):
        for name, role in [
            ("UnlockCmd", "COMMAND"),
            ("UnlockStart", "START"),
            ("UnlockChallenge", "CHALLENGE"),
        ]:
            line = config_line(config, ecu, name)
            assert f".role = BSW_ROLE_{role}" in line
            assert ".commandIndex = 0U, .startIndex = 1U, .challengeIndex = 2U, .timeoutTicks = 20U" in line


def test_key_update_reaches_c_code(config: dict[str, Any]) -> None:
    """SWR-030：替える鍵の番号と、返事のメッセージの番号。どちらの ECU にも、もう片方の分は入れない。"""
    for ecu, mine, other in [("ecu_a", "A", "B"), ("ecu_b", "B", "A")]:
        line = config_line(config, ecu, f"KeyUpdate{mine}")
        assert ".role = BSW_ROLE_KEY_UPDATE, .targetKeyId = 1U, .statusIndex = 4U" in line
        assert ".isTx = false" in line
        assert ".isTx = true" in config_line(config, ecu, f"KeyStatus{mine}")
        assert f"KeyUpdate{other}" not in render(config, ecu)["Bsw_Cfg.c"]


def test_message_without_challenge_stays_plain(config: dict[str, Any], tmp_path: Path) -> None:
    second_message(config)
    assert ".role = BSW_ROLE_PLAIN" in config_line(reload(config, tmp_path), "ecu_b", "Other")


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
