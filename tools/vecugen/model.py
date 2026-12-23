"""設定（YAML）を読み、形（JSON Schema）と、つじつま（項目どうしの関係）を確かめる。"""

import json
from collections.abc import Iterable
from pathlib import Path
from typing import Any

import jsonschema
import yaml

Config = dict[str, Any]

# bsw/include/Bsw.h の BSW_MAX_MESSAGES と同じ値（tests/gen で突き合わせる）
MAX_MESSAGES = 8
# 同じく CHALLENGE_LENGTH と同じ値
CHALLENGE_BYTES = 8


class ConfigError(Exception):
    """設定の誤り。見つけた誤りを全部持つ。"""

    def __init__(self, problems: list[str]) -> None:
        super().__init__("\n".join(problems))
        self.problems = problems


class _UniqueKeyLoader(yaml.SafeLoader):
    """同じキーを2回書いたら誤りにする（既定では、後のものが黙って勝つため）。"""


def _unique_mapping(loader: _UniqueKeyLoader, node: yaml.MappingNode) -> dict[Any, Any]:
    seen: set[Any] = set()
    for key_node, _ in node.value:
        key = loader.construct_object(key_node)
        if key in seen:
            raise ConfigError([f"{key_node.start_mark.line + 1}行目：キー {key} が2回ある"])
        seen.add(key)
    loader.flatten_mapping(node)
    return dict(loader.construct_pairs(node, deep=True))


_UniqueKeyLoader.add_constructor(yaml.resolver.BaseResolver.DEFAULT_MAPPING_TAG, _unique_mapping)


def _duplicates(label: str, values: Iterable[Any]) -> list[str]:
    seen: set[Any] = set()
    problems = []
    for value in values:
        if value in seen:
            problems.append(f"{label} {value} が重なっている")
        seen.add(value)
    return problems


def load(config_path: Path, schema_path: Path) -> Config:
    """設定を読み、確かめて返す。誤りがあれば ConfigError。"""
    text = config_path.read_text(encoding="utf-8")
    try:
        # _UniqueKeyLoader は SafeLoader を継いでいるので、任意のオブジェクトは作られない
        config = yaml.load(text, Loader=_UniqueKeyLoader)  # noqa: S506
    except yaml.YAMLError as error:
        raise ConfigError([f"YAML として読めない：{error}"]) from error
    schema = json.loads(schema_path.read_text(encoding="utf-8"))
    errors = sorted(jsonschema.Draft202012Validator(schema).iter_errors(config), key=lambda e: e.json_path)
    if errors:
        raise ConfigError([f"{e.json_path}：{e.message}" for e in errors])
    problems = check(config)
    if problems:
        raise ConfigError(problems)
    result: Config = config
    return result


def check(config: Config) -> list[str]:
    """JSON Schema では書けない、項目どうしの関係を確かめる。"""
    types = {t["name"]: t for t in config["types"]}
    messages = {m["name"]: m for m in config["messages"]}
    keys = {k["name"] for k in config["keys"]}
    ecus = config["ecus"]

    problems = _duplicates("型", (t["name"] for t in config["types"]))
    problems += _duplicates("鍵の名前", (k["name"] for k in config["keys"]))
    problems += _duplicates("鍵の番号", (k["id"] for k in config["keys"]))
    problems += _duplicates("メッセージ", (m["name"] for m in config["messages"]))
    problems += _duplicates("can_id", (m["can_id"] for m in config["messages"]))
    # data_id は nonce（1回しか使ってはいけない値）に入る。鍵の使い回しでも重ならないように、必ず分ける
    problems += _duplicates("data_id", (m["data_id"] for m in config["messages"]))
    for t in config["types"]:
        problems += _duplicates(f"型 {t['name']} の値", t["values"].values())

    for m in config["messages"]:
        where = f"メッセージ {m['name']}"
        if m["key"] not in keys:
            problems.append(f"{where}：鍵 {m['key']} がない")
        problems += [f"{where}：ECU {e} がない" for e in [m["sender"], *m["receivers"]] if e not in ecus]
        if m["sender"] in m["receivers"]:
            problems.append(f"{where}：送り手 {m['sender']} が受け手にもある")
        problems += _duplicates(f"{where} の信号", (s["name"] for s in m["signals"]))
        problems += _duplicates(f"{where} の信号の位置", (s["byte"] for s in m["signals"]))
        # RTE は信号を1つずつ送る。2つ目があると、送っていない方が 0 として届いてしまう
        if len(m["signals"]) > 1:
            problems.append(f"{where}：信号は1つだけ（複数の信号をまとめて送る機能はまだない）")
        for s in m["signals"]:
            if s["type"] not in types:
                problems.append(f"{where}：信号 {s['name']} の型 {s['type']} がない")
            if s["byte"] >= m["payload_bytes"]:
                problems.append(f"{where}：信号 {s['name']} がペイロードからはみ出す")
    problems += _check_challenges(config, messages)

    for ecu_name, ecu in ecus.items():
        swcs = ecu["swcs"]
        count = sum(ecu_name in (m["sender"], *m["receivers"]) for m in config["messages"])
        if count > MAX_MESSAGES:
            problems.append(f"{ecu_name}：メッセージが {count} 個ある（上限は {MAX_MESSAGES} 個）")
        problems += _duplicates(f"{ecu_name} の SWC", (s["name"] for s in swcs))
        problems += _duplicates(f"{ecu_name} の Runnable", (r["name"] for s in swcs for r in s["runnables"]))
        problems += _duplicates(f"{ecu_name} の io", (p["io"] for s in swcs for p in s["ports"] if "io" in p))
        problems += _duplicates(
            f"{ecu_name} の信号のつなぎ先", (p["signal"] for s in swcs for p in s["ports"] if "signal" in p)
        )
        for swc in swcs:
            where = f"{ecu_name}.{swc['name']}"
            problems += _duplicates(f"{where} の口", (p["name"] for p in swc["ports"]))
            problems += _duplicates(f"{where} の値", (p["name"] for p in swc.get("params", [])))
            for r in swc["runnables"]:
                if r["period_ms"] % config["tick_ms"] != 0:
                    problems.append(f"{where}：{r['name']} の周期が tick_ms の倍数でない")
                problems += [
                    f"{where}：{p['name']} が、{r['name']} の周期 {r['period_ms']} ms の倍数でない"
                    for p in swc.get("params", [])
                    if p["name"].endswith("_MS") and p["value"] % r["period_ms"] != 0
                ]
            for port in swc["ports"]:
                problems += _check_port(f"{where}.{port['name']}", ecu_name, port, types, messages)
    return problems


def _check_challenges(config: Config, messages: Config) -> list[str]:
    """問い（チャレンジ・レスポンス）で使うメッセージの組を確かめる。"""
    problems = []
    used = []
    for m in config["messages"]:
        if "challenge" not in m:
            continue
        where = f"メッセージ {m['name']} の challenge"
        part = m["challenge"]
        if len(m["receivers"]) != 1:
            # 受け手ごとに問いが違うので、1つのフレームで全部には答えられない
            problems.append(f"{where}：受け手は1つだけ")
        if part["timeout_ms"] % config["tick_ms"] != 0:
            problems.append(f"{where}：timeout_ms が tick_ms の倍数でない")
        directions = {
            part["start"]: (m["sender"], m["receivers"]),
            part["challenge"]: (m["receivers"][0], [m["sender"]]),
        }
        used += [part["start"], part["challenge"]]
        for name, (sender, receivers) in directions.items():
            other = messages.get(name)
            if other is None:
                problems.append(f"{where}：メッセージ {name} がない")
                continue
            if (other["sender"], other["receivers"]) != (sender, receivers):
                problems.append(f"{where}：{name} の送り手・受け手が、{sender} → {receivers[0]} でない")
            if other["payload_bytes"] != CHALLENGE_BYTES:
                problems.append(f"{where}：{name} の中身は {CHALLENGE_BYTES} バイトにする")
            if "challenge" in other:
                # 役割は1つのメッセージに1つ。重ねると、片方の守りが黙って消える
                problems.append(f"{where}：{name} は自分の challenge を持てない")
            if other["signals"]:
                problems.append(f"{where}：{name} に信号は書けない（BSW だけが扱う）")
    problems += [f"{p}（challenge での使い回し）" for p in _duplicates("メッセージ", used)]
    problems += [
        f"メッセージ {m['name']}：信号がない（信号なしは、challenge から使うメッセージだけ）"
        for m in config["messages"]
        if not m["signals"] and m["name"] not in used
    ]
    return problems


def _check_port(where: str, ecu: str, port: Config, types: Config, messages: Config) -> list[str]:
    if port["type"] not in types:
        return [f"{where}：型 {port['type']} がない"]
    problems = []
    needs_initial = port["direction"] == "in" and port["kind"] == "state"
    if needs_initial and "initial" not in port:
        problems.append(f"{where}：状態を受ける口には initial が要る")
    if not needs_initial and "initial" in port:
        problems.append(f"{where}：initial は、状態を受ける口だけに書く")
    if "initial" in port and port["initial"] not in types[port["type"]]["values"]:
        problems.append(f"{where}：initial の {port['initial']} が型 {port['type']} にない")
    if "signal" in port:
        message_name, signal_name = port["signal"].split(".")
        message = messages.get(message_name)
        signal = next((s for s in (message or {}).get("signals", []) if s["name"] == signal_name), None)
        if message is None or signal is None:
            return [*problems, f"{where}：信号 {port['signal']} がない"]
        if signal["type"] != port["type"]:
            problems.append(f"{where}：型 {port['type']} が、信号の型 {signal['type']} と違う")
        allowed = [message["sender"]] if port["direction"] == "out" else message["receivers"]
        if ecu not in allowed:
            role = "送り手" if port["direction"] == "out" else "受け手"
            problems.append(f"{where}：{ecu} は {message_name} の{role}でない")
    return problems
