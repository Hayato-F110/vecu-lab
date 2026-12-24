"""生成器のテストで使う設定の組。合わせると、テンプレートの分かれ道を全部通る。

今の設定（config/system.yaml）だけで試すと、設定を変えた人が、悪いコードに初めて出会うことになる。
"""

import copy
from collections.abc import Callable
from typing import Any

Config = dict[str, Any]


def _swc(c: Config, ecu: str) -> Config:
    swc: Config = c["ecus"][ecu]["swcs"][0]
    return swc


def _port(c: Config, ecu: str, name: str) -> Config:
    port: Config = next(p for p in _swc(c, ecu)["ports"] if p["name"] == name)
    return port


def _type(c: Config, name: str) -> Config:
    found: Config = next(t for t in c["types"] if t["name"] == name)
    return found


def drop_speed(c: Config) -> None:
    """車速の3つを外す。ECU のメッセージは8個までなので、試験用のメッセージを足す場所を空ける。"""
    names = ("VehicleSpeed", "SpeedStart", "SpeedChallenge")
    c["messages"] = [m for m in c["messages"] if m["name"] not in names]
    for swc in (s for ecu in c["ecus"].values() for s in ecu["swcs"]):
        swc["ports"] = [p for p in swc["ports"] if p.get("signal") != "VehicleSpeed.speed"]


def add_plain_message(c: Config, type_name: str, byte: int = 0) -> None:
    """ecu_a から ecu_b への、問いを使わないメッセージ Other を足す。"""
    plain = {k: v for k, v in copy.deepcopy(c["messages"][0]).items() if k != "challenge"}
    signals = [{"name": "value", "type": type_name, "byte": byte}]
    c["messages"].append({**plain, "name": "Other", "can_id": 1, "data_id": 1, "signals": signals})


def _receive_other(c: Config, type_name: str, **port: Any) -> None:
    drop_speed(c)
    add_plain_message(c, type_name, byte=7)
    entry = {"name": "OtherInput", "direction": "in", "type": type_name, "signal": "Other.value", **port}
    _swc(c, "ecu_b")["ports"].append(entry)


def _range(low: int, high: int) -> Callable[[Config], None]:
    return lambda c: _type(c, "VehicleSpeed").update(range={"min": low, "max": high})


def _long_names(c: Config) -> None:
    """名前の長さの上限（31文字）。"""
    message, signal, io = "M" + "essage" * 5, "s" + "ignal0" * 5, "i" + "o_name" * 5
    c["messages"][0].update(name=message)
    c["messages"][0]["signals"][0].update(name=signal)
    for ecu in ("ecu_a", "ecu_b"):
        _port(c, ecu, "UnlockRequest").update(signal=f"{message}.{signal}")
    _swc(c, "ecu_b").update(name="S" + "wcName" * 5)
    _swc(c, "ecu_b")["runnables"][0].update(name="R" + "unName" * 5)
    _port(c, "ecu_b", "VehicleSpeed").update(name="P" + "ortNam" * 5)
    _port(c, "ecu_b", "DoorInput").update(io=io)


def _only_can_inputs(c: Config) -> None:
    ports = _swc(c, "ecu_b")["ports"]
    ports.remove(_port(c, "ecu_b", "DoorInput"))


def _no_can_inputs(c: Config) -> None:
    ports = _swc(c, "ecu_b")["ports"]
    ports[:] = [p for p in ports if not (p["direction"] == "in" and "signal" in p)]


VARIANTS: dict[str, Callable[[Config], Any]] = {
    "今の設定": lambda c: None,
    "CAN から受け取らない ecu_b": _no_can_inputs,
    "入力（io）のない ecu_b": _only_can_inputs,
    "NONE のない出来事を CAN から受ける": lambda c: _receive_other(c, "UnlockDenied", kind="event"),
    "NONE のない出来事を io から受ける": lambda c: _port(c, "ecu_a", "KeyInput").update(type="UnlockDenied"),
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
}
