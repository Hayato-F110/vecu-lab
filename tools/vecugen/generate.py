"""確かめた設定から、ECU ごとに C のコード（RTE と BSW の設定）を作る。

判断はここで済ませる。テンプレート（templates/）は、渡された値を並べるか、渡された種類で書き分けるだけにする。
"""

import hashlib
import json
from pathlib import Path
from typing import Any

import jinja2

from vecugen import names
from vecugen.model import ANSWER_MARGIN_MS, HOLD_LIMIT_MS, nodes
from vecugen.names import Config

TEMPLATES = Path(__file__).parent / "templates"
HASH_LENGTH = 16  # 設定の指紋の長さ。違いに気づければよいので、SHA-256 の先頭だけ
OUTPUTS = ("Rte.h", "Rte.c", "Rte_Valid.h", "Rte_Valid.c", "Bsw_Cfg.c")

Items = list[dict[str, Any]]


def _messages(config: Config, ecu_name: str) -> Items:
    """この ECU が送る・受けるメッセージ。並び順が、C のコードでの番号になる。"""
    key_ids = {k["name"]: k["id"] for k in config["keys"]}
    messages = [
        {"role": "PLAIN", **m, "key_id": key_ids[m["key"]], "is_tx": m["sender"] == ecu_name}
        for m in config["messages"]
        if ecu_name in nodes(m)
    ]
    index = {m["name"]: i for i, m in enumerate(messages)}
    for m in messages:
        if "challenge" in m:
            part = m["challenge"]
            group = {
                "command_index": index[m["name"]],
                "start_index": index[part["start"]],
                "challenge_index": index[part["challenge"]],
                "timeout_ticks": part["timeout_ms"] // config["tick_ms"],
            }
            # 組の3つは、どれからでも残りの2つをたどれるように、同じ番号を持つ
            for role in ("command", "start", "challenge"):
                messages[group[f"{role}_index"]].update(group, role=role.upper())
        if "key_update" in m:
            m.update(
                role="KEY_UPDATE",
                target_key_id=key_ids[m["key_update"]["target"]],
                status_index=index[m["key_update"]["status"]],
            )
    return messages


def _port_form(port: Config) -> str:
    """テンプレートの、どの形の関数を出すか。"""
    if port["direction"] == "in":
        return "receive" if port["kind"] == "event" else "read"
    if "mode" in port:
        return "tell_mode"
    return "write_io" if "io" in port else "send_can"


def _ports(config: Config, ecu_name: str, messages: Items) -> Items:
    """SWC の口に、つなぎ先の番号と、出すコードの形を足す。"""
    values = {t["name"]: t["values"] for t in config["types"]}
    message_index = {m["name"]: i for i, m in enumerate(messages)}
    signal_bytes = {f"{m['name']}.{s['name']}": s["byte"] for m in messages for s in m["signals"]}
    ports: Items = []
    io_count = 0
    for swc, port in ((s["name"], p) for s in config["ecus"][ecu_name]["swcs"] for p in s["ports"]):
        port_id = names.port_id(swc, port["name"])
        entry = {
            **port,
            "id": port_id,
            "form": _port_form(port),
            "function": names.port_function(swc, port),
            "has_none": port["kind"] == "event" and "NONE" in values[port["type"]],
            "has_unknown": port["kind"] == "state" and "UNKNOWN" in values[port["type"]],
        }
        # つなぎ先と期限は、数字のままでは読めないので、名前と値を組で渡す
        if "max_age_ms" in port:
            entry["max_age_macro"] = names.max_age_macro(swc, port["name"])
            entry["max_age_ticks"] = port["max_age_ms"] // config["tick_ms"]
        if "io" in port:
            entry["io_macro"] = names.io_macro(port["io"])
            entry["io_index"] = io_count
            io_count += 1
        if "signal" in port:
            message, signal = port["signal"].split(".")
            entry["message_macro"] = names.message_macro(message)
            entry["message_index"] = message_index[message]
            entry["byte_macro"] = names.byte_macro(message, signal)
            entry["byte"] = signal_bytes[port["signal"]]
        ports.append(entry)
    return ports


def _types(config: Config, ports: Items) -> Items:
    """この ECU が使う型だけ（MISRA C 2.3・2.5。どの ECU が何を知るかも、最小になる）。"""
    used = {p["type"] for p in ports}
    # 車の状態は、決まりにない値も BSW へ渡し、BSW が「分からない」にする。RTE では確かめない
    checked = {p["type"] for p in ports if "mode" not in p}
    return [
        {**t, "checked": t["name"] in checked, "range_macros": names.range_macros(t)}
        for t in config["types"]
        if t["name"] in used
    ]


def _swcs(config: Config, ecu_name: str) -> Items:
    """SWC の値の定数と Runnable。"""
    return [{**s, "macros": names.param_macros(s)} for s in config["ecus"][ecu_name]["swcs"]]


def build_context(config: Config, ecu_name: str) -> dict[str, Any]:
    """1つの ECU の分だけを取り出し、テンプレートに渡す形にする（AUTOSAR の「ECU の抽出」に当たる）。"""
    messages = _messages(config, ecu_name)
    ports = _ports(config, ecu_name, messages)
    swcs = _swcs(config, ecu_name)
    received = [p for p in ports if p["direction"] == "in" and "signal" in p]
    types = _types(config, ports)
    checked = [t for t in types if t["checked"]]
    canonical = json.dumps(config, sort_keys=True, ensure_ascii=False).encode()
    return {
        "ecu_name": ecu_name,
        "config_hash": hashlib.sha256(canonical).hexdigest()[:HASH_LENGTH],
        "tick_ms": config["tick_ms"],
        "hold_limit_ticks": HOLD_LIMIT_MS // config["tick_ms"],
        "answer_limit_ticks": (HOLD_LIMIT_MS - ANSWER_MARGIN_MS) // config["tick_ms"],
        "types": types,
        # RTE が値を確かめる型と、その範囲の定数（Rte_Valid.c）
        "checked": checked,
        "ranges": [macro for t in checked for macro in t["range_macros"]],
        "messages": messages,
        "ports": ports,
        # Rte.c が取り込むヘッダーを決める。使わないものを取り込むと、検査（tools/c_includes.py）が落ちる
        "forms": {p["form"] for p in ports},
        "uses_clock": any("max_age_ticks" in p for p in ports),
        # CAN から受ける口、そのうち「分からない」にできる口と、
        # 届かないことを知らせる口（CAN の口だけと、全部）、io から受ける口
        "received": received,
        "lost": [p for p in received if p["has_unknown"]],
        "arriving": [p for p in received if "report_lost" in p],
        "reporting": [p for p in ports if "report_lost" in p],
        "inputs": [p for p in ports if p["direction"] == "in" and "io" in p],
        # 書けなかった値を覚えて出し直すか。書かなければ覚える
        "ios": [{"name": p["io"], "keeps_last": p.get("keep_last", True)} for p in ports if "io" in p],
        "swcs": swcs,
        "tasks": [
            {"name": r["name"], "period_ticks": r["period_ms"] // config["tick_ms"]}
            for swc in swcs
            for r in swc["runnables"]
        ],
    }


def render(config: Config, ecu_name: str) -> dict[str, str]:
    """ファイルの名前 → 中身。"""
    # 作るのは C のコードで、HTML ではないので、autoescape は使わない
    env = jinja2.Environment(  # noqa: S701
        loader=jinja2.FileSystemLoader(TEMPLATES),
        undefined=jinja2.StrictUndefined,
        trim_blocks=True,
        lstrip_blocks=True,
        keep_trailing_newline=True,
    )
    context = build_context(config, ecu_name)
    return {name: env.get_template(f"{name}.j2").render(context) for name in OUTPUTS}


def write_all(config: Config, out_dir: Path) -> list[Path]:
    """全 ECU の分を書く。中身が同じなら書かない（むだなビルドのやり直しを避ける）。"""
    written = []
    for ecu_name in config["ecus"]:
        target = out_dir / ecu_name
        target.mkdir(parents=True, exist_ok=True)
        for name, text in render(config, ecu_name).items():
            path = target / name
            if not path.exists() or path.read_text(encoding="utf-8") != text:
                path.write_text(text, encoding="utf-8", newline="\n")
                written.append(path)
    return written
