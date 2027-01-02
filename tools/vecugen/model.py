"""設定（YAML）を読み、形（JSON Schema）と、つじつま（項目どうしの関係）を確かめる。"""

import json
from collections.abc import Iterable
from pathlib import Path
from typing import Any

import jsonschema
import yaml

from vecugen import names
from vecugen.names import Config
from vecugen.reserved import BSW_NAMES, C_WORDS

# bsw/include/Bsw_Cfg.h の BSW_MAX_MESSAGES と同じ値（tests/gen で突き合わせる）
BSW_MAX_MESSAGES = 8
# bsw/include/Os.h の OS_MAX_TASKS と同じ値（1つの ECU の Runnable の合計の上限）
OS_MAX_TASKS = 8
# io から受ける口の上限。RTE の振り分けの複雑さ（分かれ道の数＋1）が、C の決まりの上限を超えないようにする
MAX_INPUTS = 9
# io につなぐ口の上限。番号と数が uint8_t に収まる。bsw/platform/EcuM_Output.c の MAX_IO と同じ値
MAX_IO = 255
# カウンターの保存を待つ上限。これより長くかかったフレームは渡さない（SWR-024）
HOLD_LIMIT_MS = 200
# 返した問いが、相手に届いて読まれるまでの時間の見込み。CAN の往復と、2つの ECU の周期のずれ（SWR-051）
ANSWER_MARGIN_MS = 30
# OS の基本の周期の上限。上の3分の1。
# 車速と同じ周期に届いた鍵の更新は、2周期待つ。待つ上限の中に周期が3つ入らないと、正しい更新を捨ててしまう
MAX_TICK_MS = HOLD_LIMIT_MS // 3
# bsw/include/Challenge.h の CHALLENGE_LENGTH と同じ値
CHALLENGE_LENGTH = 8
# bsw/include/KeyM.h の KEYM_UPDATE_LENGTH・KEYM_STATUS_LENGTH と同じ値
KEYM_UPDATE_LENGTH = 24
KEYM_STATUS_LENGTH = 8
# bsw/include/BswM.h の BSWM_MOTION_* と同じ値。0 が「分からない」なのは、初期化を忘れても断る側に倒れるため
BSWM_MOTION = {"UNKNOWN": 0, "MOVING": 1, "STOPPED": 2}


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
        if not isinstance(key_node, yaml.ScalarNode):
            raise ConfigError([f"{key_node.start_mark.line + 1}行目：キーに、並びは書けない"])
        key = loader.construct_object(key_node)
        if key in seen:
            raise ConfigError([f"{key_node.start_mark.line + 1}行目：キー {key} が2回ある"])
        seen.add(key)
    loader.flatten_mapping(node)
    return dict(loader.construct_pairs(node, deep=True))


def _no_float(_: _UniqueKeyLoader, node: yaml.ScalarNode) -> None:
    """小数を断る。JSON Schema は 10.0 を整数とみなすので、通すと C に 10.0U と書いてしまう。"""
    raise ConfigError([f"{node.start_mark.line + 1}行目：小数 {node.value} は書けない"])


_UniqueKeyLoader.add_constructor(yaml.resolver.BaseResolver.DEFAULT_MAPPING_TAG, _unique_mapping)
_UniqueKeyLoader.add_constructor("tag:yaml.org,2002:float", _no_float)


def nodes(message: Config) -> list[str]:
    """メッセージを送る・受ける相手の全部。ECU のほかに、外の道具も入る。"""
    return [message["sender"], *message["receivers"]]


def _duplicates(label: str, values: Iterable[Any]) -> list[str]:
    seen: set[Any] = set()
    problems = []
    for value in values:
        if value in seen:
            problems.append(f"{label} {value} が重なっている")
        seen.add(value)
    return problems


def _case_only(label: str, declared: Iterable[str]) -> list[str]:
    """大文字と小文字だけが違う名前の組。生成した C が決まり49で落ち、手では直せないので、先に断る。"""
    seen: dict[str, str] = {}
    problems = []
    for name in declared:
        first = seen.setdefault(name.lower(), name)
        if first != name:
            problems.append(f"{label} の C の名前 {first} と {name} は、大文字と小文字だけが違う")
    return problems


def _reserved(label: str, name: str) -> list[str]:
    """C に出る名前1つが、C の言葉か BSW の名前と同じなら、理由を付けて返す。"""
    if name in C_WORDS:
        return [f"{label} は、C の言葉（予約語・標準の型など）なので使えない"]
    if name in BSW_NAMES:
        return [f"{label} は、BSW の名前（bsw/include/）と重なるので使えない"]
    return []


def _check_runnable_name(label: str, name: str) -> list[str]:
    if name == names.CALL_ARGUMENT:
        return [f"{label} は、生成する関数の引数と重なるので使えない"]
    if name == names.WRITE_IO:
        return [f"{label} は、生成する関数と重なるので使えない"]
    return _reserved(label, name)


def load(config_path: Path, schema_path: Path) -> Config:
    """設定を読み、確かめて返す。誤りがあれば ConfigError。"""
    try:
        text = config_path.read_text(encoding="utf-8")
        # _UniqueKeyLoader は SafeLoader を継いでいるので、任意のオブジェクトは作られない
        config = yaml.load(text, Loader=_UniqueKeyLoader)  # noqa: S506
    except UnicodeDecodeError as error:
        raise ConfigError([f"UTF-8 で読めない：{error}"]) from error
    except yaml.YAMLError as error:
        raise ConfigError([f"YAML として読めない：{error}"]) from error
    # 形が違うと、check が欄を読めない。だから、形の誤りがあれば、そこで止まる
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
    """JSON Schema では書けない、項目どうしの関係を確かめる。最初の1つで止まらず、全部の誤りを返す。"""
    types = {t["name"]: t for t in config["types"]}
    messages = {m["name"]: m for m in config["messages"]}
    keys = {k["name"] for k in config["keys"]}

    problems = _check_unique(config)
    if config["tick_ms"] > MAX_TICK_MS:
        problems.append(
            f"tick_ms の {config['tick_ms']} は長すぎる（{MAX_TICK_MS} まで）。"
            "カウンターの保存を待つ間に、正しいフレームを捨ててしまう"
        )
    for t in config["types"]:
        problems += _check_type(t)
    externals = config.get("externals", [])
    problems += [f"externals の {e} が ECU と重なる" for e in externals if e in config["ecus"]]
    for m in config["messages"]:
        problems += _check_nodes(config, m, keys)
        problems += _check_signals(m, types)
    problems += _check_challenges(config, messages)
    problems += _check_key_updates(config, messages, keys)
    problems += _check_bsw_only(config)
    for ecu_name, ecu in config["ecus"].items():
        problems += _check_ecu(config, ecu_name)
        for swc in ecu["swcs"]:
            problems += _check_swc(config, ecu_name, swc, types, messages)
    return problems


def _check_unique(config: Config) -> list[str]:
    """設定の全体で、1つしかあってはいけない名前と番号。"""
    problems = _duplicates("型", (t["name"] for t in config["types"]))
    problems += _duplicates("鍵の名前", (k["name"] for k in config["keys"]))
    problems += _duplicates("鍵の番号", (k["id"] for k in config["keys"]))
    problems += _duplicates("メッセージ", (m["name"] for m in config["messages"]))
    problems += _duplicates("can_id", (m["can_id"] for m in config["messages"]))
    # data_id は nonce（1回しか使ってはいけない値）に入る。鍵の使い回しでも重ならないように、必ず分ける
    problems += _duplicates("data_id", (m["data_id"] for m in config["messages"]))
    return problems


def _check_type(t: Config) -> list[str]:
    """型の値と、数の範囲。"""
    problems = _duplicates(f"型 {t['name']} の値", t["values"].values())
    # C に出るのは _t を付けた名前。uint16 は C の言葉ではないが、付けると標準の型になる
    problems += _reserved(f"型 {t['name']}", t["name"]) or _reserved(f"型 {t['name']}", f"{t['name']}_t")
    if "range" in t:
        low, high = t["range"]["min"], t["range"]["max"]
        if low > high:
            problems.append(f"型 {t['name']} の range：min が max より大きい")
        problems += [
            f"型 {t['name']}：{name} の値 {value} が range と重なる"
            for name, value in t["values"].items()
            if low <= value <= high
        ]
    return problems


def _check_nodes(config: Config, m: Config, keys: set[str]) -> list[str]:
    """メッセージの鍵と、送り手・受け手。"""
    where = f"メッセージ {m['name']}"
    ecus, externals = config["ecus"], config.get("externals", [])
    problems = [] if m["key"] in keys else [f"{where}：鍵 {m['key']} がない"]
    problems += [f"{where}：ECU {e} がない" for e in nodes(m) if e not in ecus and e not in externals]
    if not any(e in ecus for e in nodes(m)):
        problems.append(f"{where}：ECU が送り手にも受け手にもない")
    if m["sender"] in m["receivers"]:
        problems.append(f"{where}：送り手 {m['sender']} が受け手にもある")
    return problems


def _check_signals(m: Config, types: Config) -> list[str]:
    """メッセージの中の信号。"""
    where = f"メッセージ {m['name']}"
    problems = _duplicates(f"{where} の信号", (s["name"] for s in m["signals"]))
    problems += _duplicates(f"{where} の信号の位置", (s["byte"] for s in m["signals"]))
    # RTE は信号を1つずつ送る。2つ目があると、送っていない方が 0 として届いてしまう
    if len(m["signals"]) > 1:
        problems.append(f"{where}：信号は1つだけ（複数の信号をまとめて送る機能はまだない）")
    for s in m["signals"]:
        if s["type"] not in types:
            problems.append(f"{where}：信号 {s['name']} の型 {s['type']} がない")
        if s["byte"] >= m["payload_bytes"]:
            problems.append(f"{where}：信号 {s['name']} がペイロードからはみ出す")
    return problems


def _check_ecu(config: Config, ecu_name: str) -> list[str]:
    """1つの ECU の中の数の上限と、名前の重なり。"""
    swcs = config["ecus"][ecu_name]["swcs"]
    ports = [p for s in swcs for p in s["ports"]]
    runnables = [r["name"] for s in swcs for r in s["runnables"]]
    count = sum(ecu_name in nodes(m) for m in config["messages"])
    problems = []
    if count > BSW_MAX_MESSAGES:
        problems.append(f"{ecu_name}：メッセージが {count} 個ある（上限は {BSW_MAX_MESSAGES} 個）")
    if len(runnables) > OS_MAX_TASKS:
        problems.append(f"{ecu_name}：Runnable が {len(runnables)} 個ある（上限は {OS_MAX_TASKS} 個）")
    inputs = sum(p["direction"] == "in" and "io" in p for p in ports)
    if inputs > MAX_INPUTS:
        problems.append(f"{ecu_name}：io から受ける口が {inputs} 個ある（上限は {MAX_INPUTS} 個）")
    outside = sum("io" in p for p in ports)
    if outside > MAX_IO:
        problems.append(f"{ecu_name}：io につなぐ口が {outside} 個ある（上限は {MAX_IO} 個）")
    problems += _duplicates(f"{ecu_name} の SWC", (s["name"] for s in swcs))
    problems += _duplicates(f"{ecu_name} の Runnable", runnables)
    problems += _duplicates(f"{ecu_name} の io", (p["io"] for p in ports if "io" in p))
    problems += _duplicates(f"{ecu_name} の信号のつなぎ先", (p["signal"] for p in ports if "signal" in p))
    # C の名前が重なると、生成したあとのビルドで初めて分かる。設定を書いた人に分かる言葉で、先に断る
    ids = (names.port_id(s["name"], p["name"]) for s in swcs for p in s["ports"])
    problems += _duplicates(f"{ecu_name} の口の C の名前", ids)
    # 1つの信号を2つの口につないだときの重なりは、上の「信号のつなぎ先」で見つけている
    macros = names.macros(config, ecu_name)
    problems += _duplicates(f"{ecu_name} の C の定数", macros)
    problems += _case_only(ecu_name, names.declared(config, ecu_name))
    for name in runnables:
        problems += _check_runnable_name(f"{ecu_name}：Runnable {name}", name)
    for name in macros:
        problems += _reserved(f"{ecu_name}：C の定数 {name}", name)
    # 長さ 0 の配列は、C の決まりにない
    if count == 0:
        problems.append(f"{ecu_name}：送る・受けるメッセージが1つもない")
    if not any("io" in p for p in ports):
        problems.append(f"{ecu_name}：io につなぐ口が1つもない")
    problems += _check_mode_count(config, ecu_name)
    return problems


def _check_swc(config: Config, ecu_name: str, swc: Config, types: Config, messages: Config) -> list[str]:
    """1つの SWC の周期・値・口。"""
    where = f"{ecu_name}.{swc['name']}"
    params = swc.get("params", [])
    problems = _duplicates(f"{where} の口", (p["name"] for p in swc["ports"]))
    problems += _duplicates(f"{where} の値", (p["name"] for p in params))
    known = {r["name"] for r in swc["runnables"]}
    for p in (p for p in params if "runnable" in p):
        if not names.is_time(p):
            problems.append(f"{where}：{p['name']} は時間でないので、runnable を書けない")
        elif p["runnable"] not in known:
            problems.append(f"{where}：{p['name']} を数える {p['runnable']} がない")
    for r in swc["runnables"]:
        if r["period_ms"] % config["tick_ms"] != 0:
            problems.append(f"{where}：{r['name']} の周期が tick_ms の倍数でない")
        problems += [
            f"{where}：{p['name']} が、{r['name']} の周期 {r['period_ms']} ms の倍数でない"
            for p in params
            if names.is_time(p) and names.counted_by(p, r) and p["value"] % r["period_ms"] != 0
        ]
    for port in swc["ports"]:
        problems += _check_port(f"{where}.{port['name']}", ecu_name, port, types, messages)
        if "report_lost" in port and "max_age_ms" not in port:
            # 届かないことは、期限で見分ける
            problems.append(f"{where}.{port['name']}：report_lost は、max_age_ms と一緒に書く")
        if "keep_last" in port and (port["direction"] != "out" or "io" not in port):
            # 書けなかった値を覚えるのは、io に書く部品だけ
            problems.append(f"{where}.{port['name']}：keep_last は、io に出す口だけに書く")
        if "max_age_ms" in port:
            problems += _check_max_age(f"{where}.{port['name']}", port, types, swc["runnables"])
    return problems


def _check_challenges(config: Config, messages: Config) -> list[str]:
    """問い（チャレンジ・レスポンス）で使うメッセージの組を確かめる。"""
    problems = []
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
        for name, direction in directions.items():
            if name in messages:
                problems += _check_bsw_part(where, name, messages[name], direction, CHALLENGE_LENGTH)
            else:
                problems.append(f"{where}：メッセージ {name} がない")
    return problems


def _check_bsw_part(
    where: str, name: str, part: Config, direction: tuple[str, list[str]], length: int
) -> list[str]:
    """開始の合図・問い・鍵の更新の返事のどれか1つ。direction は、あるべき送り手と受け手。"""
    problems = []
    if (part["sender"], part["receivers"]) != direction:
        problems.append(f"{where}：{name} の送り手・受け手が、{direction[0]} → {direction[1][0]} でない")
    if part["payload_bytes"] != length:
        problems.append(f"{where}：{name} の中身は {length} バイトにする")
    if "challenge" in part or "key_update" in part:
        # 役割は1つのメッセージに1つ。重ねると、片方の守りが黙って消える
        problems.append(f"{where}：{name} は、自分の challenge・key_update を持てない")
    if part["signals"]:
        problems.append(f"{where}：{name} に信号は書けない（BSW だけが扱う）")
    return problems


def _check_key_updates(config: Config, messages: Config, keys: set[str]) -> list[str]:
    """鍵の更新で使うメッセージの組と、更新専用の鍵の使い方を確かめる。"""
    updates = [m for m in config["messages"] if "key_update" in m]
    problems = _check_update_paths(config, updates)
    for m in updates:
        where = f"メッセージ {m['name']} の key_update"
        problems += _check_update_message(config, m, where)
        problems += _check_update_target(config, m, where, keys)
        problems += _check_update_status(m, where, messages)
    return problems


def _check_update_paths(config: Config, updates: list[Config]) -> list[str]:
    """鍵を替える道が、使う ECU の全部に、1つずつあるか。"""
    paths = [(m["receivers"][0], m["key_update"]["target"]) for m in updates]
    # カウンターはメッセージごとなので、道が2つあると、片方で止めておいた古い更新が、いつまでも通る
    problems = _duplicates("鍵の更新", (f"{ecu} の {target} の更新" for ecu, target in paths))
    for target in {target for _, target in paths}:
        users = {e for m in config["messages"] if m["key"] == target for e in nodes(m)}
        problems += [
            f"{ecu} に、鍵 {target} の更新がない（使う ECU の全部に要る。片方だけ替わると、通信できなくなる）"
            for ecu in config["ecus"]
            if ecu in users and (ecu, target) not in paths
        ]
    return problems


def _check_update_message(config: Config, m: Config, where: str) -> list[str]:
    """更新のメッセージの送り手・受け手・中身と、更新専用の鍵。"""
    problems = []
    if len(m["receivers"]) != 1 or m["receivers"][0] not in config["ecus"]:
        problems.append(f"{where}：受け手は1つの ECU だけ")
    if m["sender"] not in config.get("externals", []):
        # ECU を送り手にすると、その ECU が、別の ECU の更新専用の鍵を持ってしまう
        problems.append(f"{where}：送り手は externals の道具だけ")
    if m["payload_bytes"] != KEYM_UPDATE_LENGTH:
        problems.append(f"{where}：中身は {KEYM_UPDATE_LENGTH} バイトにする")
    if m["signals"]:
        problems.append(f"{where}：{m['name']} に信号は書けない（BSW だけが扱う）")
    if "challenge" in m:
        problems.append(f"{where}：{m['name']} は challenge と一緒に使えない")
    if sum(other["key"] == m["key"] for other in config["messages"]) != 1:
        # 用途を分けないと、ほかの用途の鍵の漏れで、鍵を替えられてしまう
        problems.append(f"{where}：更新専用の鍵 {m['key']} を、ほかのメッセージでも使っている")
    return problems


def _check_update_target(config: Config, m: Config, where: str, keys: set[str]) -> list[str]:
    """替えられる側の鍵。"""
    target, status_name, ecu = m["key_update"]["target"], m["key_update"]["status"], m["receivers"][0]
    if target not in keys:
        return [f"{where}：鍵 {target} がない"]
    # 更新専用の鍵まで替えられると、その鍵を知る人が、正しい道具を締め出せる
    if target in {other["key"] for other in config["messages"] if "key_update" in other}:
        return [f"{where}：更新専用の鍵 {target} は替えられない"]
    is_used = any(
        other["key"] == target and other["name"] != status_name and ecu in nodes(other)
        for other in config["messages"]
    )
    return [] if is_used else [f"{where}：{ecu} は、鍵 {target} を使っていない"]


def _check_update_status(m: Config, where: str, messages: Config) -> list[str]:
    """替わったことを知らせる返事のメッセージ。"""
    target, name, ecu = m["key_update"]["target"], m["key_update"]["status"], m["receivers"][0]
    status = messages.get(name)
    if status is None:
        return [f"{where}：メッセージ {name} がない"]
    problems = _check_bsw_part(where, name, status, (ecu, [m["sender"]]), KEYM_STATUS_LENGTH)
    if status["key"] != target:
        # 新しい鍵で返事を作れることが、替わった証拠になる
        problems.append(f"{where}：{name} の鍵は {target} にする")
    return problems


def _check_bsw_only(config: Config) -> list[str]:
    """BSW だけが扱うメッセージ（信号なし）は、役割を1つだけ持つ。重ねると、片方の守りが黙って消える。"""
    used = []
    for m in config["messages"]:
        if "challenge" in m:
            used += [m["challenge"]["start"], m["challenge"]["challenge"]]
        if "key_update" in m:
            used += [m["name"], m["key_update"]["status"]]
    problems = [f"{p}（challenge・key_update での使い回し）" for p in _duplicates("メッセージ", used)]
    problems += [
        f"メッセージ {m['name']}：信号がない（信号なしは、challenge・key_update で使うメッセージだけ）"
        for m in config["messages"]
        if not m["signals"] and m["name"] not in used
    ]
    return problems


def _check_max_age(where: str, port: Config, types: Config, runnables: list[Config]) -> list[str]:
    """受け取ってから時間がたった値を「分からない」にする口。AUTOSAR の aliveTimeout に当たる。"""
    problems = []
    if (port["direction"], port["kind"]) != ("in", "state"):
        problems.append(f"{where}：max_age_ms は、CAN か io から状態を受ける口だけに書く")
    if port["type"] in types and "UNKNOWN" not in types[port["type"]]["values"]:
        problems.append(f"{where}：max_age_ms を書く口の型 {port['type']} に UNKNOWN が要る")
    if port.get("initial") != "UNKNOWN":
        # 一度も受け取っていないのに、受け取ったことになってしまう
        problems.append(f"{where}：max_age_ms を書く口の initial は UNKNOWN にする")
    # 古い値を見分けるのは、値を読む周期。口を読む Runnable は設定に書かないので、いちばん短い周期で決める。
    # それより長い周期で読む Runnable では、読むたびに期限が切れていることがある（安全な側の「分からない」）
    name, period = min(((r["name"], r["period_ms"]) for r in runnables), key=lambda r: r[1])
    if port["max_age_ms"] % period != 0:
        problems.append(f"{where}：max_age_ms が、{name} の周期 {period} ms の倍数でない")
    # io の値は周期の合間に届くので、最初に読むときには、もう1周期たっている
    if port["max_age_ms"] <= period:
        problems.append(f"{where}：max_age_ms は、{name} の周期 {period} ms より長くする")
    return problems


def _check_mode_count(config: Config, ecu: str) -> list[str]:
    """鍵の更新を受ける ECU は、停車中かを SWC から知らせてもらう。口がないと、更新がいつまでも断られる。"""
    count = sum("mode" in p for swc in config["ecus"][ecu]["swcs"] for p in swc["ports"])
    needed = any("key_update" in m and ecu in m["receivers"] for m in config["messages"])
    if count > 1 or (needed and count == 0):
        # 2つあると、あとに動いた SWC の知らせが勝ち、どちらを信じたのか分からなくなる
        return [
            f"{ecu}：mode が vehicle_motion の口が {count} 個ある（鍵の更新を受ける ECU には、1つだけ要る）"
        ]
    return []


def _check_mode(where: str, port: Config, port_type: Config) -> list[str]:
    """車の状態を BSW に知らせる口。"""
    problems = []
    if (port["direction"], port["kind"]) != ("out", "state"):
        problems.append(f"{where}：mode は、状態を送る口だけに書く")
    if port_type["values"] != BSWM_MOTION or "range" in port_type:
        problems.append(f"{where}：型 {port['type']} の値が、BSW の決まり {BSWM_MOTION} と違う")
    return problems


def _check_port(where: str, ecu: str, port: Config, types: Config, messages: Config) -> list[str]:
    if port["type"] not in types:
        return [f"{where}：型 {port['type']} がない"]
    # 状態は、届く前に読まれることがあるので、はじめの値を必ず決めてもらう
    problems = _check_mode(where, port, types[port["type"]]) if "mode" in port else []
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
        # 送り手でない ECU が送ると、受け手は、だれが送ったのか分からなくなる
        allowed = [message["sender"]] if port["direction"] == "out" else message["receivers"]
        if ecu not in allowed:
            role = "送り手" if port["direction"] == "out" else "受け手"
            problems.append(f"{where}：{ecu} は {message_name} の{role}でない")
    return problems
