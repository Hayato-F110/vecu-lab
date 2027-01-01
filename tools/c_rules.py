"""C の書き方の決まり（docs/standard/03-coding.md）が守られているかを、clang が出す構文の木で確かめる。

使い方：python tools/c_rules.py --generated <生成した C> -I <自分のヘッダー> --outside <外のヘッダー> …

文字の並びで探すと、コメントの中の if や、else if を数え間違える。構文の木なら、マクロの中の関数も見られる。
例外と、まだ直していない数は config/c_rules.yaml に、使わない言葉は config/c_banned.yaml に書く。
1つでも破っていれば 1 で終わる。
"""

import argparse
import json
import os
import re
import subprocess
import sys
from collections import Counter
from collections.abc import Iterator
from concurrent.futures import ProcessPoolExecutor
from functools import partial
from pathlib import Path
from typing import Any, NamedTuple

import c_rules_banned
import c_rules_files
import c_rules_flow
import c_rules_forms
import c_rules_layout
import c_rules_syntax
import yaml
from c_tree import Node, Place, children, fill_places, place

ROOT = Path(__file__).resolve().parents[1]
CLANG = "clang-19"  # docker/Dockerfile が入れる版
COMPILE = [CLANG, "-std=c11", "-D_GNU_SOURCE", "-fsyntax-only"]
MAX_JOBS = 4  # これより増やすと、CI の CPU（4つ）を、同時に流すほかの検査と取り合う
FEW_FILES = 8  # これより少なければ、プロセスを作らずに読む。作る時間のほうが長い
MAX_PARAMS = 3
MAX_IF_DEPTH = 3
MAX_COMPLEXITY = 10  # 分かれ道の数＋1

ELSE = "else の説明がない"
RETURN = "return が最後でない"
PARAMS = "引数が多い"
NEST = "if が深い"
BRANCH = "分かれ道が多い"

COMMENT = re.compile(r"/\*(.*?)\*/|//([^\n]*)", re.DOTALL)
BRANCH_KINDS = {"IfStmt", "ForStmt", "WhileStmt", "DoStmt", "CaseStmt", "ConditionalOperator"}


class Violation(NamedTuple):
    file: str
    line: int
    function: str
    rule: str


def has_comment(body: Node) -> bool:
    """中身のない { } の間に、空白でないコメントがあるか。"""
    begin, end = place(body["range"]["begin"]), place(body["range"]["end"])
    text = Path(begin.file).read_bytes()[begin.offset : end.offset].decode("utf-8")
    return any((block or line).strip() for block, line in COMMENT.findall(text))


def else_is_explained(node: Node) -> bool:
    if not node.get("hasElse"):
        return False
    body = children(node)[-1]
    if body["kind"] == "NullStmt":
        return False
    return body["kind"] != "CompoundStmt" or bool(children(body)) or has_comment(body)


class Checker:
    """1つの C のファイルと、そこから読んだ自分のヘッダーを見る。"""

    def __init__(self, own: list[Path], others: list[Path]) -> None:
        """others は外の部品の場所。own の中にあっても、自分のものと数えない。"""
        self.own = own
        self.others = others
        self.found: set[Violation] = set()
        self.functions: Counter[str] = Counter()

    def is_own(self, file: str) -> bool:
        path = Path(file).resolve()
        is_outside = any(path.is_relative_to(folder) for folder in self.others)
        return not is_outside and any(path.is_relative_to(folder) for folder in self.own)

    def texts(self, source: str) -> set[str]:
        """文字で見るファイル。マクロだけのヘッダーは構文の木に出ないので、フォルダのヘッダーを全部足す。"""
        return {source} | {str(header) for folder in self.own for header in folder.glob("*.h")}

    def outside(self, tree: Node) -> set[str]:
        """外のヘッダーが宣言した関数。引数と戻り値は、外の部品が決めている。"""
        functions = [node for node in children(tree) if node["kind"] == "FunctionDecl"]
        inside = {node["name"] for node in functions if self.is_own(place(node["loc"]).file)}
        outside = {node["name"] for node in functions if not self.is_own(place(node["loc"]).file)}
        # リンカーの --wrap の関数は、差し替える外の関数と、形を合わせるしかない
        wrapped = {name for name in inside if c_rules_files.WRAP.sub("", name) in outside}
        return outside | wrapped | (inside & c_rules_files.FUZZER_ENTRIES)

    def check(self, tree: Node) -> None:
        outside = self.outside(tree)
        for node in children(tree):
            body = [child for child in children(node) if child["kind"] == "CompoundStmt"]
            if node["kind"] == "FunctionDecl" and body and self.is_own(place(node["loc"]).file):
                self.check_function(node, body[0], is_ours=node["name"] not in outside)

    def check_values(self, source: str, tree: Node, facts: list[c_rules_files.Fact]) -> None:
        """関数の形のほかの決まり。ファイルどうしの関係は、facts に足して、全部を読んだあとで見る。"""
        own = [node for node in children(tree) if self.is_own(declared_at(node).file)]
        outside = self.outside(tree)
        allowed = c_rules_flow.given_to_outside(tree, outside)
        given = c_rules_forms.names_given_to_outside(tree, outside)
        zeros = c_rules_layout.zero_constants(own)
        for node in own:
            found = [
                *c_rules_syntax.check(node),
                *c_rules_flow.check(node, allowed, given),
                *c_rules_forms.check(node, allowed, given),
                *c_rules_layout.check(node, zeros),
            ]
            places = [(rule, place(location)) for rule, location in found]
            for rule, at in [*places, *c_rules_files.check_declaration(node)]:
                if self.is_own(at.file):
                    self.found.add(Violation(name_of(at.file), at.line, node.get("name", ""), rule))
            facts.append(c_rules_files.read_fact(source, node, promised=outside))
        self.found |= {
            named(violation) for violation in c_rules_files.confusing_names(own) if self.is_own(violation[0])
        }
        written = c_rules_layout.by_file(own)
        for file in self.texts(source):
            here = written[c_rules_layout.whole_path(file)]
            self.found |= {named(violation) for violation in c_rules_files.check_text(file, here)}

    def check_banned(self, source: str, tree: Node, banned: c_rules_banned.Banned) -> None:
        """使わないと決めた関数・言葉・ヘッダー（config/c_banned.yaml）。"""

        def report(file: str, line: int, function: str, name: str) -> None:
            rule = f"{c_rules_banned.BANNED}（{name}）"
            self.found.add(Violation(name_of(file), line, function, rule))

        for node in children(tree):
            if not self.is_own(place(node["loc"]).file):
                continue
            for name, at in banned.check_calls(node):
                if self.is_own(at.file) and banned.is_refused("functions", name, name_of(at.file)):
                    report(at.file, at.line, node.get("name", ""), name)
            for at in banned.check_fractions(node):
                if self.is_own(at.file) and banned.is_refused("words", "double", name_of(at.file)):
                    report(at.file, at.line, node.get("name", ""), c_rules_banned.FRACTION)
        for file in self.texts(source):
            for line, name in banned.check_text(Path(file).read_text(encoding="utf-8"), name_of(file)):
                report(file, line, "", name)

    def check_sizes(self, source: Path, tree: Node, options: list[str]) -> str:
        """構造体の大きさを、実際にコンパイルして確かめる。大きさのほかの理由で止まったら、その文を返す。"""
        own = [node for node in children(tree) if "loc" in node and self.is_own(place(node["loc"]).file)]
        structs, unmeasured = c_rules_forms.structs(own)
        for at in map(place, unmeasured):
            self.found.add(Violation(name_of(at.file), at.line, "構造体", c_rules_forms.UNMEASURED))
        probe = c_rules_forms.size_probe(source.resolve().as_posix(), set(structs))
        command = [*COMPILE, "-ferror-limit=0", "-x", "c", "-", *options]
        result = subprocess.run(  # noqa: S603  流すのは、いつも clang だけ
            command, input=probe, capture_output=True, text=True, encoding="utf-8"
        )
        wrong = set(c_rules_forms.PROBE_ERROR.findall(result.stderr))
        for name in wrong:
            at = place(structs[name])
            self.found.add(Violation(name_of(at.file), at.line, name, c_rules_forms.PADDING))
        return "" if wrong or result.returncode == 0 else result.stderr

    def check_function(self, node: Node, body: Node, *, is_ours: bool) -> None:
        """is_ours は、引数の数を自分で決められる関数か。"""
        name, start = node["name"], place(node["range"]["begin"])
        if not self.is_own(start.file):
            # bool で始まる関数。bool はシステムのマクロなので、始まりの場所がシステムのヘッダーになる
            start = place(node["loc"])
        self.functions[start.file] += 1

        def report(rule: str, at: Place) -> None:
            if self.is_own(at.file):
                self.found.add(Violation(name_of(at.file), at.line, name, rule))

        if is_ours and sum(child["kind"] == "ParmVarDecl" for child in children(node)) > MAX_PARAMS:
            report(PARAMS, start)
        last = children(body)[-1] if children(body) else None
        branches = 1
        for part, depth in walk(body, 0):
            at = place(part["range"]["begin"])
            branches += is_branch(part) and (
                self.is_own(at.file) or self.is_own(place(part["range"]["end"]).file)
            )
            if part["kind"] == "ReturnStmt" and part is not last:
                report(RETURN, at)
            if part["kind"] == "IfStmt" and not else_is_explained(part):
                report(ELSE, at)
            if part["kind"] == "IfStmt" and depth > MAX_IF_DEPTH:
                report(NEST, at)
        if branches > MAX_COMPLEXITY:
            report(BRANCH, start)


def declared_at(node: Node) -> Place:
    """宣言を書いた所。assert.h の static_assert はマクロなので、そのままだと、場所が assert.h になる。"""
    is_check = node["kind"] == "StaticAssertDecl"
    return place(c_rules_forms.written_at(node) if is_check else node["loc"])


def is_branch(node: Node) -> bool:
    """道が1つ増える所か。中身が同じ case の並び（case 1: case 2: …）は、最後の1つだけを数える。"""
    if node["kind"] == "CaseStmt" and children(node)[-1]["kind"] in ("CaseStmt", "DefaultStmt"):
        return False
    return node["kind"] in BRANCH_KINDS or node.get("opcode") in ("&&", "||")


def walk(node: Node, depth: int) -> Iterator[tuple[Node, int]]:
    """中の文を順に出す。depth は if の深さ。else if は、深くなったと数えない。"""
    parts = children(node)
    for part in parts:
        chained = node["kind"] == "IfStmt" and node.get("hasElse") and part is parts[-1]
        inner = depth + (part["kind"] == "IfStmt" and not chained)
        yield part, inner
        yield from walk(part, inner)


def name_of(file: str) -> str:
    path = Path(file).resolve()
    return path.relative_to(ROOT).as_posix() if path.is_relative_to(ROOT) else path.name


def named(found: c_rules_files.Found) -> Violation:
    file, line, function, rule = found
    return Violation(name_of(file), line, function, rule)


def seems_to_have_function(source: Path) -> bool:
    text = COMMENT.sub("", source.read_text(encoding="utf-8"))
    return re.search(r"\)\s*\{", text) is not None


def apply_config(found: set[Violation], config: dict[str, Any]) -> list[str]:
    """例外と、まだ直していない数を引いて、残った問題を返す。"""
    problems, left = [], set(found)
    for entry in config.get("exceptions") or []:
        where = f"{entry['file']} {entry['function']}：{entry['rule']}"
        hits = {
            v
            for v in found
            if (v.file, v.function, v.rule) == (entry["file"], entry["function"], entry["rule"])
        }
        # 理由のない例外と、直したのに残った例外を許すと、表が信じられなくなる
        if not (entry.get("reason") or "").strip():
            problems.append(f"例外に理由がない：{where}")
        elif not hits:
            problems.append(f"例外に当てはまる所がない（消す）：{where}")
        else:
            left -= hits
    remaining = {
        (file, rule): count
        for file, rules in (config.get("remaining") or {}).items()
        for rule, count in rules.items()
    }
    # ファイルと決まりごとに比べる。合計で比べると、1件直して1件足したことに気づけない
    counts = Counter((v.file, v.rule) for v in left)
    for key in sorted(remaining.keys() | counts.keys()):
        allowed = remaining.get(key, 0)
        if counts[key] < allowed:
            problems.append(
                f"直した分だけ、config の数を {allowed} から {counts[key]} に減らす：{key[0]} {key[1]}"
            )
        elif counts[key] > allowed:
            problems += [
                f"{v.file}:{v.line} {v.function}：{v.rule}" for v in sorted(left) if (v.file, v.rule) == key
            ]
    return problems


def read_tree(source: Path, options: list[str]) -> tuple[Node, str]:
    command = [*COMPILE, "-Xclang", "-ast-dump=json"]
    result = subprocess.run(  # noqa: S603  流すのは、いつも clang だけ
        [*command, *options, str(source)], capture_output=True, text=True, encoding="utf-8"
    )
    if result.returncode != 0:
        return {}, result.stderr
    tree: Node = json.loads(result.stdout)
    fill_places(tree)
    return tree, ""


def read_options(arguments: list[str]) -> argparse.Namespace:
    parser = argparse.ArgumentParser(description="C の書き方の決まりを確かめる")
    parser.add_argument("--config", type=Path, default=ROOT / "config/c_rules.yaml")
    parser.add_argument("--banned", type=Path, default=ROOT / "config/c_banned.yaml")
    parser.add_argument("--generated", type=Path, help="生成した C の場所。下に ECU ごとのフォルダがある")
    parser.add_argument("-I", dest="own", type=Path, action="append", default=[], help="自分のヘッダーの場所")
    parser.add_argument("--outside", action="append", default=[], help="外の部品のヘッダーの場所")
    parser.add_argument("--jobs", type=int, default=min(MAX_JOBS, os.cpu_count() or 1), help="同時に読む数")
    parser.add_argument("files", type=Path, nargs="+")
    return parser.parse_args(arguments)


def own_folders(source: Path, options: argparse.Namespace, config: dict[str, Any]) -> list[Path]:
    """このファイルを読むときの、自分のヘッダーの場所。

    生成したヘッダーは ECU ごとに違う。置き場所で決まらないものは、config の ecus に書く。
    どの ECU でも使う BSW は、最後の ECU のもので読む。
    """
    if not options.generated:
        return list(options.own)
    ecus = sorted(path for path in options.generated.iterdir() if path.is_dir())
    names = {*source.parts, (config.get("ecus") or {}).get(name_of(str(source)))}
    return [*options.own, next((ecu for ecu in ecus if ecu.name in names), ecus[-1])]


class Reading(NamedTuple):
    """1つの C のファイルを読んだ結果。"""

    found: set[Violation]
    problems: list[str]
    functions: int | None  # 読めなければ None
    facts: list[c_rules_files.Fact]
    allowed: set[tuple[str, str]]  # 使わない言葉の許可のうち、使ったもの


def read_source(source: Path, options: argparse.Namespace, config: dict[str, Any]) -> Reading:
    """ほかのファイルを見ずに決まるものを、全部見る。別のプロセスで動くので、結果は戻り値だけで渡す。"""
    own = own_folders(source, options, config)
    includes = [f"-I{path}" for path in own] + [f"-isystem{path}" for path in options.outside]
    tree, error = read_tree(source, includes)
    if error:
        return Reading(set(), [f"読めない：{name_of(str(source))}\n{error}"], None, [], set())
    others = [Path(folder).resolve() for folder in options.outside]
    checker = Checker([path.resolve() for path in [*own, source.parent]], others)
    banned = c_rules_banned.Banned(options.banned)
    facts: list[c_rules_files.Fact] = []
    problems = []
    checker.check(tree)
    checker.check_values(str(source), tree, facts)
    checker.check_banned(str(source), tree, banned)
    if error := checker.check_sizes(source, tree, includes):
        problems.append(f"構造体の大きさを確かめられない：{name_of(str(source))}\n{error}")
    count = checker.functions[str(source)]
    # 数え方が壊れて何も見ていないのを、「違反 0」と取り違えない
    if count == 0 and seems_to_have_function(source):
        problems.append(f"関数が1つも見つからない：{name_of(str(source))}")
    return Reading(checker.found, problems, count, facts, banned.used)


def read_sources(options: argparse.Namespace, config: dict[str, Any]) -> list[Reading]:
    """全部のファイルを読む。結果は、渡したファイルの順に並べる。"""
    read = partial(read_source, options=options, config=config)
    if options.jobs == 1 or len(options.files) < FEW_FILES:
        return [read(source) for source in options.files]
    with ProcessPoolExecutor(options.jobs) as pool:
        return list(pool.map(read, options.files))


def main(arguments: list[str]) -> int:
    options = read_options(arguments)
    config = yaml.safe_load(options.config.read_text(encoding="utf-8")) or {}

    problems = []
    found: set[Violation] = set()
    total = 0
    program = c_rules_files.Program()
    banned = c_rules_banned.Banned(options.banned)
    for source, reading in zip(options.files, read_sources(options, config), strict=True):
        problems += reading.problems
        found |= reading.found
        banned.used |= reading.allowed
        for fact in reading.facts:
            program.add(fact)
        if reading.functions is not None:
            total += reading.functions
            print(f"{name_of(str(source))}：関数 {reading.functions}個")
    found |= {named(violation) for violation in program.check()}
    problems += apply_config(found, config)
    problems += banned.unused(name_of(str(source)) for source in options.files)
    print("\n".join(problems))
    print(f"ファイル {len(options.files)}個、関数 {total}個、問題 {len(problems)}件")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
