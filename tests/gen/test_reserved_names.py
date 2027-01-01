"""C にできない名前のテスト：C の言葉・BSW の名前・改行のある名前を、ビルドの前に、理由つきで断る。"""

import re
from collections.abc import Callable
from typing import Any

import pytest
from broken import CONFIG, ROOT, SCHEMA, first_swc, port, reload
from vecugen.model import ConfigError, load
from vecugen.reserved import BSW_NAMES, C_WORDS

Config = dict[str, Any]
C_WORD = "C の言葉"
BSW_NAME = "BSW の名前"
GENERATED = "生成する関数の引数"
CASE_ONLY = "大文字と小文字だけが違う"
NEW_LINE = "does not match"  # スキーマの形の誤り。どの欄かも一緒に出る


def _runnable(name: str) -> Callable[[Config], None]:
    return lambda c: first_swc(c, "ecu_b")["runnables"][0].update(name=name)


def _type(name: str, value: str = "FIRST") -> Callable[[Config], None]:
    """新しい型を足し、ecu_b から出す口で使う。"""

    def change(c: Config) -> None:
        c["types"].append({"name": name, "base": "uint8", "values": {value: 0}})
        output = {**port(c, "ecu_b", "LockOutput"), "name": "Extra", "io": "extra", "type": name}
        first_swc(c, "ecu_b")["ports"].append(output)

    return change


def _second_runnable(name: str) -> Callable[[Config], None]:
    """ecu_b の Runnable を2つにする。1つ目は Step。"""

    def change(c: Config) -> None:
        runnables = first_swc(c, "ecu_b")["runnables"]
        runnables[0].update(name="Step")
        runnables.append({**runnables[0], "name": name})

    return change


def _second_port(name: str) -> Callable[[Config], None]:
    def change(c: Config) -> None:
        output = {**port(c, "ecu_b", "LockOutput"), "name": name, "io": "extra"}
        first_swc(c, "ecu_b")["ports"].append(output)

    return change


def _state_and_event(state: str, event: str) -> Callable[[Config], None]:
    """ecu_b に、io から受ける状態の口と、出来事の口を足す。"""

    def change(c: Config) -> None:
        base = {"direction": "in", "io": "extra_state"}
        door = {**base, "name": state, "kind": "state", "type": "DoorState", "initial": "UNKNOWN"}
        key = {**base, "name": event, "kind": "event", "type": "KeyRequest", "io": "extra_event"}
        first_swc(c, "ecu_b")["ports"] += [door, key]

    return change


def _param(swc: str, name: str) -> Callable[[Config], None]:
    return lambda c: first_swc(c, "ecu_b").update(name=swc, params=[{"name": name, "value": 1}])


def _rename_ecu(c: Config) -> None:
    c["ecus"]["ecu_c\n"] = c["ecus"]["ecu_b"]


# 名前 → （設定の変え方、誤りの文に入るはずの、名前と理由）
UNUSABLE: dict[str, tuple[Callable[[Config], Any], str, str]] = {
    "Runnable が予約語": (_runnable("int"), "Runnable int", C_WORD),
    "型が予約語": (_type("int"), "型 int", C_WORD),
    "Runnable が標準の型の値": (_runnable("true"), "Runnable true", C_WORD),
    "型に _t を付けると、標準の型": (_type("uint16"), "型 uint16", C_WORD),
    "型に _t を付けると、ポインターの大きさの型": (_type("uintptr"), "型 uintptr", C_WORD),
    "型に _t を付けると、stddef.h の型": (_type("ptrdiff"), "型 ptrdiff", C_WORD),
    "Runnable が BSW の関数": (_runnable("Os_Start"), "Runnable Os_Start", BSW_NAME),
    "Runnable が BSW の定数": (_runnable("E_OK"), "Runnable E_OK", BSW_NAME),
    "型が BSW の型": (_type("Std_ReturnType"), "型 Std_ReturnType", BSW_NAME),
    "型の値が BSW の定数": (_type("E", "OK"), "定数 E_OK", BSW_NAME),
    "型の値が、大文字にすると BSW の列挙の値": (_type("Nvm", "BUSY"), "定数 NVM_BUSY", BSW_NAME),
    "SWC の値が BSW の定数": (_param("Bsw", "MAX_MESSAGES"), "定数 BSW_MAX_MESSAGES", BSW_NAME),
    # 生成した C は手で直せないので、C の決まり49で落ちる名前は、設定の段階で断る
    # Os_CallTask の引数 index が、同じ名前の関数を隠し、呼べなくなる
    "Runnable が、呼ぶ関数の引数": (_runnable("index"), "Runnable index", GENERATED),
    "Runnable が、生成した共通の関数": (_runnable("WriteIo"), "Runnable WriteIo", "生成する関数と重なる"),
    "Runnable と、生成した共通の関数": (_runnable("Writeio"), "Writeio と WriteIo は", CASE_ONLY),
    "Runnable と、呼ぶ関数の引数 index": (_runnable("Index"), "Index と index は", CASE_ONLY),
    "2つの Runnable": (_second_runnable("step"), "Step と step", CASE_ONLY),
    "Runnable と、生成した関数の引数 value": (_runnable("Value"), "Value と value は", CASE_ONLY),
    "Runnable と、型に _t を付けた名前": (_runnable("doorstate_t"), "DoorState_t と doorstate_t", CASE_ONLY),
    "2つの型": (_type("doorstate"), "DoorState_t と doorstate_t", CASE_ONLY),
    "2つの口": (
        _second_port("lockoutput"),
        "Rte_Write_SmartUnlock_LockOutput と Rte_Write_SmartUnlock_lockoutput",
        CASE_ONLY,
    ),
    # 関数の名前は Rte_Read_… と Rte_Receive_… で違うが、Rte.c の中の変数の名前は違わない
    "状態の口と、出来事の口": (
        _state_and_event("Extra", "extra"),
        "Buffer_SmartUnlock_Extra と Buffer_SmartUnlock_extra",
        CASE_ONLY,
    ),
    "Runnable に改行": (_runnable("Step\n"), "runnables", NEW_LINE),
    "型に改行": (_type("Extra\n"), "types", NEW_LINE),
    "型の値に改行": (_type("Extra", "FIRST\n"), "types", NEW_LINE),
    "鍵に改行": (lambda c: c["keys"][0].update(name="UNLOCK_CMD\n"), "keys", NEW_LINE),
    "io に改行": (lambda c: port(c, "ecu_b", "DoorInput").update(io="door_state\n"), "io", NEW_LINE),
    "信号のつなぎ先に改行": (
        lambda c: port(c, "ecu_b", "UnlockRequest").update(signal="UnlockCmd.request\n"),
        "signal",
        NEW_LINE,
    ),
    "ECU に改行": (_rename_ecu, "ecus", NEW_LINE),
}


@pytest.fixture
def config() -> Config:
    return load(CONFIG, SCHEMA)


@pytest.mark.parametrize("name", UNUSABLE)
def test_unusable_name_is_rejected_with_reason(name: str, config: Config, tmp_path: Any) -> None:
    """どの名前が、なぜ使えないかが、同じ1つの誤りに出る。"""
    change, where, reason = UNUSABLE[name]
    change(config)
    with pytest.raises(ConfigError) as error:
        reload(config, tmp_path)
    assert any(where in problem and reason in problem for problem in error.value.problems)


@pytest.mark.parametrize(
    "change",
    [
        _runnable("Integer"),
        _runnable("Indexes"),
        _runnable("Os_StartUp"),
        _type("Unit"),
        _type("E", "OKAY"),
        _param("Bsw", "MAX_SPEED"),
        _second_runnable("Steps"),
        _second_port("LockOutputs"),
        _type("Doors"),
        _state_and_event("Extra", "Extras"),
    ],
)
def test_similar_name_is_accepted(change: Callable[[Config], None], config: Config, tmp_path: Any) -> None:
    """一部が同じだけの名前は、断らない。"""
    change(config)
    reload(config, tmp_path)


def _header_names() -> set[str]:
    """bsw/include のヘッダーが決める名前の全部（定数・列挙の値・型・変数・関数）。"""
    found: set[str] = set()
    for header in (ROOT / "bsw/include").glob("*.h"):
        text = re.sub(r"/\*.*?\*/", "", header.read_text(encoding="utf-8"), flags=re.DOTALL)
        found |= set(re.findall(r"^#define (\w+)", text, re.MULTILINE))
        text = re.sub(r"^#.*$", "", text, flags=re.MULTILINE)
        for body in re.findall(r"enum\s*\{(.*?)\}", text, re.DOTALL):
            found |= set(re.findall(r"^\s*(\w+)", body, re.MULTILINE))
        text = re.sub(r"\{.*?\}", "", text, flags=re.DOTALL)
        for declaration in filter(None, map(str.strip, text.split(";"))):
            match = re.match(r"[\w\s*]+?(\w+)\s*(?:\(|\[|$)", declaration)
            assert match, f"読めない宣言：{declaration}"
            found.add(match[1])
    return found


def test_bsw_names_match_headers() -> None:
    """ヘッダーに名前を足す・消すと落ちる。落ちたら、reserved.py の BSW_NAMES を直す。"""
    assert _header_names() == BSW_NAMES


def test_c_words_have_no_bsw_name() -> None:
    assert not C_WORDS & BSW_NAMES
