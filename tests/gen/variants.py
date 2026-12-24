"""生成器のテストで使う設定の組。合わせると、テンプレートの分かれ道を全部通る。

今の設定（config/system.yaml）だけで試すと、設定を変えた人が、悪いコードに初めて出会うことになる。
"""

from collections.abc import Callable
from typing import Any

from broken import port, second_message, without_speed
from vecugen.model import MAX_INPUTS

Config = dict[str, Any]


def _swc(c: Config, ecu: str) -> Config:
    swc: Config = c["ecus"][ecu]["swcs"][0]
    return swc


def _type(c: Config, name: str) -> Config:
    found: Config = next(t for t in c["types"] if t["name"] == name)
    return found


def add_plain_message(c: Config, type_name: str, byte: int = 0) -> None:
    """ecu_a から ecu_b への、問いを使わないメッセージ Other を足す。"""
    second_message(c, signals=[{"name": "value", "type": type_name, "byte": byte}])


def _receive_other(c: Config, type_name: str, **changes: Any) -> None:
    without_speed(c)
    add_plain_message(c, type_name, byte=7)
    entry = {"name": "OtherInput", "direction": "in", "type": type_name, "signal": "Other.value", **changes}
    _swc(c, "ecu_b")["ports"].append(entry)


def _range(low: int, high: int) -> Callable[[Config], None]:
    return lambda c: _type(c, "VehicleSpeed").update(range={"min": low, "max": high})


def _long_names(c: Config) -> None:
    """名前の長さの上限（31文字）。"""
    message, signal, io = "M" + "essage" * 5, "s" + "ignal0" * 5, "i" + "o_name" * 5
    c["messages"][0].update(name=message)
    c["messages"][0]["signals"][0].update(name=signal)
    for ecu in ("ecu_a", "ecu_b"):
        port(c, ecu, "UnlockRequest").update(signal=f"{message}.{signal}")
    _swc(c, "ecu_b").update(name="S" + "wcName" * 5)
    _swc(c, "ecu_b")["runnables"][0].update(name="R" + "unName" * 5)
    port(c, "ecu_b", "VehicleSpeed").update(name="P" + "ortNam" * 5)
    port(c, "ecu_b", "DoorInput").update(io=io)


def _only_can_inputs(c: Config) -> None:
    ports = _swc(c, "ecu_b")["ports"]
    ports.remove(port(c, "ecu_b", "DoorInput"))


def _no_can_inputs(c: Config) -> None:
    ports = _swc(c, "ecu_b")["ports"]
    ports[:] = [p for p in ports if not (p["direction"] == "in" and "signal" in p)]


def _most_inputs(c: Config) -> None:
    """io から受ける口の上限。C の決まり（複雑さは10まで）に、ちょうど収まる。"""
    door = port(c, "ecu_b", "DoorInput")
    _swc(c, "ecu_b")["ports"] += [{**door, "name": f"In{i}", "io": f"in_{i}"} for i in range(MAX_INPUTS - 1)]


VARIANTS: dict[str, Callable[[Config], Any]] = {
    "今の設定": lambda c: None,
    "CAN から受け取らない ecu_b": _no_can_inputs,
    "入力（io）のない ecu_b": _only_can_inputs,
    "NONE のない出来事を CAN から受ける": lambda c: _receive_other(c, "UnlockDenied", kind="event"),
    "NONE のない出来事を io から受ける": lambda c: port(c, "ecu_a", "KeyInput").update(type="UnlockDenied"),
    "UNKNOWN のない状態を CAN から受ける": lambda c: _receive_other(
        c, "LockCommand", kind="state", initial="LOCK"
    ),
    "UNKNOWN のある状態を、期限なしで CAN から受ける": lambda c: _receive_other(
        c, "DoorState", kind="state", initial="UNKNOWN"
    ),
    "期限のある状態を1つだけ CAN から受ける": lambda c: _receive_other(
        c, "DoorState", kind="state", initial="UNKNOWN", max_age_ms=300
    ),
    "範囲が 0 から": _range(0, 100),
    "範囲が 0 以外から": _range(3, 9),
    "範囲がない": lambda c: _type(c, "VehicleSpeed").pop("range"),
    "UNKNOWN も NONE もある出来事": lambda c: _type(c, "KeyRequest")["values"].update(UNKNOWN=9),
    "SWC の値がない": lambda c: _swc(c, "ecu_b").pop("params"),
    "値が20個の型": lambda c: _type(c, "DoorState")["values"].update({f"V{i}": 100 + i for i in range(20)}),
    "31文字の名前": _long_names,
    "io から受ける口が上限まで": _most_inputs,
}
