"""生成器が断る設定の表と、設定を読み、変える部品。tests/gen のテストが使う。"""

import copy
from collections.abc import Callable
from pathlib import Path
from typing import Any

import yaml
from vecugen.model import BSW_MAX_MESSAGES, MAX_IO, OS_MAX_TASKS, load

ROOT = Path(__file__).resolve().parents[2]
CONFIG = ROOT / "config/system.yaml"
SCHEMA = ROOT / "config/schema/system.schema.json"


def reload(config: dict[str, Any], tmp_path: Path) -> dict[str, Any]:
    """変えた設定を書き出し、生成器の確かめを通して読み直す。"""
    path = tmp_path / "system.yaml"
    path.write_text(yaml.safe_dump(config, allow_unicode=True), encoding="utf-8")
    return load(path, SCHEMA)


def first_swc(c: dict[str, Any], ecu: str) -> dict[str, Any]:
    found: dict[str, Any] = c["ecus"][ecu]["swcs"][0]
    return found


def swc(c: dict[str, Any], ecu: str, name: str) -> dict[str, Any]:
    found: dict[str, Any] = next(s for s in c["ecus"][ecu]["swcs"] if s["name"] == name)
    return found


def wait_param(c: dict[str, Any]) -> dict[str, Any]:
    """1つの Runnable だけで数える時間。"""
    params = swc(c, "ecu_a", "SpeedSender")["params"]
    found: dict[str, Any] = next(p for p in params if p["name"] == "INPUT_START_WAIT_MS")
    return found


def value_type(c: dict[str, Any], name: str) -> dict[str, Any]:
    found: dict[str, Any] = next(t for t in c["types"] if t["name"] == name)
    return found


def second_message(c: dict[str, Any], **changes: Any) -> None:
    plain = {k: v for k, v in copy.deepcopy(c["messages"][0]).items() if k != "challenge"}
    c["messages"].append({**plain, "name": "Other", "can_id": 1, "data_id": 1, **changes})


def without_speed(c: dict[str, Any]) -> None:
    """車速の3つを外す。ECU のメッセージの数には上限があるので、試験用のメッセージを足す場所を空ける。"""
    names = ("VehicleSpeed", "SpeedStart", "SpeedChallenge")
    c["messages"] = [m for m in c["messages"] if m["name"] not in names]
    for swc in (s for ecu in c["ecus"].values() for s in ecu["swcs"]):
        swc["ports"] = [p for p in swc["ports"] if p.get("signal") != "VehicleSpeed.speed"]


def message(c: dict[str, Any], name: str) -> dict[str, Any]:
    return next(m for m in c["messages"] if m["name"] == name)


def challenge(c: dict[str, Any]) -> dict[str, Any]:
    part: dict[str, Any] = message(c, "UnlockCmd")["challenge"]
    return part


def port(c: dict[str, Any], ecu: str, name: str) -> dict[str, Any]:
    return next(p for swc in c["ecus"][ecu]["swcs"] for p in swc["ports"] if p["name"] == name)


def add_outputs(c: dict[str, Any], total: int) -> None:
    """ecu_b の、io につなぐ口が全部で total 個になるまで、出す口を足す。"""
    used = sum("io" in p for p in c["ecus"]["ecu_b"]["swcs"][0]["ports"])
    output = port(c, "ecu_b", "LockOutput")
    c["ecus"]["ecu_b"]["swcs"][0]["ports"] += [
        {**output, "name": f"Out{i}", "io": f"out_{i}"} for i in range(total - used)
    ]


# 名前 → （設定の壊し方、誤りの文に入るはずの言葉）
BROKEN: dict[str, tuple[Callable[[dict[str, Any]], Any], str]] = {
    "知らない項目": (lambda c: c.update(extra=1), "extra"),
    "鍵の値を書いた": (lambda c: c["keys"][0].update(value="00"), "value"),
    "鍵の指定がない": (lambda c: c["messages"][0].pop("key"), "key"),
    "知らない鍵": (lambda c: c["messages"][0].update(key="NOPE"), "鍵 NOPE がない"),
    # CAN ID・データの番号・送り手と受け手：重なると、別のメッセージとして受け取ってしまう
    "標準の範囲を超える CAN ID": (lambda c: c["messages"][0].update(can_id=0x800), "2047"),
    "CAN ID の重なり": (lambda c: second_message(c, can_id=0x120), "can_id 288 が重なっている"),
    "data_id の重なり": (lambda c: second_message(c, data_id=0x120), "data_id 288 が重なっている"),
    "送り手が受け手にもある": (lambda c: c["messages"][0]["receivers"].append("ecu_a"), "受け手にもある"),
    "いない ECU": (lambda c: c["messages"][0].update(receivers=["ecu_z"]), "ECU ecu_z がない"),
    "信号がはみ出す": (lambda c: c["messages"][0]["signals"][0].update(byte=8), "はみ出す"),
    # 周期と数の上限：C の側の配列と時計に、収まらない・合わないもの
    "周期が tick の倍数でない": (
        lambda c: c["ecus"]["ecu_b"]["swcs"][0]["runnables"][0].update(period_ms=15),
        "倍数でない",
    ),
    "1つのメッセージに複数の信号": (
        lambda c: c["messages"][0]["signals"].append({"name": "x", "type": "KeyRequest", "byte": 1}),
        "信号は1つだけ",
    ),
    "1つの ECU のメッセージが多すぎる": (
        lambda c: [second_message(c, name=f"M{i}", can_id=i, data_id=i) for i in range(BSW_MAX_MESSAGES)],
        f"メッセージが {2 * BSW_MAX_MESSAGES} 個",  # 今の設定に、上限と同じ数を足した
    ),
    "時間の値を数える Runnable がない": (
        lambda c: wait_param(c).update(runnable="SpeedSender_Other"),
        "INPUT_START_WAIT_MS を数える SpeedSender_Other がない",
    ),
    "時間でない値に、数える Runnable を書く": (
        lambda c: swc(c, "ecu_a", "SpeedSender")["params"][0].update(runnable="SpeedSender_Step"),
        "MOVING_SPEED_KMH は時間でないので、runnable を書けない",
    ),
    "数える Runnable の周期の倍数でない": (
        lambda c: wait_param(c).update(value=205),
        "INPUT_START_WAIT_MS が、SpeedSender_ReportMotion の周期 10 ms の倍数でない",
    ),
    "時間の値が Runnable の周期の倍数でない": (
        lambda c: c["ecus"]["ecu_b"]["swcs"][0]["params"][0].update(value=10005),
        "RELOCK_TIMEOUT_MS",
    ),
    "読めない値の印（255）を型の値に使った": (
        lambda c: c["types"][0]["values"].update(OTHER=255),
        "254",
    ),
    # 口と CAN のつながり：向きや型が違うと、C が値を取り違える
    "受け手でない ECU が受ける": (
        lambda c: port(c, "ecu_a", "UnlockRequest").update(direction="in"),
        "受け手でない",
    ),
    "送り手でない ECU が送る": (
        lambda c: port(c, "ecu_b", "UnlockRequest").update(direction="out"),
        "送り手でない",
    ),
    # 数と周期の上限と、使わない項目
    "Runnable が多すぎる": (
        lambda c: add_runnables(c, OS_MAX_TASKS + 1),
        "Runnable が 9 個ある",
    ),
    "周期が長すぎる": (
        lambda c: c["ecus"]["ecu_b"]["swcs"][0]["runnables"][0].update(period_ms=60010),
        "maximum of 60000",
    ),
    "io が多すぎる": (
        lambda c: add_outputs(c, MAX_IO + 1),
        f"io につなぐ口が {MAX_IO + 1} 個ある",
    ),
    "使わない項目 role": (lambda c: c["ecus"]["ecu_b"].update(role="ドア制御"), "role"),
    # 口の書き方：型・はじめの値・つなぎ先が足りない・余分
    "型の違い": (lambda c: port(c, "ecu_b", "UnlockRequest").update(type="DoorState"), "信号の型"),
    "initial がない": (lambda c: port(c, "ecu_b", "DoorInput").pop("initial"), "initial が要る"),
    "型にない initial": (lambda c: port(c, "ecu_b", "DoorInput").update(initial="HALF"), "HALF"),
    "io と signal の両方": (
        lambda c: port(c, "ecu_b", "DoorInput").update(signal="UnlockCmd.request"),
        "ports",
    ),
    "C の名前にならない名前": (
        lambda c: c["ecus"]["ecu_b"]["swcs"][0].update(name="Bad; int x"),
        "Bad; int x",
    ),
}


# 問い（チャレンジ・レスポンス）の書き方の誤り
BROKEN_CHALLENGE: dict[str, tuple[Callable[[dict[str, Any]], Any], str]] = {
    "ないメッセージ": (lambda c: challenge(c).update(start="Nope"), "メッセージ Nope がない"),
    "開始の合図の向きが逆": (
        lambda c: message(c, "UnlockStart").update(sender="ecu_b", receivers=["ecu_a"]),
        "UnlockStart の送り手・受け手",
    ),
    "問いの向きが逆": (
        lambda c: message(c, "UnlockChallenge").update(sender="ecu_a", receivers=["ecu_b"]),
        "UnlockChallenge の送り手・受け手",
    ),
    "受け手が2つ": (
        lambda c: (
            c["ecus"].update(ecu_c=copy.deepcopy(c["ecus"]["ecu_b"])),
            message(c, "UnlockCmd")["receivers"].append("ecu_c"),
        ),
        "受け手は1つだけ",
    ),
    # 問いと答えの組み立て：使い回すと、前の答えがもう一度通ってしまう
    "中身が 8 バイトでない": (
        lambda c: message(c, "UnlockChallenge").update(payload_bytes=24),
        "UnlockChallenge の中身は 8 バイト",
    ),
    "開始の合図と問いが同じ": (lambda c: challenge(c).update(challenge="UnlockStart"), "使い回し"),
    "2つのメッセージで使い回す": (
        lambda c: second_message(c, challenge=copy.deepcopy(challenge(c))),
        "使い回し",
    ),
    "自分自身を使う": (lambda c: challenge(c).update(start="UnlockCmd"), "UnlockCmd に信号"),
    "開始の合図が、自分の challenge を持つ": (
        lambda c: message(c, "UnlockStart").update(challenge=copy.deepcopy(challenge(c))),
        "UnlockStart は、自分の challenge・key_update を持てない",
    ),
    "開始の合図に信号がある": (
        lambda c: message(c, "UnlockStart").update(signals=[{"name": "x", "type": "KeyRequest", "byte": 0}]),
        "UnlockStart に信号",
    ),
    "時間が周期の倍数でない": (lambda c: challenge(c).update(timeout_ms=205), "timeout_ms"),
    "時間が 0": (lambda c: challenge(c).update(timeout_ms=0), "minimum"),
    "使われない、信号のないメッセージ": (lambda c: second_message(c, signals=[]), "信号がない"),
}


def update(c: dict[str, Any]) -> dict[str, Any]:
    part: dict[str, Any] = message(c, "KeyUpdateA")["key_update"]
    return part


# 鍵の更新の書き方の誤り
BROKEN_UPDATE: dict[str, tuple[Callable[[dict[str, Any]], Any], str]] = {
    "同じ ECU の同じ鍵に、更新の道が2つ": (
        lambda c: (
            c["keys"].append({"id": 9, "name": "KEY_UPDATE_C"}),
            c["messages"].append(
                {**message(c, "KeyUpdateB"), "name": "U2", "can_id": 1, "data_id": 1, "key": "KEY_UPDATE_C"}
                | {"key_update": {"target": "UNLOCK_CMD", "status": "S2"}}
            ),
            c["messages"].append({**message(c, "KeyStatusB"), "name": "S2", "can_id": 2, "data_id": 2}),
        ),
        "ecu_b の UNLOCK_CMD の更新 が重なっている",
    ),
    # 鍵の更新の送り手と、両方の ECU がそろうこと：片方だけ替わると、通信できなくなる
    "更新の送り手が ECU": (
        lambda c: (
            message(c, "KeyUpdateB").update(sender="ecu_a"),
            message(c, "KeyStatusB").update(receivers=["ecu_a"]),
        ),
        "KeyUpdateB の key_update：送り手は externals の道具だけ",
    ),
    "片方の ECU だけに更新がある": (
        lambda c: c.update(
            messages=[m for m in c["messages"] if m["name"] not in ("KeyUpdateA", "KeyStatusA")]
        ),
        "ecu_a に、鍵 UNLOCK_CMD の更新がない",
    ),
    "書いていない道具": (lambda c: c.pop("externals"), "ECU key_tool がない"),
    "道具の名前が ECU と重なる": (
        lambda c: c["externals"].append("ecu_a"),
        "externals の ecu_a が ECU と重なる",
    ),
    "ECU が使わないメッセージ": (
        lambda c: (
            c["externals"].append("logger"),
            second_message(c, sender="key_tool", receivers=["logger"]),
        ),
        "Other：ECU が送り手にも受け手にもない",
    ),
    # 替える鍵：更新専用の鍵まで替えられると、次の更新ができなくなる
    "ない鍵を替える": (lambda c: update(c).update(target="NOPE"), "鍵 NOPE がない"),
    "自分自身を替える": (
        lambda c: update(c).update(target="KEY_UPDATE_A"),
        "更新専用の鍵 KEY_UPDATE_A は替えられない",
    ),
    "ほかの更新専用の鍵を替える": (
        lambda c: update(c).update(target="KEY_UPDATE_B"),
        "更新専用の鍵 KEY_UPDATE_B は替えられない",
    ),
    "その ECU が使っていない鍵を替える": (
        lambda c: (
            c["keys"].append({"id": 9, "name": "UNUSED"}),
            update(c).update(target="UNUSED"),
            message(c, "KeyStatusA").update(key="UNUSED"),
        ),
        "ecu_a は、鍵 UNUSED を使っていない",
    ),
    "ない返事": (lambda c: update(c).update(status="Nope"), "メッセージ Nope がない"),
    "返事の送り手が、更新を受ける ECU でない": (
        lambda c: message(c, "KeyStatusA").update(sender="ecu_b"),
        "KeyStatusA の送り手・受け手",
    ),
    "2つの更新が同じ返事を使う": (lambda c: update(c).update(status="KeyStatusB"), "使い回し"),
    "返事が、替える鍵を使っていない": (
        lambda c: message(c, "KeyStatusA").update(key="KEY_UPDATE_A"),
        "KeyStatusA の鍵は UNLOCK_CMD",
    ),
    "返事の中身が 8 バイトでない": (
        lambda c: message(c, "KeyStatusA").update(payload_bytes=24),
        "KeyStatusA の中身は 8 バイト",
    ),
    # 更新と返事の形：BSW は長さと役割を決めうちで読むので、違う形を通すと、鍵を読み違える
    "更新の中身が 24 バイトでない": (
        lambda c: message(c, "KeyUpdateA").update(payload_bytes=40),
        "中身は 24 バイト",
    ),
    "更新の受け手が2つ": (
        lambda c: message(c, "KeyUpdateA")["receivers"].append("ecu_b"),
        "受け手は1つの ECU だけ",
    ),
    "更新に信号がある": (
        lambda c: message(c, "KeyUpdateA").update(signals=[{"name": "x", "type": "KeyRequest", "byte": 0}]),
        "KeyUpdateA に信号",
    ),
    "返事に信号がある": (
        lambda c: message(c, "KeyStatusA").update(signals=[{"name": "x", "type": "KeyRequest", "byte": 0}]),
        "KeyStatusA に信号",
    ),
    "更新が、問いも使う": (
        lambda c: message(c, "KeyUpdateA").update(challenge=copy.deepcopy(challenge(c))),
        "KeyUpdateA は challenge と一緒に使えない",
    ),
    "問いのメッセージを、返事に使う": (lambda c: update(c).update(status="UnlockStart"), "使い回し"),
    "更新専用の鍵を、ほかのメッセージでも使う": (
        lambda c: second_message(c, key="KEY_UPDATE_A"),
        "更新専用の鍵 KEY_UPDATE_A を、ほかのメッセージでも使っている",
    ),
    "2つの ECU で、同じ更新専用の鍵を使う": (
        lambda c: message(c, "KeyUpdateB").update(key="KEY_UPDATE_A"),
        "更新専用の鍵 KEY_UPDATE_A を、ほかのメッセージでも使っている",
    ),
}


def speed_port(c: dict[str, Any]) -> dict[str, Any]:
    return port(c, "ecu_b", "VehicleSpeed")


# 数の範囲と、受け取った値の期限の書き方の誤り
BROKEN_SPEED: dict[str, tuple[Callable[[dict[str, Any]], Any], str]] = {
    "範囲の最小が最大より大きい": (
        lambda c: value_type(c, "VehicleSpeed").update(range={"min": 9, "max": 8}),
        "型 VehicleSpeed の range：min が max より大きい",
    ),
    "範囲が、読めない値の印（255）を含む": (
        lambda c: value_type(c, "VehicleSpeed").update(range={"min": 0, "max": 255}),
        "254",
    ),
    "範囲と values の数が重なる": (
        lambda c: value_type(c, "VehicleSpeed").update(range={"min": 0, "max": 254}),
        "型 VehicleSpeed：UNKNOWN の値 254 が range と重なる",
    ),
    # 値の期限：古い値を使い続けないための設定。意味のない口に書いたら、効いていると誤解する
    "期限を、送る口に書いた": (
        lambda c: port(c, "ecu_b", "LockOutput").update(max_age_ms=500),
        "LockOutput：max_age_ms は、CAN か io から状態を受ける口だけに書く",
    ),
    "期限を、出来事の口に書いた": (
        lambda c: port(c, "ecu_b", "UnlockRequest").update(max_age_ms=500),
        "UnlockRequest：max_age_ms は、CAN か io から状態を受ける口だけに書く",
    ),
    "期限を、io の出来事の口に書いた": (
        lambda c: port(c, "ecu_a", "KeyInput").update(max_age_ms=500),
        "KeyInput：max_age_ms は、CAN か io から状態を受ける口だけに書く",
    ),
    "io の口の期限が、周期の倍数でない": (
        lambda c: port(c, "ecu_b", "DoorInput").update(max_age_ms=205),
        "DoorInput：max_age_ms が、SmartUnlock_Step の周期 10 ms の倍数でない",
    ),
    "ドアの期限が周期と同じ": (
        lambda c: port(c, "ecu_b", "DoorInput").update(max_age_ms=10),
        "DoorInput：max_age_ms は、SmartUnlock_Step の周期 10 ms より長くする",
    ),
    "期限があるのに、型に UNKNOWN がない": (
        lambda c: (
            value_type(c, "VehicleSpeed").update(values={"LOST": 254}),
            speed_port(c).update(initial="LOST"),
        ),
        "型 VehicleSpeed に UNKNOWN が要る",
    ),
    "期限があるのに、始めの値が UNKNOWN でない": (
        lambda c: (
            value_type(c, "VehicleSpeed")["values"].update(OTHER=253),
            speed_port(c).update(initial="OTHER"),
        ),
        "initial は UNKNOWN にする",
    ),
    "期限が、読む周期の倍数でない": (
        lambda c: speed_port(c).update(max_age_ms=505),
        "max_age_ms が、SmartUnlock_Step の周期 10 ms の倍数でない",
    ),
    "期限が 0": (lambda c: speed_port(c).update(max_age_ms=0), "minimum"),
    # 2つの周期で呼ばれる SWC は、短いほう（10 ms）で決める
    "期限が、短いほうの周期の倍数でない": (
        lambda c: port(c, "ecu_a", "SpeedInput").update(max_age_ms=205),
        "SpeedInput：max_age_ms が、SpeedSender_ReportMotion の周期 10 ms の倍数でない",
    ),
    "期限が、短いほうの周期と同じ": (
        lambda c: port(c, "ecu_a", "SpeedInput").update(max_age_ms=10),
        "SpeedInput：max_age_ms は、SpeedSender_ReportMotion の周期 10 ms より長くする",
    ),
    # 届かないことは、期限で見分ける。期限がない口に書いても、いつまでも知らせない
    "届かない知らせを、期限のない口に書いた": (
        lambda c: speed_port(c).pop("max_age_ms"),
        "VehicleSpeed：report_lost は、max_age_ms と一緒に書く",
    ),
    "届かない知らせを、送る口に書いた": (
        lambda c: port(c, "ecu_b", "LockOutput").update(report_lost=True),
        "LockOutput：report_lost は、max_age_ms と一緒に書く",
    ),
    "届かない知らせに false と書いた": (
        lambda c: speed_port(c).update(report_lost=False),
        "True was expected",
    ),
    # 書けなかった値を捨てる印。値を覚えるのは io に書く部品だけなので、ほかに書いても何も変わらない
    "捨てる印を、受ける口に書いた": (
        lambda c: port(c, "ecu_b", "DoorInput").update(keep_last=False),
        "DoorInput：keep_last は、io に出す口だけに書く",
    ),
    "捨てる印を、CAN に送る口に書いた": (
        lambda c: port(c, "ecu_a", "SpeedOutput").update(keep_last=False),
        "SpeedOutput：keep_last は、io に出す口だけに書く",
    ),
    "捨てる印を、車の状態の口に書いた": (
        lambda c: port(c, "ecu_b", "VehicleMotion").update(keep_last=False),
        "VehicleMotion：keep_last は、io に出す口だけに書く",
    ),
    "捨てる印に true と書いた": (
        lambda c: port(c, "ecu_b", "LockOutput").update(keep_last=True),
        "False was expected",
    ),
}


def motion_ports(c: dict[str, Any], ecu: str = "ecu_b") -> list[dict[str, Any]]:
    """車の状態の口がある SWC の、口の一覧。"""
    return next(s["ports"] for s in c["ecus"][ecu]["swcs"] if any("mode" in p for p in s["ports"]))


def motion_port(c: dict[str, Any], ecu: str = "ecu_b") -> dict[str, Any]:
    return next(p for p in motion_ports(c, ecu) if "mode" in p)


# 車の状態を BSW に知らせる口の書き方の誤り
BROKEN_MODE: dict[str, tuple[Callable[[dict[str, Any]], Any], str]] = {
    "ecu_a に状態の口がない": (
        lambda c: motion_ports(c, "ecu_a").remove(motion_port(c, "ecu_a")),
        "ecu_a：mode が vehicle_motion の口が 0 個ある",
    ),
    "ecu_b に状態の口がない": (
        lambda c: motion_ports(c).remove(motion_port(c)),
        "ecu_b：mode が vehicle_motion の口が 0 個ある",
    ),
    "状態の口が2つ": (
        lambda c: motion_ports(c).append({**motion_port(c), "name": "Second"}),
        "ecu_b：mode が vehicle_motion の口が 2 個ある",
    ),
    # 車の状態の口：BSW が走行中を見分けるのに使うので、向き・種類・型・番号まで決めておく
    "状態の口が入力": (
        lambda c: motion_port(c).update(direction="in", initial="UNKNOWN"),
        "VehicleMotion：mode は、状態を送る口だけに書く",
    ),
    "状態の口が出来事": (
        lambda c: motion_port(c).update(kind="event"),
        "VehicleMotion：mode は、状態を送る口だけに書く",
    ),
    "状態の口が、ほかの型": (
        lambda c: motion_port(c).update(type="DoorState"),
        "型 DoorState の値が、BSW の決まり",
    ),
    # 型の値：BSW は番号で見分けるので、名前と番号の組が違うと、走行中を停車中と取り違える
    "状態の型の値が足りない": (
        lambda c: value_type(c, "VehicleMotion")["values"].pop("STOPPED"),
        "型 VehicleMotion の値が、BSW の決まり",
    ),
    "状態の型の番号が違う": (
        lambda c: value_type(c, "VehicleMotion")["values"].update(MOVING=2, STOPPED=1),
        "型 VehicleMotion の値が、BSW の決まり",
    ),
    "状態の型に range がある": (
        lambda c: value_type(c, "VehicleMotion").update(range={"min": 10, "max": 20}),
        "型 VehicleMotion の値が、BSW の決まり",
    ),
    "つなぎ先を2つ書いた": (lambda c: motion_port(c).update(io="motion"), "valid under each of"),
    "知らない mode": (lambda c: motion_port(c).update(mode="door"), "is not one of"),
}


def add_runnables(c: dict[str, Any], total: int) -> None:
    """ecu_a の Runnable の合計を total にする（2つの SWC に分かれた数を、合わせて数える）。"""
    swcs = c["ecus"]["ecu_a"]["swcs"]
    count = sum(len(s["runnables"]) for s in swcs)
    swcs[0]["runnables"] += [{"name": f"Extra_{i}", "period_ms": 10} for i in range(total - count)]


# 名前 → （設定の壊し方、誤りの文に入るはずの言葉）の全部
ALL_BROKEN = {**BROKEN, **BROKEN_CHALLENGE, **BROKEN_UPDATE, **BROKEN_SPEED, **BROKEN_MODE}
