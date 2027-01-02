"""生成器のテスト：正しい設定は通り、誤った設定は理由つきで断る。"""

import json
import re
from pathlib import Path
from typing import Any

import pytest
from broken import (
    ALL_BROKEN,
    CONFIG,
    ROOT,
    SCHEMA,
    add_outputs,
    add_runnables,
    message,
    port,
    reload,
    second_message,
    speed_port,
    value_type,
    wait_param,
    without_speed,
)
from variants import min_in_type_name
from vecugen import cli
from vecugen.generate import render, write_all
from vecugen.model import (
    BSW_MAX_MESSAGES,
    BSWM_MOTION,
    CHALLENGE_LENGTH,
    KEYM_STATUS_LENGTH,
    KEYM_UPDATE_LENGTH,
    MAX_INPUTS,
    MAX_IO,
    MAX_TICK_MS,
    OS_MAX_TASKS,
    ConfigError,
    load,
)

SPEED_KEY_ID = 4
GENERATED_FILES = 10  # 2つの ECU に、Rte.c・Rte.h・Rte_Valid.c・Rte_Valid.h・Bsw_Cfg.c を1つずつ


@pytest.fixture
def config() -> dict[str, Any]:
    return load(CONFIG, SCHEMA)


def test_current_config_is_valid(config: dict[str, Any]) -> None:
    assert set(config["ecus"]) == {"ecu_a", "ecu_b"}


@pytest.mark.parametrize("name", ALL_BROKEN)
def test_broken_config_is_rejected(name: str, config: dict[str, Any], tmp_path: Path) -> None:
    """断るだけでなく、直す人に分かる理由が出ることも見る。"""
    breaker, expected = ALL_BROKEN[name]
    breaker(config)
    with pytest.raises(ConfigError, match=expected):
        reload(config, tmp_path)


def test_duplicate_yaml_key_is_rejected(tmp_path: Path) -> None:
    path = tmp_path / "system.yaml"
    path.write_text(CONFIG.read_text(encoding="utf-8") + "\ntick_ms: 20\n", encoding="utf-8")
    with pytest.raises(ConfigError, match="tick_ms が2回ある"):
        load(path, SCHEMA)


@pytest.mark.parametrize(
    ("old", "new", "expected"),
    [
        # JSON Schema は 10.0 を整数とみなすので、そのまま通すと、C に 10.0U と書いてしまう
        (b"tick_ms: 10\n", b"tick_ms: 10.0\n", "小数 10.0 は書けない"),
        (b"tick_ms: 10\n", b"tick_ms: 10\n[a, b]: 1\n", "キーに、並びは書けない"),
        (b"tick_ms: 10\n", b"tick_ms: 10 # \x83\x65\n", "UTF-8 で読めない"),
    ],
)
def test_unreadable_yaml_is_rejected_with_reason(
    old: bytes, new: bytes, expected: str, tmp_path: Path
) -> None:
    path = tmp_path / "system.yaml"
    text = CONFIG.read_bytes().replace(b"\r\n", b"\n")
    assert text.count(old) == 1
    path.write_bytes(text.replace(old, new))
    with pytest.raises(ConfigError, match=expected):
        load(path, SCHEMA)


def test_io_up_to_the_limit_is_accepted(config: dict[str, Any], tmp_path: Path) -> None:
    """番号と数が uint8_t に収まる、ちょうど上限の数は通る。"""
    add_outputs(config, MAX_IO)
    assert f".ioCount = {MAX_IO}U," in render(reload(config, tmp_path), "ecu_b")["Bsw_Cfg.c"]


def test_runnables_up_to_the_limit_are_accepted(config: dict[str, Any], tmp_path: Path) -> None:
    add_runnables(config, OS_MAX_TASKS)
    reload(config, tmp_path)


def test_time_is_counted_by_the_chosen_runnable_only(config: dict[str, Any], tmp_path: Path) -> None:
    """使わない回数の定数を作らない（MISRA C 2.5）。長い周期の倍数でなくてもよい。"""
    wait_param(config)["value"] = 210
    header = render(reload(config, tmp_path), "ecu_a")["Rte.h"]
    assert "SPEEDSENDER_REPORTMOTION_INPUT_START_WAIT_COUNT ((uint32_t)21U)" in header
    assert "SPEEDSENDER_STEP_INPUT_START_WAIT_COUNT" not in header


def test_longest_tick_is_accepted(config: dict[str, Any], tmp_path: Path) -> None:
    """ほかの時間は周期の倍数でなければ断られるので、設定の時間を全部、周期の倍数にそろえる。"""
    config["tick_ms"] = MAX_TICK_MS
    for entry in (m for m in config["messages"] if "challenge" in m):
        entry["challenge"]["timeout_ms"] = 3 * MAX_TICK_MS
    for swc in (s for ecu in config["ecus"].values() for s in ecu["swcs"]):
        for runnable in swc["runnables"]:
            runnable["period_ms"] = MAX_TICK_MS
        for param in (p for p in swc.get("params", []) if p["name"].endswith("_MS")):
            param["value"] = 3 * MAX_TICK_MS
        for entry in (p for p in swc["ports"] if "max_age_ms" in p):
            entry["max_age_ms"] = 3 * MAX_TICK_MS
    # 鍵の更新は、2周期待つことがある。待つ上限の中に、周期が3つ入らないと、正しい更新を捨てる
    generated = render(reload(config, tmp_path), "ecu_b")["Bsw_Cfg.c"]
    assert ".holdLimitTicks = 3U," in generated
    # SWR-051：次の周期（66 ms）に保存が終わったら、問いは間に合う。この ECU のせいにしない
    assert ".answerLimitTicks = 2U," in generated


def test_hold_limit_is_200_ms(config: dict[str, Any]) -> None:
    """SWR-024：200 ms は、10 ms の周期で 20 回。"""
    assert ".holdLimitTicks = 20U," in render(config, "ecu_b")["Bsw_Cfg.c"]


def test_answer_limit_is_170_ms(config: dict[str, Any]) -> None:
    """SWR-051：保存に 170 ms 以上かかると、返した問いは、相手の 200 ms の期限に間に合わないことがある。"""
    assert ".answerLimitTicks = 17U," in render(config, "ecu_b")["Bsw_Cfg.c"]


def test_longest_tick_is_tested_in_c() -> None:
    """同じ単体テストを、いちばん長い周期でも作る（test_held_tick_66ms）。"""
    build = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
    assert f"target_compile_definitions(test_held_tick_66ms PRIVATE TICK_MS={MAX_TICK_MS}U " in build


def test_io_name_limit_matches_c_code() -> None:
    """C は、io の名前を上限より1文字多く読む。スキーマの上限だけを延ばすと、長い io を受け取れない。"""
    code = (ROOT / "bsw/platform/EcuM_Input.c").read_text(encoding="utf-8")
    schema = SCHEMA.read_text(encoding="utf-8")
    limit = re.search(r'"io": \{ "type": "string", "pattern": "\^\[a-z\]\[a-z0-9_\]\{0,(\d+)\}', schema)
    assert limit
    longest = int(limit[1]) + 1
    assert f"#define WORD_SIZE ({longest + 2}U)" in code  # 1文字多く読み、終わりの印も入れる
    assert f'"set %{longest + 1}s %{longest + 1}s %1s"' in code


def test_message_limit_matches_c_code() -> None:
    header = "".join(p.read_text(encoding="utf-8") for p in (ROOT / "bsw/include").glob("*.h"))
    assert f"#define BSW_MAX_MESSAGES ({BSW_MAX_MESSAGES}U)" in header
    assert f"#define CHALLENGE_LENGTH ({CHALLENGE_LENGTH}U)" in header
    assert f"#define KEYM_UPDATE_LENGTH ({KEYM_UPDATE_LENGTH}U)" in header
    assert f"#define KEYM_STATUS_LENGTH ({KEYM_STATUS_LENGTH}U)" in header
    assert f"#define OS_MAX_TASKS ({OS_MAX_TASKS}U)" in header
    for name, value in BSWM_MOTION.items():
        assert f"#define BSWM_MOTION_{name} ({value}U)" in header


def test_limits_match_the_standard() -> None:
    """標準（04-config-and-generator.md）に書いた上限と、生成器の上限が同じ。片方だけ変えると落ちる。"""
    text = (ROOT / "docs/standard/04-config-and-generator.md").read_text(encoding="utf-8")
    schema = json.loads(SCHEMA.read_text(encoding="utf-8"))["properties"]
    port = schema["ecus"]["additionalProperties"]
    period = port["properties"]["swcs"]["items"]["properties"]["runnables"]["items"]["properties"][
        "period_ms"
    ]
    kind = schema["types"]["items"]["properties"]
    value = kind["values"]["additionalProperties"]
    assert {kind["range"]["properties"][end]["maximum"] for end in ("min", "max")} == {value["maximum"]}
    lengths = schema["messages"]["items"]["properties"]["payload_bytes"]["enum"]
    for sentence in (
        f"メッセージは1つの ECU に 1〜{BSW_MAX_MESSAGES} 個",
        f"1つの ECU のメッセージは{BSW_MAX_MESSAGES}個まで",
        f"使う2つは、中身が {CHALLENGE_LENGTH} バイト",
        f"中身は {KEYM_UPDATE_LENGTH} バイト、返事は {KEYM_STATUS_LENGTH} バイト",
        f"周期（{period['maximum']} ミリ秒まで）",
        f"OS の基本の周期（1〜{MAX_TICK_MS} ミリ秒）",
        f"Runnable は1つの ECU に合わせて {OS_MAX_TASKS} 個まで",
        f"受ける口は{MAX_INPUTS}つまで",
        f"合わせて{MAX_IO}まで",
        f"`payload_bytes`。{'・'.join(map(str, lengths))} バイトのどれか",
        f"値の名前と数（0〜{value['maximum']}。{value['maximum'] + 1} は「読めない値」の印）",
    ):
        assert sentence in text


def test_io_limit_matches_c_code() -> None:
    """生成器の上限が C の配列より大きいと、書けなかった出力の値を、配列の外に覚える（SWR-044）。"""
    source = (ROOT / "bsw/platform/EcuM_Output.c").read_text(encoding="utf-8")
    assert f"#define MAX_IO ({MAX_IO}U)" in source


def test_payload_limit_matches_c_code() -> None:
    """設定で許す長さが C の配列より大きいと、RTE が配列の外に書く。"""
    header = (ROOT / "bsw/include/Bsw_Cfg.h").read_text(encoding="utf-8")
    message = json.loads(SCHEMA.read_text(encoding="utf-8"))["properties"]["messages"]["items"]["properties"]
    limit = max(message["payload_bytes"]["enum"])
    assert f"#define BSW_MAX_PAYLOAD ({limit}U)" in header
    assert message["signals"]["items"]["properties"]["byte"]["maximum"] == limit - 1


def test_invalid_state_from_can_becomes_unknown(config: dict[str, Any], tmp_path: Path) -> None:
    """CAN で受ける状態も、読めない値なら前の値を残さず「分からない」にする。"""
    without_speed(config)
    second_message(config, sender="ecu_a", signals=[{"name": "door", "type": "DoorState", "byte": 0}])
    door = port(config, "ecu_b", "DoorInput")
    del door["io"]
    door["signal"] = "Other.door"
    code = render(reload(config, tmp_path), "ecu_b")["Rte.c"]
    store = code[code.index("Store_SmartUnlock_DoorInput(uint8_t") : code.index("Rte_OnMessage(")]
    assert "Buffer_SmartUnlock_DoorInput = DOORSTATE_UNKNOWN;" in store
    assert "result = Store_SmartUnlock_DoorInput(payload[BYTE_OTHER_DOOR]);" in code


def config_line(config: dict[str, Any], ecu: str, name: str) -> str:
    """Bsw_Messages の1件分を、1行にまとめて返す。"""
    entries = render(config, ecu)["Bsw_Cfg.c"].split("    {")
    return next(" ".join(entry.split()) for entry in entries if f'.name = "{name}"' in entry)


def test_only_sender_transmits(config: dict[str, Any]) -> None:
    assert ".isTx = TRUE" in config_line(config, "ecu_a", "UnlockCmd")
    assert ".isTx = FALSE" in config_line(config, "ecu_b", "UnlockCmd")
    assert ".isTx = FALSE" in config_line(config, "ecu_a", "UnlockChallenge")


@pytest.mark.parametrize("ecu", ["ecu_a", "ecu_b"])
def test_runnables_are_called_by_number(config: dict[str, Any], ecu: str) -> None:
    """決まり50：表は周期だけを持ち、番号のとおりの処理を、名前で呼ぶ。並びは設定の順。"""
    names = [run["name"] for swc in config["ecus"][ecu]["swcs"] for run in swc["runnables"]]
    code = render(config, ecu)["Bsw_Cfg.c"]
    calls = re.findall(r"case (\d+)U:\n\s+(\w+)\(\);\n\s+break;", code)
    assert calls == [(str(number), name) for number, name in enumerate(names)]
    assert re.search(r"default:\n\s+/\*[^*]*\*/\n\s+break;", code), "知らない番号では、何も動かさない"
    assert len(re.findall(r"\.periodTicks = ", code)) == len(names)
    assert ".entry" not in code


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
        assert ".isTx = FALSE" in line
        assert ".isTx = TRUE" in config_line(config, ecu, f"KeyStatus{mine}")
        assert f"KeyUpdate{other}" not in render(config, ecu)["Bsw_Cfg.c"]


def test_message_without_challenge_stays_plain(config: dict[str, Any], tmp_path: Path) -> None:
    without_speed(config)
    second_message(config)
    assert ".role = BSW_ROLE_PLAIN" in config_line(reload(config, tmp_path), "ecu_b", "Other")


def test_yaml_value_reaches_c_code(config: dict[str, Any]) -> None:
    assert (
        "#define SMARTUNLOCK_STEP_RELOCK_TIMEOUT_COUNT ((uint32_t)1000U)" in render(config, "ecu_b")["Rte.h"]
    )
    config["ecus"]["ecu_b"]["swcs"][0]["params"][0]["value"] = 5000
    assert (
        "#define SMARTUNLOCK_STEP_RELOCK_TIMEOUT_COUNT ((uint32_t)500U)" in render(config, "ecu_b")["Rte.h"]
    )


def test_speed_limits_come_from_yaml(config: dict[str, Any]) -> None:
    """SWR-042・SWR-043：5 km/h と 500 ms（10 ms の周期で 50 回）。値を YAML から読まずに確かめる。"""
    files = render(config, "ecu_b")
    assert "#define SMARTUNLOCK_MOVING_SPEED_KMH ((uint32_t)5U)" in files["Rte.h"]
    assert "#define MAX_AGE_TICKS_SMARTUNLOCK_VEHICLESPEED (50U)" in files["Rte.c"]
    params = config["ecus"]["ecu_b"]["swcs"][0]["params"]
    next(p for p in params if p["name"] == "MOVING_SPEED_KMH")["value"] = 7
    speed_port(config)["max_age_ms"] = 300
    files = render(config, "ecu_b")
    assert "#define SMARTUNLOCK_MOVING_SPEED_KMH ((uint32_t)7U)" in files["Rte.h"]
    assert "#define MAX_AGE_TICKS_SMARTUNLOCK_VEHICLESPEED (30U)" in files["Rte.c"]


def test_speed_input_limit_comes_from_yaml(config: dict[str, Any], tmp_path: Path) -> None:
    """SWR-040：200 ms。10 ms と 200 ms の2つの周期で呼ばれる SWC でも、短いほうの倍数なら通る。"""
    name = "#define MAX_AGE_TICKS_SPEEDSENDER_SPEEDINPUT"
    assert f"{name} (20U)" in render(config, "ecu_a")["Rte.c"]
    port(config, "ecu_a", "SpeedInput")["max_age_ms"] = 210
    assert f"{name} (21U)" in render(reload(config, tmp_path), "ecu_a")["Rte.c"]


def test_start_waits_come_from_yaml(config: dict[str, Any]) -> None:
    """SWR-050・SWR-051：起動のあと、一度も届かないときに待つ時間。"""
    header = render(config, "ecu_a")["Rte.h"]
    assert "#define SPEEDSENDER_REPORTMOTION_INPUT_START_WAIT_COUNT ((uint32_t)20U)" in header
    header = render(config, "ecu_b")["Rte.h"]
    assert "#define SMARTUNLOCK_STEP_SPEED_START_WAIT_COUNT ((uint32_t)100U)" in header


def test_state_without_limit_does_not_expire(config: dict[str, Any], tmp_path: Path) -> None:
    """期限を書かない口は、時計を見ない。届かなくても、最後の値が残る。"""
    entry = port(config, "ecu_a", "SpeedInput")
    del entry["max_age_ms"], entry["report_lost"]
    assert "Os_GetTick" not in render(reload(config, tmp_path), "ecu_a")["Rte.c"]


@pytest.mark.parametrize("ecu", ["ecu_a", "ecu_b"])
def test_only_chosen_ports_tell_that_nothing_comes(config: dict[str, Any], ecu: str) -> None:
    """SWR-050・SWR-051：届かないことを戻り値で返すのは、report_lost を書いた口だけ。ドアは今までどおり。"""
    code = render(config, ecu)["Rte.c"]
    functions = re.findall(r"^Std_ReturnType (Rte_Read_\w+)\(.*?^}", code, re.MULTILINE | re.DOTALL)
    bodies = re.findall(r"^Std_ReturnType Rte_Read_\w+\(.*?^}", code, re.MULTILINE | re.DOTALL)
    telling = {name for name, body in zip(functions, bodies, strict=True) if "CheckArrival_" in body}
    wanted = {"ecu_a": "Rte_Read_SpeedSender_SpeedInput", "ecu_b": "Rte_Read_SmartUnlock_VehicleSpeed"}
    assert telling == {wanted[ecu]}


def test_door_limit_comes_from_yaml(config: dict[str, Any]) -> None:
    """SWR-007：200 ms（10 ms の周期で 20 回）。値を YAML から読まずに確かめる。"""
    assert "#define MAX_AGE_TICKS_SMARTUNLOCK_DOORINPUT (20U)" in render(config, "ecu_b")["Rte.c"]


def test_lock_times_come_from_yaml(config: dict[str, Any]) -> None:
    """SWR-052・SWR-053：期限と待ちは 200 ms、確かめは 300 ms、3回まで、そのあと2回ずつ。"""
    assert "#define MAX_AGE_TICKS_SMARTUNLOCK_LOCKINPUT (20U)" in render(config, "ecu_b")["Rte.c"]
    header = render(config, "ecu_b")["Rte.h"]
    assert "#define SMARTUNLOCK_STEP_LOCK_START_WAIT_COUNT ((uint32_t)20U)" in header
    assert "#define SMARTUNLOCK_STEP_LOCK_CHECK_COUNT ((uint32_t)30U)" in header
    assert "#define SMARTUNLOCK_LOCK_TRIES ((uint32_t)3U)" in header
    assert "#define SMARTUNLOCK_RELOCK_TRIES ((uint32_t)2U)" in header


def test_only_lock_command_is_dropped_when_not_written(config: dict[str, Any]) -> None:
    """SWR-044：書けなければ捨てるのは、錠への指示だけ。ほかの値は、今までどおり覚えて出し直す。"""
    for ecu, dropped in (("ecu_a", []), ("ecu_b", ["lock_command"])):
        assert re.findall(r"FALSE, /\* (\w+) \*/", render(config, ecu)["Bsw_Cfg.c"]) == dropped


def test_both_ecus_use_same_moving_speed(config: dict[str, Any]) -> None:
    """SWR-036：2つの ECU の「走行中」は、どちらも 5 km/h から。値を YAML から読まずに確かめる。"""
    for ecu, swc in [("ecu_a", "SPEEDSENDER"), ("ecu_b", "SMARTUNLOCK")]:
        assert f"#define {swc}_MOVING_SPEED_KMH ((uint32_t)5U)" in render(config, ecu)["Rte.h"]


def test_speed_messages_use_their_own_key(config: dict[str, Any]) -> None:
    """車速には専用の鍵を使う。解錠用と同じにすると、片方の ECU だけ鍵を替えた間に、車速が届かなくなる。"""
    ids = {k["name"]: k["id"] for k in config["keys"]}
    assert ids["SPEED"] == SPEED_KEY_ID
    for name in ("VehicleSpeed", "SpeedStart", "SpeedChallenge"):
        assert message(config, name)["key"] == "SPEED"
        for ecu in ("ecu_a", "ecu_b"):
            assert f".keyId = {SPEED_KEY_ID}U" in config_line(config, ecu, name)


def test_motion_goes_to_bsw_without_key_words(config: dict[str, Any]) -> None:
    """SWR-036：SWC は車の状態だけを知らせる。何に使われるか（鍵の更新）は、口の名前にも出ない。"""
    for ecu, swc in [("ecu_a", "SpeedSender"), ("ecu_b", "SmartUnlock")]:
        files = render(config, ecu)
        assert f"Std_ReturnType Rte_Write_{swc}_VehicleMotion(VehicleMotion_t value);" in files["Rte.h"]
        assert "BswM_SetVehicleMotion(value);" in files["Rte.c"]
        for word in ("update", "keym", "bswm", "secpdu", "unlock_cmd"):
            assert word not in files["Rte.h"].lower()


@pytest.mark.parametrize(
    ("low", "high", "expected"),
    [
        (0, 250, ["if (value <= RANGE_MAX_VEHICLESPEED)", "#define RANGE_MAX_VEHICLESPEED (250U)"]),
        (0, 0, ["if (value <= RANGE_MAX_VEHICLESPEED)", "#define RANGE_MAX_VEHICLESPEED (0U)"]),
        (
            3,
            9,
            [
                "if ((value >= RANGE_MIN_VEHICLESPEED) && (value <= RANGE_MAX_VEHICLESPEED))",
                "#define RANGE_MIN_VEHICLESPEED (3U)",
                "#define RANGE_MAX_VEHICLESPEED (9U)",
            ],
        ),
    ],
)
def test_range_reaches_c_code(config: dict[str, Any], low: int, high: int, expected: list[str]) -> None:
    value_type(config, "VehicleSpeed")["range"] = {"min": low, "max": high}
    code = render(config, "ecu_b")["Rte_Valid.c"]
    assert [text for text in expected if text not in code] == []


@pytest.mark.parametrize(
    ("low", "expected"), [(0, "(value <= {0})"), (3, "((value >= {1}) && (value <= {0}))")]
)
def test_type_name_does_not_turn_the_range_around(config: dict[str, Any], low: int, expected: str) -> None:
    """型の名前に Min_ が入っても、上限は <= のまま。逆になると、範囲の外の値を SWC に渡す。"""
    min_in_type_name(config)
    value_type(config, "Min_Speed")["range"]["min"] = low
    code = render(config, "ecu_b")["Rte_Valid.c"]
    assert "if " + expected.format("RANGE_MAX_MIN_SPEED", "RANGE_MIN_MIN_SPEED") in code


def test_ecu_a_does_not_know_door_or_lock(config: dict[str, Any]) -> None:
    header = render(config, "ecu_a")["Rte.h"]
    assert "KeyRequest_t" in header
    assert "DoorState_t" not in header
    assert "LockCommand_t" not in header


def test_generated_code_uses_one_spelling(config: dict[str, Any]) -> None:
    """同じ SWC・型・メッセージを、2通りに書かない。"""
    for ecu in ("ecu_a", "ecu_b"):
        code = "".join(render(config, ecu).values())
        assert "SMART_UNLOCK" not in code
        assert "MESSAGE_VEHICLE_SPEED" not in code


def test_generated_code_does_not_name_a_wrong_source(config: dict[str, Any]) -> None:
    """--config で別のファイルを渡した人に、違う正本を教えない。"""
    assert "system.yaml" not in "".join(render(config, "ecu_b").values())


def test_same_config_gives_same_code_and_is_not_rewritten(config: dict[str, Any], tmp_path: Path) -> None:
    assert len(write_all(config, tmp_path)) == GENERATED_FILES
    assert write_all(config, tmp_path) == []


def test_cli_reports_error_with_exit_code(tmp_path: Path, capsys: pytest.CaptureFixture[str]) -> None:
    bad = tmp_path / "bad.yaml"
    bad.write_text("schema_version: 1\n", encoding="utf-8")
    assert cli.main(["check", "--config", str(bad), "--schema", str(SCHEMA)]) == 1
    assert "設定の誤り" in capsys.readouterr().err
    assert cli.main(["check", "--config", str(CONFIG), "--schema", str(SCHEMA)]) == 0
