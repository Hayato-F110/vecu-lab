"""生成する C の定数の名前の一覧。重なりを、コンパイラーより先に見つけるために使う。

Rte.h の定数（型の値・SWC の値・周期）は、ひな形（Rte.h.j2）が同じ書き方で組み立てる。
この一覧と生成した C が食い違わないことは、tests/gen/test_generated_code.py が確かめる。
"""

from typing import Any

Config = dict[str, Any]


def _upper(name: str) -> str:
    """Rte.h の定数と同じ書き方。TypeName は TYPENAME にする。"""
    return name.upper()


def io_macro(io: str) -> str:
    return f"IO_{_upper(io)}"


def message_macro(message: str) -> str:
    return f"MESSAGE_{_upper(message)}"


def byte_macro(message: str, signal: str) -> str:
    return f"BYTE_{_upper(message)}_{_upper(signal)}"


def max_age_macro(swc: str, port: str) -> str:
    return f"MAX_AGE_TICKS_{_upper(swc)}_{_upper(port)}"


def port_id(swc: str, port: str) -> str:
    """口ごとの C の名前。関数と変数の名前に入る。"""
    return f"{swc}_{port}"


def is_time(param: Config) -> bool:
    """SWC の値のうち、時間（ミリ秒）のもの。名前の終わりで見分ける。"""
    return bool(param["name"].endswith("_MS"))


def has_time(swc: Config) -> bool:
    """周期の定数は、時間の値を持つ SWC にだけ作る（使わない定数を作らない。MISRA C 2.5）。"""
    return any(is_time(p) for p in swc.get("params", []))


def macros(config: Config, ecu_name: str) -> list[str]:
    """1つの ECU の生成したコードに出る定数の名前の全部。重なりがあれば、2回出る。"""
    swcs = config["ecus"][ecu_name]["swcs"]
    used = {p["type"] for s in swcs for p in s["ports"]}
    found = ["RTE_H", "RTE_TICK_MS"]
    found += [f"{t['name'].upper()}_{v}" for t in config["types"] if t["name"] in used for v in t["values"]]
    for swc in swcs:
        found += [f"{swc['name'].upper()}_{p['name']}" for p in swc.get("params", [])]
        if has_time(swc):
            found += [f"{r['name'].upper()}_PERIOD_MS" for r in swc["runnables"]]
        for port in swc["ports"]:
            if "io" in port:
                found.append(io_macro(port["io"]))
            if "signal" in port:
                message, signal = port["signal"].split(".")
                found += [message_macro(message), byte_macro(message, signal)]
            if "max_age_ms" in port:
                found.append(max_age_macro(swc["name"], port["name"]))
    return found
