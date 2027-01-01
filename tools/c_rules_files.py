"""C の書き方の決まりのうち、ファイルの全体や、ファイルどうしの関係を見るもの。tools/c_rules.py が呼ぶ。"""

import re
from collections import defaultdict
from collections.abc import Iterator
from pathlib import Path
from typing import NamedTuple

from c_rules_forms import DEFINE, bare_defines
from c_rules_layout import ORDER, check_code, out_of_order
from c_rules_syntax import table_kind
from c_tree import Node, Place, children, descendants, place

MAX_FUNCTION_LINES = 40
MAX_FILE_LINES = 500

STATIC_FUNCTION = "ほかで使わない関数に static がない"
STATIC_VARIABLE = "ほかで使わない変数に static がない"
IN_HEADER = "ヘッダーに実体がある"
GUARD = "ヘッダーに2重の取り込みの守りがない"
COMMENT = "/* */ でないコメント"
RECURSION = "自分を呼んでいる"
LONG_FUNCTION = "関数が長い"
LONG_FILE = "ファイルが長い"
CONFUSING = "大文字と小文字だけが違う名前がある"
CONCURRENT = "同時に動く処理の部品を使っている"

# コメントと文字列を、先に始まったほうから順に読む。文字列の中の // は、コメントではない
TOKEN = re.compile(r'/\*.*?\*/|//[^\n]*|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'', re.DOTALL)
# スレッド・アトミックの部品。使えるかが環境で変わる。コンパイラーだけの書き方（__thread・__atomic_〜）も同じ
PARALLEL = re.compile(
    r'#\s*include\s*[<"](?:threads|stdatomic|pthread|semaphore)\.h[>"]'
    r"|\b(?:_Atomic|_Thread_local|thread_local|__thread|__(?:atomic|sync)_\w+)\b"
)
HEADER_GUARD = re.compile(r"\s*#ifndef (\w+)\s*\n#define \1\s*\n.*#endif\s*", re.DOTALL)

# リンカーの --wrap は、F を呼ぶ所を __wrap_F につなぐ。C の中では、だれも __wrap_F を呼ばない。
# __real_F と呼ぶと、元の F につながる
WRAP = re.compile(r"^__(?:wrap|real)_")

# libFuzzer が呼ぶ入口。main と同じで、C の中ではだれも呼ばず、引数と戻り値の形も決まっている
FUZZER_ENTRIES = {"LLVMFuzzerInitialize", "LLVMFuzzerTestOneInput"}

# 名前を付ける宣言（変数・引数・関数・型・構造体の欄）
NAMED_KINDS = {"VarDecl", "ParmVarDecl", "FunctionDecl", "TypedefDecl", "RecordDecl", "EnumDecl", "FieldDecl"}

Found = tuple[str, int, str, str]  # ファイル、行、名前、決まり


def hide(text: str, token: re.Match[str]) -> str:
    """文字列の中身を消す。#include の行の名前だけは残す。"""
    line = text[text.rfind("\n", 0, token.start()) + 1 : token.start()]
    return token[0] if line.strip().replace(" ", "") == "#include" else '""'


def check_text(file: str, declarations: list[Node]) -> Iterator[Found]:
    """1つのファイルの文字と、宣言の並びで決まるもの。"""
    text = Path(file).read_text(encoding="utf-8")
    for token in TOKEN.finditer(text):
        if token[0].startswith("//"):
            yield file, text.count("\n", 0, token.start()) + 1, "", COMMENT
    if len(text.splitlines()) > MAX_FILE_LINES:
        yield file, 1, "", LONG_FILE
    code = TOKEN.sub(lambda m: m[0] if m[0].startswith('"') else "", text)
    # 行の番号が変わらないように、コメントの中の改行は残す
    lines = TOKEN.sub(lambda m: "\n" * m[0].count("\n") if m[0].startswith("/") else m[0], text)
    for line in bare_defines(lines):
        yield file, line, "", DEFINE
    yield from ((file, line, "", rule) for line, rule in check_code(lines))
    yield from ((file, line, "", ORDER) for line in out_of_order(lines, declarations))
    # 取り込む名前の "…" は残し、ほかの文字列の中は見ない
    bare = TOKEN.sub(lambda m: "\n" * m[0].count("\n") if m[0][0] == "/" else hide(text, m), text)
    for found in PARALLEL.finditer(bare):
        yield file, bare.count("\n", 0, found.start()) + 1, "", CONCURRENT
    if file.endswith(".h") and not HEADER_GUARD.fullmatch(code):
        yield file, 1, "", GUARD


def confusing_names(declarations: list[Node]) -> Iterator[Found]:
    """1つのファイルの中の、大文字と小文字だけが違う名前。外の部品が決めた名前は、宣言がここにないので入らない。"""
    made: dict[tuple[str, str], dict[str, int]] = defaultdict(dict)  # （ファイル、小文字の名前）→ 名前 → 行
    for part in (part for node in declarations for part in descendants(node)):
        if part["kind"] in NAMED_KINDS and "name" in part:
            at = place(part["loc"])
            made[at.file, part["name"].lower()].setdefault(part["name"], at.line)
    for (file, _), lines in made.items():
        if len(lines) > 1:
            name = min(lines)  # 大文字で始まるほうを知らせる
            yield file, lines[name], name, CONFUSING


def has_body(node: Node) -> bool:
    return node["kind"] == "FunctionDecl" and any(x["kind"] == "CompoundStmt" for x in children(node))


def check_declaration(node: Node) -> Iterator[tuple[str, Place]]:
    """いちばん外にある宣言1つで決まるもの。"""
    at = place(node["loc"])
    if has_body(node):
        begin, end = place(node["range"]["begin"]), place(node["range"]["end"])
        if begin.file != end.file:
            begin = at  # bool で始まる関数。bool はシステムのマクロなので、始まりがシステムのヘッダーになる
        lines = end.line - begin.line + 1
        if lines > MAX_FUNCTION_LINES:
            yield LONG_FUNCTION, at
    # ヘッダーに置ける変数は、extern const の宣言だけ（表と構造体）。値は .c に書く
    is_variable = node["kind"] == "VarDecl"
    is_shared_constant = is_variable and node.get("storageClass") == "extern" and table_kind(node)[1]
    if at.file.endswith(".h") and (has_body(node) or (is_variable and not is_shared_constant)):
        yield IN_HEADER, at


def is_test(source: str) -> bool:
    return Path(source).parts[0] == "tests"


class Fact(NamedTuple):
    """いちばん外にある宣言1つから、ファイルどうしの関係を見るのに要る分だけを抜き出したもの。

    ファイルは別々のプロセスで読む。構文の木は大きいので、受け渡すのはこれだけにする。
    """

    source: str
    name: str
    at: Place
    is_static_function: bool
    rule: str  # static を付けるはずのものなら、付いていないときの決まり。違えば空
    has_body: bool
    names: list[tuple[str, str]]  # 中で使った名前と、その種類


def read_fact(source: str, node: Node, promised: set[str]) -> Fact:
    """promised は、外のヘッダーが宣言した関数（static にできない）。"""
    is_static = node.get("storageClass") == "static"
    name = node.get("name", "")
    rule = ""
    if node["kind"] == "VarDecl" and node.get("storageClass") is None:
        rule = STATIC_VARIABLE
    elif has_body(node) and not is_static and name not in {"main", *promised}:
        rule = STATIC_FUNCTION
    names = [part["referencedDecl"] for part in descendants(node) if part["kind"] == "DeclRefExpr"]
    return Fact(
        source=source,
        name=name,
        at=place(node["loc"]),
        is_static_function=node["kind"] == "FunctionDecl" and is_static,
        rule=rule,
        has_body=has_body(node),
        names=[(used["name"], used["kind"]) for used in names],
    )


class Program:
    """全部の C ファイルの、関数と変数の、作る所と使う所。"""

    def __init__(self) -> None:
        self.made: dict[tuple[str, str], tuple[Place, str]] = {}  # （ファイル、名前）→ 場所、決まり
        self.used: dict[str, set[str]] = defaultdict(set)  # 名前 → 使うファイル
        self.calls: dict[str, set[tuple[str, str]]] = defaultdict(set)  # 関数 → 呼ぶ（ファイル、名前）
        self.tests: dict[str, list[str]] = defaultdict(list)  # 名前 → 本体を書いたテストの C
        self.places: dict[str, Place] = {}

    def add(self, fact: Fact) -> None:
        """宣言1つを足す。同じ名前のどれを指すかは、足した順で決まるので、ファイルの順のとおりに呼ぶ。"""
        source, name = fact.source, fact.name
        if fact.is_static_function:
            self.places.setdefault(f"{source}:{name}", fact.at)
        if fact.rule:
            self.made[source, name] = (fact.at, fact.rule)
        for used, _ in fact.names:
            self.used[used].add(source)
        if fact.has_body:
            if is_test(source):
                self.places[f"{source}:{name}"] = fact.at
                self.tests[name].append(source)
            caller = self.identify(source, name)
            self.places[caller] = fact.at
            self.calls[caller] |= {(source, used) for used, kind in fact.names if kind == "FunctionDecl"}

    def identify(self, source: str, name: str) -> str:
        """static とテストの C の名前は、ファイルごとに別のものとして扱う。

        テストの代役は、製品の関数と同じ名前なので、混ぜると、呼んでいない関数を呼んだことになる。
        """
        others = self.tests.get(name, []) if is_test(source) else []
        found = [f"{file}:{name}" for file in [source, *others] if f"{file}:{name}" in self.places]
        return found[0] if found else name

    def called_by(self, caller: str) -> set[str]:
        return {self.identify(source, name) for source, name in self.calls.get(caller, set())}

    def reaches_itself(self, start: str) -> bool:
        seen: set[str] = set()
        waiting = self.called_by(start)
        while waiting - seen:
            name = (waiting - seen).pop()
            seen.add(name)
            waiting |= self.called_by(name)
        return start in seen

    def check(self) -> Iterator[Found]:
        for (source, name), (at, rule) in self.made.items():
            users = self.used[WRAP.sub("", name)] - {source}
            if not is_test(source):
                # 製品の関数は、テストだけが使っても static の付け忘れとみなす。
                # テストの中の、同じ名前の別物も数えない
                users = {user for user in users if not is_test(user)}
            if not users:
                yield at.file, at.line, name, rule
        for name in list(self.calls):
            if self.reaches_itself(name):
                at = self.places[name]
                yield at.file, at.line, name.rsplit(":", 1)[-1], RECURSION
