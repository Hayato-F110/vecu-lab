"""ネットワーク構成図（docs/network.md）と、01 の ECU の表が、設定の正本と食い違っていないか。

見ないもの：信号の日本語の名前（「ドアのセンサー」など）の正しさ。正本に日本語の名前がないため。
"""

import re
from pathlib import Path
from typing import Any

import pytest
import yaml

ROOT = Path(__file__).resolve().parents[2]
NETWORK = (ROOT / "docs/network.md").read_text(encoding="utf-8")
ARCHITECTURE = (ROOT / "docs/standard/01-architecture.md").read_text(encoding="utf-8")
SYSTEM: dict[str, Any] = yaml.safe_load((ROOT / "config/system.yaml").read_text(encoding="utf-8"))
# フレームの長さ ＝ 中身 ＋ カウンター 8 ＋ 認証タグ 16（02 の「フレームの形」）
ADDED_BYTES = 24
HEADER = "| CAN ID | メッセージ | 送り手 | 受け手 | 鍵 | 中身の暗号化 | MAC | フレームの長さ | 送るとき |"
# 正本には守り方の欄がない。今は全部を AES-128-GCM で守るので、どの行も同じ（SWR-010）
PROTECTION = ("する", "付ける")
# 図2の塗りの色 → 文での色の名前
FILLS = {"#dcefe0": "緑", "#fff6cc": "黄", "#fde8d7": "橙", "#e8defa": "紫"}
# 図3の、両方向の線
LINKS = {"test a", "test b", "a vcan", "b vcan", "test vcan", "a sa", "b sb"}

Row = tuple[str, ...]


def figure(text: str, number: int) -> str:
    """文書の number 番目の図。"""
    figures: list[str] = re.findall(r"^```mermaid\n(.*?)^```$", text, re.MULTILINE | re.DOTALL)
    return figures[number - 1]


def port_of(signal: str) -> tuple[dict[str, Any], dict[str, Any]]:
    """その信号を送る SWC と、その口。"""
    swcs = [swc for ecu in SYSTEM["ecus"].values() for swc in ecu["swcs"]]
    return next(
        (s, p) for s in swcs for p in s["ports"] if p.get("signal") == signal and p["direction"] == "out"
    )


def send_times() -> dict[str, str]:
    """メッセージ → 「送るとき」の文。"""
    times = {}
    for m in SYSTEM["messages"]:
        if "challenge" in m:
            start, question = m["challenge"]["start"], m["challenge"]["challenge"]
            swc, port = port_of(f"{m['name']}.{m['signals'][0]['name']}")
            period = f"{swc['runnables'][0]['period_ms']} ms ごと"
            times[start] = period if port["kind"] == "state" else "キーの操作があったとき"
            times[question] = f"{start} が確かめに通ったとき"
            times[m["name"]] = f"問い（{question}）に答えるとき"
        if "key_update" in m:
            times[m["name"]] = "鍵を替えるとき"
            times[m["key_update"]["status"]] = "鍵を替えたあと"
    return times


def table_problems(text: str) -> list[str]:
    times = send_times()
    wanted = [
        (
            f"0x{m['can_id']:03X}",
            m["name"],
            m["sender"],
            "・".join(m["receivers"]),
            m["key"],
            *PROTECTION,
            f"{m['payload_bytes'] + ADDED_BYTES} バイト",
            times[m["name"]],
        )
        for m in SYSTEM["messages"]
    ]
    lines = re.findall(r"^\| (0x\w+ \|.*) \|$", text, re.MULTILINE)
    rows = [tuple(c.strip() for c in line.split("|")) for line in lines]
    problems = [] if HEADER in text else ["表の見出しが違う"]
    return problems + (
        [] if sorted(rows) == sorted(wanted) else [f"表と正本の違い：{set(rows) ^ set(wanted)}"]
    )


def key_colors(text: str) -> dict[str, str]:
    """図2の色の名前（unlock など）→ 鍵。図の塗りの色と、下の文の「緑は `鍵`」からたどる。"""
    words = dict(re.findall(r"([緑黄橙紫])は `(\w+)`", text))
    fills = re.findall(r"classDef (\w+) fill:(#\w+)", figure(text, 2))
    return {name: words.get(FILLS[fill], "") for name, fill in fills if fill in FILLS}


def message_arrows(text: str) -> list[Row]:
    """図2の矢印：（送り手の印、メッセージ、受け手の印、ID・名前・送り手・受け手・鍵…）"""
    diagram = figure(text, 2)
    ends = dict(re.findall(r'^ *(\w+)\["(\w+)"\]:::\w+$', diagram, re.MULTILINE))
    frames = {n: rest for n, *rest in re.findall(r'(\w+)\["(0x\w+) (\w+)"\]:::(\w+)', diagram)}
    colors = key_colors(text)
    arrows = re.findall(r"^ *(\w+) --> (\w+) --> (\w+)$", diagram, re.MULTILINE)
    return [
        (s, frames[m][1], r, frames[m][0], ends[s], ends[r], colors.get(frames[m][2], ""))
        for s, m, r in arrows
    ]


def diagram_problems(text: str) -> list[str]:
    arrows = message_arrows(text)
    wanted = [
        (m["name"], f"0x{m['can_id']:03X}", m["sender"], receiver, m["key"])
        for m in SYSTEM["messages"]
        for receiver in m["receivers"]
    ]
    drawn = [(a[1], *a[3:]) for a in arrows]
    problems = [] if sorted(drawn) == sorted(wanted) else [f"図と正本の違い：{set(drawn) ^ set(wanted)}"]
    # 前のメッセージを受けた箱が、次のメッセージを送る（流れる順）
    pairs = set()
    for m in SYSTEM["messages"]:
        if "challenge" in m:
            start, question = m["challenge"]["start"], m["challenge"]["challenge"]
            pairs |= {(start, question), (question, m["name"])}
        if "key_update" in m:
            pairs.add((m["name"], m["key_update"]["status"]))
    found = {(one[1], two[1]) for one in arrows for two in arrows if one[2] == two[0]}
    return problems + ([f"流れる順が違う：{found ^ pairs}"] if found != pairs else [])


def ports(ecu: str, direction: str) -> set[str]:
    """その ECU の、外とつながる入力（in）・出力（out）の名前。"""
    swcs = SYSTEM["ecus"][ecu]["swcs"]
    return {p["io"] for s in swcs for p in s["ports"] if "io" in p and p["direction"] == direction}


def overview_problems(text: str) -> list[str]:
    """外とつながる入力・出力が、正しい ECU と向きで全部あり、CAN を使うものが全部バスにつながるか。"""
    diagram = figure(text, 1)
    nodes = {n: label.split("<br/>") for n, label in re.findall(r'(\w+)\["([^"]+)"\]:::\w+', diagram)}
    arrows = re.findall(r"^ *(\w+) --> (\w+)$", diagram, re.MULTILINE)
    problems = []
    for ecu in SYSTEM["ecus"]:
        sources = [name for s, e in arrows if e == ecu for name in nodes[s][1:]]
        targets = [name for s, e in arrows if s == ecu for name in nodes[e][1:]]
        # event は正本にない。基本ソフトが、どの ECU でも出す（EcuM_Output.c）
        for found, wanted in ((sources, ports(ecu, "in")), (targets, ports(ecu, "out") | {"event"})):
            problems += (
                [f"{ecu} の入出力が違う：{set(found) ^ wanted}"] if sorted(found) != sorted(wanted) else []
            )
    joined = {n for pair in re.findall(r"^ *(\w+) <==> (\w+)$", diagram, re.MULTILINE) for n in pair} - {
        "bus"
    }
    users = {u for m in SYSTEM["messages"] for u in (m["sender"], *m["receivers"])}
    names = {n if n in SYSTEM["ecus"] else nodes[n][-1] for n in joined}
    return problems + ([f"バスにつながるものが違う：{names ^ users}"] if names != users else [])


def place_problems(text: str) -> list[str]:
    """図3の両方向の線。"""
    found = re.findall(r"^ *(\w+) <[-=]+>(?:\|[^|]*\|)? (\w+)$", figure(text, 3), re.MULTILINE)
    return [] if {" ".join(pair) for pair in found} == LINKS else ["図3の線が違う"]


def duty_problems(text: str) -> list[str]:
    """01 の図のバスの向きと、表の「入力」「出力」の列に、外の信号と CAN のメッセージが過不足なくあるか。"""
    header = "| ECU | 役割 | 入力 | 出力 | 持たないもの |"
    problems = [] if header in text else ["表の見出しが違う"]
    first = figure(text, 1)
    problems += [] if "a <==>|" in first and "bus <==> b[" in first else ["バスの線が両方向でない"]
    for ecu in SYSTEM["ecus"]:
        row = re.search(rf"^\| `{ecu}` .*\|$", text, re.MULTILINE)
        if row is None:
            problems.append(f"{ecu} の行がない")
            continue
        cells = row[0].strip("|").split("|")
        received = {m["name"] for m in SYSTEM["messages"] if ecu in m["receivers"]}
        sent = {m["name"] for m in SYSTEM["messages"] if m["sender"] == ecu}
        for column, names in ((2, ports(ecu, "in") | received), (3, ports(ecu, "out") | sent)):
            different = set(re.findall(r"`(\w+)`", cells[column])) ^ names
            problems += [f"{ecu} の {column + 1} 列目が違う：{different}"] if different else []
    return problems


def network_problems(text: str) -> list[str]:
    return [*table_problems(text), *diagram_problems(text), *overview_problems(text), *place_problems(text)]


def test_network_documents_match_config() -> None:
    assert network_problems(NETWORK) == []
    assert duty_problems(ARCHITECTURE) == []


def test_speed_frames_per_second() -> None:
    """「1秒に15フレーム、480 バイト」が、正本の周期と長さから計算した値と同じか。"""
    swc, _ = port_of("VehicleSpeed.speed")
    times = 1000 // swc["runnables"][0]["period_ms"]
    frames = [m["payload_bytes"] + ADDED_BYTES for m in SYSTEM["messages"] if m["key"] == "SPEED"]
    sentence = f"1秒に{times * len(frames)}フレーム。フレームの長さの合計は {times * sum(frames)} バイト"
    assert sentence in NETWORK


# ---- 食い違いを、本当に見つけられるか（わざと壊して確かめる） ----


@pytest.mark.parametrize("name", [m["name"] for m in SYSTEM["messages"]])
def test_finds_missing_and_repeated_message(name: str) -> None:
    line = next(x for x in NETWORK.splitlines() if x.startswith("| 0x") and f"| {name} |" in x)
    assert table_problems(NETWORK.replace(line + "\n", ""))
    assert table_problems(NETWORK.replace(line, f"{line}\n{line}"))
    node = re.search(rf'(\w+)\["0x\w+ {name}"\]', NETWORK)
    assert node is not None
    arrow = next(x for x in NETWORK.splitlines() if f"--> {node[1]} -->" in x)
    assert diagram_problems(NETWORK.replace(arrow + "\n", ""))
    assert diagram_problems(NETWORK.replace(arrow, f"{arrow}\n{arrow}"))


@pytest.mark.parametrize(
    ("old", "new"),
    [
        # 表
        ("| 0x120 |", "| 0x12F |"),
        ("| KeyUpdateA | key_tool | ecu_a |", "| KeyUpdateA | key_tool | ecu_b |"),
        ("| KEY_UPDATE_A | する | 付ける | 48 バイト |", "| KEY_UPDATE_A | する | 付ける | 32 バイト |"),
        ("| KEY_UPDATE_B | する |", "| KEY_UPDATE_B | しない |"),
        ("| KEY_UPDATE_B | する | 付ける |", "| KEY_UPDATE_B | する | 付けない |"),
        (
            "| ecu_b | SPEED | する | 付ける | 32 バイト | 200 ms",
            "| ecu_b | UNLOCK_CMD | する | 付ける | 32 バイト | 200 ms",
        ),
        ("| 32 バイト | 200 ms ごと |", "| 32 バイト | 100 ms ごと |"),
        ("| 問い（UnlockChallenge）に答えるとき |", "| キーの操作があったとき |"),
        ("| 送り手 | 受け手 | 鍵 |", "| 受け手 | 送り手 | 鍵 |"),
        # 図2
        ("0x120 UnlockCmd", "0x12F UnlockCmd"),
        ("u2 --> m122 --> u3", "u3 --> m122 --> u2"),
        ("u1 --> m121 --> u2", "u3 --> m121 --> u4"),
        ('KeyUpdateB"]:::keyb', 'KeyUpdateB"]:::keya'),
        ("classDef keyb fill:#e8defa", "classDef keyb fill:#fde8d7"),
        ("緑は `UNLOCK_CMD`、黄は `SPEED`", "緑は `SPEED`、黄は `UNLOCK_CMD`"),
        # 図1
        ("i4 --> ecu_b", "i4 --> ecu_a"),
        ("i1 --> ecu_a", "ecu_a --> i1"),
        ("    ecu_b --> o3\n", ""),
        ("    ecu_a --> o5\n", ""),
        ("door_fault<br/>lock_fault", "door_fault"),
        ("    ecu_a <==> bus\n", ""),
        ("bus <==> ecu_b", "bus ==> ecu_b"),
        ("    tool <==> bus\n", ""),
        # 図3
        ("    a <==>|SocketCAN| vcan\n", ""),
        ("a <--> sa", "a <--> sb"),
    ],
)
def test_finds_wrong_network(old: str, new: str) -> None:
    assert NETWORK.count(old) == 1
    assert network_problems(NETWORK.replace(old, new))


@pytest.mark.parametrize(
    ("old", "new"),
    [
        ("、錠の位置 `lock_state`", ""),
        ("車速の入力の故障 `speed_input_fault`", "`speed_input_fault` `lock_fault`"),
        ("`KeyStatusB`", "`KeyStatusA`"),
        ("| ECU | 役割 | 入力 | 出力 |", "| ECU | 役割 | 出力 | 入力 |"),
        ("| `ecu_b` ドア制御 |", "| ドア制御 |"),
        ("bus <==> b[", "b ==> bus["),
    ],
)
def test_finds_wrong_duty_table(old: str, new: str) -> None:
    assert ARCHITECTURE.count(old) == 1
    assert duty_problems(ARCHITECTURE.replace(old, new))
