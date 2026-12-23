"""確かめた設定から、ECU ごとに C のコード（RTE と BSW の設定）を作る。"""

import hashlib
import json
from pathlib import Path
from typing import Any

import jinja2

from vecugen.model import Config

TEMPLATES = Path(__file__).parent / "templates"
OUTPUTS = ("Rte.h", "Rte.c", "Bsw_Cfg.c")


def build_context(config: Config, ecu_name: str) -> dict[str, Any]:
    """1つの ECU の分だけを取り出し、テンプレートに渡す形にする（AUTOSAR の「ECU の抽出」に当たる）。"""
    key_ids = {k["name"]: k["id"] for k in config["keys"]}
    ecu = config["ecus"][ecu_name]

    messages = [
        {**m, "key_id": key_ids[m["key"]], "is_tx": m["sender"] == ecu_name}
        for m in config["messages"]
        if ecu_name == m["sender"] or ecu_name in m["receivers"]
    ]
    index = {m["name"]: i for i, m in enumerate(messages)}
    for m in messages:
        m.setdefault("role", "PLAIN")
        if "challenge" in m:
            part = m["challenge"]
            group = {
                "command_index": index[m["name"]],
                "start_index": index[part["start"]],
                "challenge_index": index[part["challenge"]],
                "timeout_ticks": part["timeout_ms"] // config["tick_ms"],
            }
            for role in ("command", "start", "challenge"):
                messages[group[f"{role}_index"]].update(group, role=role.upper())
        if "key_update" in m:
            m.update(
                role="KEY_UPDATE",
                target_key_id=key_ids[m["key_update"]["target"]],
                status_index=index[m["key_update"]["status"]],
            )

    values = {t["name"]: t["values"] for t in config["types"]}
    ports: list[dict[str, Any]] = []
    io_names: list[str] = []
    for swc in ecu["swcs"]:
        for port in swc["ports"]:
            entry = {
                **port,
                "swc": swc["name"],
                "id": f"{swc['name']}_{port['name']}",
                "has_none": port["kind"] == "event" and "NONE" in values[port["type"]],
                "has_unknown": port["kind"] == "state" and "UNKNOWN" in values[port["type"]],
            }
            if "max_age_ms" in port:
                entry["max_age_ticks"] = port["max_age_ms"] // config["tick_ms"]
            if "io" in port:
                entry["io_index"] = len(io_names)
                io_names.append(port["io"])
            elif "signal" in port:
                message_name, signal_name = port["signal"].split(".")
                message = next(m for m in messages if m["name"] == message_name)
                signal = next(s for s in message["signals"] if s["name"] == signal_name)
                entry["message_index"] = index[message_name]
                entry["byte"] = signal["byte"]
            ports.append(entry)

    # 使わない型は作らない（MISRA C 2.3・2.5。どの ECU が何を知るかも、最小になる）
    used = {p["type"] for p in ports}
    # 車の状態は、決まりにない値も BSW へ渡し、BSW が「分からない」にする。RTE では確かめない
    checked = {p["type"] for p in ports if "mode" not in p}
    canonical = json.dumps(config, sort_keys=True, ensure_ascii=False).encode()
    return {
        "ecu_name": ecu_name,
        "config_hash": hashlib.sha256(canonical).hexdigest()[:16],
        "tick_ms": config["tick_ms"],
        "types": [{**t, "checked": t["name"] in checked} for t in config["types"] if t["name"] in used],
        "messages": messages,
        "ports": ports,
        "io_names": io_names,
        # 周期の定数は、時間の値（_MS）を持つ SWC にだけ作る（使わない定数を作らない。MISRA C 2.5）
        "swcs": [
            {**s, "has_time": any(p["name"].endswith("_MS") for p in s.get("params", []))}
            for s in ecu["swcs"]
        ],
        "tasks": [
            {"name": r["name"], "period_ticks": r["period_ms"] // config["tick_ms"]}
            for swc in ecu["swcs"]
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
