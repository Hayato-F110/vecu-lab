"""生成する C の定数の名前の一覧。重なりを、コンパイラーより先に見つけるために使う。

Rte.h の定数（型の値・SWC の値・周期）は、ひな形（Rte.h.j2）が同じ書き方で組み立てる。
この一覧と生成した C が食い違わないことは、tests/gen/test_generated_code.py が確かめる。
"""

from typing import Any

Config = dict[str, Any]

# 口の向きと種類 → RTE の関数の名前（AUTOSAR の呼び方に合わせる）
PORT_VERBS = {
    ("in", "event"): "Receive",
    ("in", "state"): "Read",
    ("out", "event"): "Send",
    ("out", "state"): "Write",
}

# Os_CallTask の引数（Bsw_Cfg.c.j2）。Runnable が同じ名前だと、隠れて呼べなくなる
CALL_ARGUMENT = "index"
# Rte.c（Rte.c.j2）の中の共通の関数。Runnable が同じ名前だと、static でない宣言とぶつかる
WRITE_IO = "WriteIo"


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


def range_macros(value_type: Config) -> list[tuple[str, int, str]]:
    """型の range の下限と上限の、定数の名前・値・確かめる記号。

    符号なしの数で「0 以上」を確かめると、いつも真になり、コンパイラーが警告するので、下限の 0 は作らない。
    記号を一緒に返すのは、型の名前にも MIN が入りうるので、名前からは見分けられないため。
    """
    ends = value_type.get("range", {})
    name = _upper(value_type["name"])
    found = []
    if ends.get("min"):
        found.append((f"RANGE_MIN_{name}", ends["min"], ">="))
    if "max" in ends:
        found.append((f"RANGE_MAX_{name}", ends["max"], "<="))
    return found


def port_id(swc: str, port: str) -> str:
    """口ごとの C の名前。関数と変数の名前に入る。"""
    return f"{swc}_{port}"


def port_function(swc: str, port: Config) -> str:
    """SWC が呼ぶ、口の関数の名前。"""
    return f"Rte_{PORT_VERBS[port['direction'], port['kind']]}_{port_id(swc, port['name'])}"


def declared(config: Config, ecu_name: str) -> list[str]:
    """生成した RTE の名前のうち、設定で変わるもの（型・Runnable・口の関数）。

    引数の value・index と、共通の関数も入れる。

    Rte.c の中だけの名前は、受ける口ごとに Buffer_ だけを入れる。Store_ などは、頭が違うだけで同じ組になる。
    定数は macros が返す。
    """
    swcs = config["ecus"][ecu_name]["swcs"]
    found = [f"{t['name']}_t" for t in config["types"]]
    found += [r["name"] for s in swcs for r in s["runnables"]]
    found += [port_function(s["name"], p) for s in swcs for p in s["ports"]]
    # 状態の口と出来事の口は、関数の名前（Rte_Read_・Rte_Receive_）では比べられない
    found += [
        f"Buffer_{port_id(s['name'], p['name'])}" for s in swcs for p in s["ports"] if p["direction"] == "in"
    ]
    return [*found, "value", CALL_ARGUMENT, WRITE_IO]


def is_time(param: Config) -> bool:
    """SWC の値のうち、時間（ミリ秒）のもの。名前の終わりで見分ける。"""
    return bool(param["name"].endswith("_MS"))


def counted_by(param: Config, runnable: Config) -> bool:
    """時間の値を、この Runnable で数えるか。書いていなければ、全部の Runnable で数える。"""
    return bool(param.get("runnable", runnable["name"]) == runnable["name"])


def param_macros(swc: Config) -> list[tuple[str, int]]:
    """SWC の値の定数。時間は、その長さに Runnable を呼ぶ回数にする（C の側で割り算をしない）。"""
    found = []
    for p in swc.get("params", []):
        if is_time(p):
            name = p["name"].removesuffix("_MS")
            found += [
                (f"{r['name'].upper()}_{name}_COUNT", p["value"] // r["period_ms"])
                for r in swc["runnables"]
                if counted_by(p, r)
            ]
        else:
            found.append((f"{swc['name'].upper()}_{p['name']}", p["value"]))
    return found


def macros(config: Config, ecu_name: str) -> list[str]:
    """1つの ECU の生成したコードに出る定数の名前の全部。重なりがあれば、2回出る。"""
    swcs = config["ecus"][ecu_name]["swcs"]
    used = {p["type"] for s in swcs for p in s["ports"]}
    found = ["RTE_H", "RTE_VALID_H", "RTE_TICK_MS"]
    found += [f"{t['name'].upper()}_{v}" for t in config["types"] if t["name"] in used for v in t["values"]]
    checked = {p["type"] for s in swcs for p in s["ports"] if "mode" not in p}
    found += [name for t in config["types"] if t["name"] in checked for name, _, _ in range_macros(t)]
    for swc in swcs:
        found += [name for name, _ in param_macros(swc)]
        for port in swc["ports"]:
            if "io" in port:
                found.append(io_macro(port["io"]))
            if "signal" in port:
                message, signal = port["signal"].split(".")
                found += [message_macro(message), byte_macro(message, signal)]
            if "max_age_ms" in port:
                found.append(max_age_macro(swc["name"], port["name"]))
    return found
