"""生成した C そのものを、いろいろな設定で確かめる。

生成したコードは手で直さないので、悪い所があれば、生成器（tools/vecugen/）を直す。
"""

import copy
import importlib.util
import re
import shutil
import subprocess
from collections.abc import Callable
from pathlib import Path
from typing import Any

import jinja2
import pytest
import yaml
from variants import VARIANTS
from vecugen import generate
from vecugen.generate import render, write_all
from vecugen.model import ConfigError, load
from vecugen.names import macros

ROOT = Path(__file__).resolve().parents[2]
CONFIG = ROOT / "config/system.yaml"
SCHEMA = ROOT / "config/schema/system.schema.json"
ECUS = 2
# 1つの ECU につき、Rte.c・Bsw_Cfg.c と、Rte.h を作る
C_SOURCES = 2 * ECUS
GENERATED_FILES = 3 * ECUS

# イメージの中（/opt/wolfssl がある）では飛ばさない。道具がなければ、テストが落ちて気づける
only_in_image = pytest.mark.skipif(
    shutil.which("clang-19") is None and not Path("/opt/wolfssl").exists(),
    reason="開発用のイメージの中だけで見る",
)


def load_changed(change: Callable[[dict[str, Any]], Any], tmp_path: Path) -> dict[str, Any]:
    config = copy.deepcopy(load(CONFIG, SCHEMA))
    change(config)
    path = tmp_path / "system.yaml"
    path.write_text(yaml.safe_dump(config, allow_unicode=True), encoding="utf-8")
    return load(path, SCHEMA)


@pytest.fixture(params=VARIANTS.values(), ids=VARIANTS.keys())
def config(request: pytest.FixtureRequest, tmp_path: Path) -> dict[str, Any]:
    return load_changed(request.param, tmp_path)


@only_in_image
def test_generated_code_follows_c_rules(
    config: dict[str, Any], tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    """手書きの C と同じ決まり（docs/standard/03-coding.md）を、例外なしで守る。"""
    spec = importlib.util.spec_from_file_location("c_rules", ROOT / "tools/c_rules.py")
    assert spec and spec.loader
    c_rules = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(c_rules)
    out = tmp_path / "generated"
    write_all(config, out)
    rules = tmp_path / "rules.yaml"
    rules.write_text("{}", encoding="utf-8")
    sources = sorted(str(path) for path in out.glob("*/*.c"))
    assert len(sources) == C_SOURCES
    code = c_rules.main([f"--config={rules}", f"--generated={out}", f"-I{ROOT / 'bsw/include'}", *sources])
    assert code == 0, capsys.readouterr().out


@only_in_image
@pytest.mark.parametrize("compiler", ["gcc", "clang-19"])
def test_generated_code_has_no_warning(config: dict[str, Any], tmp_path: Path, compiler: str) -> None:
    write_all(config, tmp_path)
    flags = "-std=c11 -fsyntax-only -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Wshadow"
    flags += " -Wmissing-prototypes -Wundef -Wunused-macros -pedantic"
    for ecu in config["ecus"]:
        folder = tmp_path / ecu
        command = [compiler, *flags.split(), f"-I{folder}", f"-I{ROOT / 'bsw/include'}"]
        done = subprocess.run([*command, *map(str, folder.glob("*.c"))], capture_output=True, text=True)
        assert done.returncode == 0, done.stderr


def test_generated_code_is_formatted(config: dict[str, Any], tmp_path: Path) -> None:
    """手書きの C と同じ整形。1行の長さだけは見ない（名前の長さで変わり、設定を書く人には直せないため）。"""
    write_all(config, tmp_path)
    style = yaml.safe_load((ROOT / ".clang-format").read_text(encoding="utf-8")) | {"ColumnLimit": 0}
    (tmp_path / ".clang-format").write_text(yaml.safe_dump(style), encoding="utf-8")
    files = sorted(str(path) for path in tmp_path.glob("*/*.[ch]"))
    assert len(files) == GENERATED_FILES
    done = subprocess.run(
        ["clang-format", "--dry-run", "--Werror", *files], capture_output=True, text=True, encoding="utf-8"
    )
    assert done.returncode == 0, done.stderr


def test_current_config_fits_in_line_limit() -> None:
    limit = yaml.safe_load((ROOT / ".clang-format").read_text(encoding="utf-8"))["ColumnLimit"]
    for ecu in ("ecu_a", "ecu_b"):
        for name, text in render(load(CONFIG, SCHEMA), ecu).items():
            assert max(len(line) for line in text.splitlines()) <= limit, name


def test_every_template_branch_is_used(tmp_path: Path, monkeypatch: pytest.MonkeyPatch) -> None:
    """設定の組が、テンプレートの分かれ道を全部通る。通らない所は、上のテストで見ていないことになる。"""
    marks: set[str] = set()

    def mark(match: re.Match[str]) -> str:
        name = f"@@{len(marks)}@@"
        marks.add(name)
        return match.group(0) + name

    for template in generate.TEMPLATES.glob("*.j2"):
        text = re.sub(r"\{% (?:if|elif|else|for) ?.*?%\}", mark, template.read_text(encoding="utf-8"))
        (tmp_path / template.name).write_text(text, encoding="utf-8")
    monkeypatch.setattr(generate, "TEMPLATES", tmp_path)
    assert marks
    for change in VARIANTS.values():
        config = load_changed(change, tmp_path)
        for ecu in config["ecus"]:
            marks -= set(re.findall(r"@@\d+@@", "".join(render(config, ecu).values())))
    left = [
        line
        for path in tmp_path.glob("*.j2")
        for line in path.read_text(encoding="utf-8").splitlines()
        if any(name in line for name in marks)
    ]
    assert not left


def test_macro_list_matches_generated_code(config: dict[str, Any]) -> None:
    """名前の重なりを確かめる表（vecugen/names.py）に、出す定数の抜けがない。"""
    for ecu in config["ecus"]:
        text = "".join(render(config, ecu).values())
        assert sorted(re.findall(r"^#define (\w+)", text, re.MULTILINE)) == sorted(macros(config, ecu))


def swc(c: dict[str, Any], ecu: str) -> dict[str, Any]:
    found: dict[str, Any] = c["ecus"][ecu]["swcs"][0]
    return found


def only_ports(c: dict[str, Any], key: str) -> None:
    """ecu_b の口を、つなぎ先が key のものと、車の状態だけにする。"""
    ports = swc(c, "ecu_b")["ports"]
    ports[:] = [p for p in ports if key in p or "mode" in p]


def add_ecu_without_message(c: dict[str, Any]) -> None:
    port = {"name": "In", "direction": "in", "kind": "event", "type": "KeyRequest", "io": "in"}
    step = {"name": "Step", "period_ms": 10}
    c["ecus"]["ecu_c"] = {"swcs": [{"name": "Part", "runnables": [step], "ports": [port]}]}


def add_port(c: dict[str, Any], name: str, io: str, direction: str = "out") -> None:
    port = {"name": name, "direction": direction, "kind": "event", "type": "KeyRequest", "io": io}
    swc(c, "ecu_a")["ports"].append(port)


def split_name(c: dict[str, Any]) -> None:
    """SWC「A_B」の口「C」と、SWC「A」の口「B_C」は、C の関数の名前が同じになる。"""
    c["ecus"]["ecu_a"]["swcs"][0].update(name="A_B")
    c["ecus"]["ecu_a"]["swcs"][1].update(name="A")
    add_port(c, "C", "first")
    port = {"name": "B_C", "direction": "out", "kind": "event", "type": "KeyRequest", "io": "second"}
    c["ecus"]["ecu_a"]["swcs"][1]["ports"].append(port)


# 名前 → （設定の壊し方、誤りの文に入るはずの言葉）
REJECTED: dict[str, tuple[Callable[[dict[str, Any]], Any], str]] = {
    "io の口が1つもない": (lambda c: only_ports(c, "signal"), "ecu_b：io につなぐ口が1つもない"),
    "io の入力が多すぎる": (
        lambda c: [add_port(c, f"In{i}", f"in_{i}", direction="in") for i in range(9)],
        "ecu_a：io から受ける口が 11 個ある（上限は 9 個）",
    ),
    "メッセージが1つもない": (add_ecu_without_message, "ecu_c：送る・受けるメッセージが1つもない"),
    "型の値と、io の名前": (
        lambda c: (
            c["types"][0].update(name="Io"),
            rename_type(c, "KeyRequest", "Io"),
            add_port(c, "X", "none"),
        ),
        "ecu_a の C の定数 IO_NONE が重なっている",
    ),
    "決まった名前（RTE_TICK_MS）": (
        lambda c: swc(c, "ecu_a").update(name="Rte", params=[{"name": "TICK_MS", "value": 10}]),
        "ecu_a の C の定数 RTE_TICK_MS が重なっている",
    ),
    "SWC と口の名前のつなぎ目": (split_name, "ecu_a の口の C の名前 A_B_C が重なっている"),
}


def rename_type(c: dict[str, Any], old: str, new: str) -> None:
    for m in c["messages"]:
        for s in m["signals"]:
            s["type"] = new if s["type"] == old else s["type"]
    for p in (p for ecu in c["ecus"].values() for s in ecu["swcs"] for p in s["ports"]):
        p["type"] = new if p["type"] == old else p["type"]


@pytest.mark.parametrize(("change", "expected"), REJECTED.values(), ids=REJECTED.keys())
def test_config_that_cannot_become_good_c_is_rejected(
    change: Callable[[dict[str, Any]], Any], expected: str, tmp_path: Path
) -> None:
    with pytest.raises(ConfigError, match=re.escape(expected)):
        load_changed(change, tmp_path)


def test_template_uses_only_prepared_values() -> None:
    """判断は Python の側に置く。テンプレートで絞り込みを始めると、どの設定で何が出るか追えなくなる。"""
    env = jinja2.Environment(autoescape=True)
    for template in generate.TEMPLATES.glob("*.j2"):
        text = template.read_text(encoding="utf-8")
        env.parse(text)
        assert not re.search(r"selectattr|{% set|==\s*\d", text), template.name
