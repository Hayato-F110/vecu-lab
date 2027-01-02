"""生成器のテストで使う設定の組。合わせると、テンプレートの分かれ道を全部通る。

今の設定（config/system.yaml）だけで試すと、設定を変えた人が、悪いコードに初めて出会うことになる。
"""

from collections.abc import Callable
from typing import Any

from broken import first_swc, port, second_message, value_type, without_speed
from vecugen.model import MAX_INPUTS

Config = dict[str, Any]


def add_plain_message(c: Config, type_name: str, byte: int = 0) -> None:
    """ecu_a から ecu_b への、問いを使わないメッセージ Other を足す。"""
    second_message(c, signals=[{"name": "value", "type": type_name, "byte": byte}])


def _receive_other(c: Config, type_name: str, **changes: Any) -> None:
    without_speed(c)
    add_plain_message(c, type_name, byte=7)  # 中身の最後の位置
    entry = {"name": "OtherInput", "direction": "in", "type": type_name, "signal": "Other.value", **changes}
    first_swc(c, "ecu_b")["ports"].append(entry)


def _range(low: int, high: int) -> Callable[[Config], None]:
    return lambda c: value_type(c, "VehicleSpeed").update(range={"min": low, "max": high})


def min_in_type_name(c: Config) -> None:
    """車速の型の名前に Min_ を入れる。上限の定数の名前に「_MIN_」が入る。"""
    value_type(c, "VehicleSpeed").update(name="Min_Speed")
    signals = [s for m in c["messages"] for s in m.get("signals", [])]
    ports = [p for ecu in c["ecus"].values() for swc in ecu["swcs"] for p in swc["ports"]]
    for user in signals + ports:
        if user.get("type") == "VehicleSpeed":
            user.update(type="Min_Speed")


def _long_names(c: Config) -> None:
    """名前の長さの上限。"""
    message, signal, io = "M" + "essage" * 5, "s" + "ignal0" * 5, "i" + "o_name" * 5
    c["messages"][0].update(name=message)
    c["messages"][0]["signals"][0].update(name=signal)
    for ecu in ("ecu_a", "ecu_b"):
        port(c, ecu, "UnlockRequest").update(signal=f"{message}.{signal}")
    first_swc(c, "ecu_b").update(name="S" + "wcName" * 5)
    first_swc(c, "ecu_b")["runnables"][0].update(name="R" + "unName" * 5)
    port(c, "ecu_b", "VehicleSpeed").update(name="P" + "ortNam" * 5)
    port(c, "ecu_b", "DoorInput").update(io=io)


def _only_can_inputs(c: Config) -> None:
    ports = first_swc(c, "ecu_b")["ports"]
    ports.remove(port(c, "ecu_b", "DoorInput"))


def _no_can_inputs(c: Config) -> None:
    ports = first_swc(c, "ecu_b")["ports"]
    ports[:] = [p for p in ports if not (p["direction"] == "in" and "signal" in p)]


def _no_inputs(c: Config) -> None:
    """値を出すだけの ECU。受け取る口が1つもない。"""
    for swc in c["ecus"]["ecu_a"]["swcs"]:
        swc["ports"] = [entry for entry in swc["ports"] if entry["direction"] == "out"]
    lock = next(
        entry for entry in first_swc(c, "ecu_b")["ports"] if entry["direction"] == "out" and "io" in entry
    )
    first_swc(c, "ecu_a")["ports"].append(dict(lock))


def _most_inputs(c: Config) -> None:
    """io から受ける口の上限。C の決まり（複雑さの上限）に、ちょうど収まる。2つは、もうある。"""
    door = port(c, "ecu_b", "DoorInput")
    first_swc(c, "ecu_b")["ports"] += [
        {**door, "name": f"In{i}", "io": f"in_{i}"} for i in range(MAX_INPUTS - 2)
    ]


# BSW の C の中だけで使う名前。test_generated_code.py が、今もあることを確かめる
INSIDE_BSW = ("RunRealTime", "Running", "SaveJob", "Finish")


def _names_inside_bsw(c: Config) -> None:
    """BSW の C の中だけで使う名前（static の関数・変数と型）と、同じ名前の Runnable。"""
    names = iter(INSIDE_BSW)
    for ecu in c["ecus"].values():
        for swc in ecu["swcs"]:
            for runnable in swc["runnables"]:
                old, new = runnable["name"], next(names)
                runnable.update(name=new)
                for param in (p for p in swc.get("params", []) if p.get("runnable") == old):
                    param.update(runnable=new)


VARIANTS: dict[str, Callable[[Config], Any]] = {
    "今の設定": lambda c: None,
    "CAN から受け取らない ecu_b": _no_can_inputs,
    "受け取る口のない ecu_a": _no_inputs,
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
    "範囲が 0 だけ": _range(0, 0),
    "型の名前に Min_ が入る": min_in_type_name,
    "範囲がない": lambda c: value_type(c, "VehicleSpeed").pop("range"),
    "UNKNOWN も NONE もある出来事": lambda c: value_type(c, "KeyRequest")["values"].update(UNKNOWN=9),
    "SWC の値がない": lambda c: first_swc(c, "ecu_b").pop("params"),
    "値を20個足した型": lambda c: value_type(c, "DoorState")["values"].update(
        {f"V{i}": 100 + i for i in range(20)}
    ),
    "いちばん長い名前": _long_names,
    "BSW の中の名前と同じ Runnable": _names_inside_bsw,
    "io から受ける口が上限まで": _most_inputs,
}
