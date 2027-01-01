"""C の書き方の決まりのうち、置き場所・順番・値を見るもの（決まり43〜48）。tools/c_rules.py が呼ぶ。"""

import re
from collections import defaultdict
from collections.abc import Iterator
from functools import cache
from pathlib import Path

from c_rules_forms import COMPARISONS, DEFINE_LINE, condition_of, written_at
from c_rules_syntax import WRAPPERS, called_name
from c_tree import Node, children, descendants, place

COMPARE = "条件でない所に比較か論理の式を書いている"
BOOL = "bool を使っている"
DECLARE_FIRST = "変数の宣言が関数の先頭にない"
ORDER = "ファイルの中の順番が違う"
RESET = "static のローカル変数を、終わりで 0 に戻していない"
CONSTANT_ONLY = "define の値が1つの定数でない"

BOOL_NAME = re.compile(r"\b(?:bool|_Bool|true|false|atomic_bool|stdbool\.h)\b")
NUMBER = r"-?(?:0[xX][0-9a-fA-F]+|\d+(?:\.\d+)?)[uUlLfF]*"
TEXT = r'"(?:\\.|[^"\\])*"' + r"|'(?:\\.|[^'\\])+'"
ONE_CONSTANT = re.compile(rf"\(\s*(?:\(\s*\w+(?:\s+\w+)*\s*\)\s*)?(?:{NUMBER}|{TEXT})\s*\)")
INCLUDE_LINE = re.compile(r"^[ \t]*#[ \t]*include\b", re.MULTILINE)
GUARD_LINE = re.compile(r"^#ifndef (\w+)\s*\n#define \1[ \t]*$", re.MULTILINE)

LITERALS = {"CharacterLiteral", "FloatingLiteral", "StringLiteral"}

# 0 で埋める関数。鍵には、コンパイラーが省かないこちらを使う
WIPERS = {"Crypto_Wipe", "SecPdu_Wipe", "explicit_bzero"}
BYTE_TYPES = {"uint8_t", "int8_t", "char", "unsigned char", "signed char"}

# 並べる順番
INCLUDE, DEFINE, TYPE, PROTOTYPE, VARIABLE, FUNCTION = range(6)


def bare(node: Node) -> Node:
    """かっこと型の変換をほどいた式。"""
    while node["kind"] in WRAPPERS | {"ConstantExpr"}:
        node = children(node)[0]
    return node


def is_written(node: Node) -> bool:
    """このソースに書いた式か。外のマクロの中身（Unity の比較など）なら False。マクロの引数は、書いた式。"""
    begin, end = node["range"]["begin"], node["range"]["end"]
    uses = [location.get("expansionLoc", location) for location in (begin, end)]
    is_macro = "expansionLoc" in begin and uses[0].get("offset") == uses[1].get("offset")
    return not is_macro or any(use.get("isMacroArgExpansion") for use in uses)


def is_logic(node: Node) -> bool:
    opcode = node.get("opcode")
    if node["kind"] == "BinaryOperator":
        return opcode in COMPARISONS | {"&&", "||"}
    return node["kind"] == "UnaryOperator" and opcode == "!"


def logic_in_statements(node: Node) -> Iterator[Node]:
    """if と for の条件でない所の、いちばん外の比較と論理の式。_Static_assert は、ビルドのときの確かめ。"""
    if node["kind"] == "StaticAssertDecl":
        return
    if is_logic(node) and is_written(node):
        yield node
        return
    # マクロの中の if の条件は、書いた人には引数なので、飛ばさない
    condition = condition_of(node)
    if condition is not None and not is_written(node):
        condition = None
    for part in children(node):
        if part is not condition:
            yield from logic_in_statements(part)


def body_of(function: Node) -> Node | None:
    if function["kind"] != "FunctionDecl":
        return None
    return next((part for part in children(function) if part["kind"] == "CompoundStmt"), None)


def is_declaration(statement: Node) -> bool:
    return statement["kind"] == "DeclStmt" and any(
        part["kind"] != "StaticAssertDecl" for part in children(statement)
    )


def late_declarations(body: Node) -> Iterator[Node]:
    """関数の先頭にまとまっていない宣言。"""
    statements = children(body)
    first = next((i for i, part in enumerate(statements) if part["kind"] != "DeclStmt"), len(statements))
    for statement in statements[first:]:
        yield from (part for part in descendants(statement) if is_declaration(part))


def initial_values(node: Node) -> Iterator[Node]:
    """初めの値の中のすべて。書いた数より長い配列の値は、clang が array_filler に入れる。"""
    yield node
    for part in [*children(node), *node.get("array_filler", [])]:
        yield from initial_values(part)


def zero_constants(declarations: list[Node]) -> set[str]:
    """中身が全部 0 の、const の変数の id。構造体を 0 に戻す代入に使う。"""
    found = set()
    for node in (part for top in declarations for part in descendants(top)):
        if node["kind"] == "VarDecl" and "init" in node and "const" in str(node["type"]["qualType"]).split():
            parts = [*initial_values(children(node)[-1])]
            numbers = [part["value"] for part in parts if part["kind"] == "IntegerLiteral"]
            others = LITERALS | {"DeclRefExpr", "UnaryOperator"}
            if set(numbers) == {"0"} and not any(part["kind"] in others for part in parts):
                found.add(node["id"])
    return found


def is_zero(node: Node, zeros: set[str]) -> bool:
    """0（文字の 0 も含む）か、中身が全部 0 の const の変数か。"""
    value = bare(node)
    if value["kind"] == "DeclRefExpr":
        return value["referencedDecl"]["id"] in zeros
    return value["kind"] in ("IntegerLiteral", "CharacterLiteral") and str(value["value"]) == "0"


def assigned(statement: Node, zeros: set[str]) -> Node | None:
    """x = 0; の x。"""
    if statement["kind"] != "BinaryOperator" or statement["opcode"] != "=":
        return None
    left, right = children(statement)
    return left if is_zero(right, zeros) else None


def whole_array(array: Node, length: Node) -> str:
    """length が、配列の全部の長さなら、その配列の id。"""
    array, length = bare(array), bare(length)
    size = re.fullmatch(r"[^\[]*\[(\d+)\]", str(array["type"]["qualType"]))
    is_whole = size is not None and length.get("value") == size[1]
    return str(array["referencedDecl"]["id"]) if is_whole and array["kind"] == "DeclRefExpr" else ""


def variable_id(node: Node) -> str:
    """変数そのものなら、その id。"""
    name = bare(node)
    return str(name["referencedDecl"]["id"]) if name["kind"] == "DeclRefExpr" else ""


def cleared_by_call(statement: Node) -> str:
    """0 で埋める関数に、配列の全部を渡していれば、その配列の id。

    関数が受け取るのはバイトの数なので、要素の数と同じになる、1バイトの型の配列だけを認める。
    """
    if statement["kind"] != "CallExpr" or called_name(statement) not in WIPERS:
        return ""
    _, array, length = children(statement)
    element = str(bare(array)["type"]["qualType"]).split("[")[0].strip()
    return whole_array(array, length) if element in BYTE_TYPES else ""


def cleared_by_loop(statement: Node, zeros: set[str]) -> str:
    """for で、配列の全部の要素を0 に戻していれば、その配列の id。"""
    if statement["kind"] != "ForStmt" or not all(statement["inner"][i] for i in (0, 2, 3)):
        return ""
    first, _, condition, step, inside = statement["inner"]
    statements = children(inside) if inside["kind"] == "CompoundStmt" else []
    element = assigned(statements[0], zeros) if len(statements) == 1 else None
    start = assigned(first, zeros)
    if element is None or element["kind"] != "ArraySubscriptExpr" or start is None:
        return ""
    if condition.get("opcode") != "<" or step.get("opcode") != "++":
        return ""
    array, at = children(element)
    left, length = children(condition)
    # 始め・条件・進み・番号が、どれも同じ変数でなければ、全部の要素を通らない
    counters = {variable_id(part) for part in (start, left, children(step)[0], at)}
    return whole_array(array, length) if len(counters) == 1 and "" not in counters else ""


def cleared(statement: Node, zeros: set[str]) -> str:
    """0 に戻す文なら、戻す変数の id。"""
    target = assigned(statement, zeros)
    if target is not None and target["kind"] == "DeclRefExpr":
        return str(target["referencedDecl"]["id"])
    return cleared_by_loop(statement, zeros) or cleared_by_call(statement)


def left_values(body: Node, zeros: set[str]) -> Iterator[Node]:
    """関数の終わりで、0 に戻していない static の変数。終わりに並んだ「戻す文」だけを数える。"""
    statements = children(body)
    if statements and statements[-1]["kind"] == "ReturnStmt":
        statements = statements[:-1]
    done = set()
    for statement in reversed(statements):
        if not (name := cleared(statement, zeros)):
            break
        done.add(name)
    for part in descendants(body):
        if part["kind"] == "VarDecl" and part.get("storageClass") == "static" and part["id"] not in done:
            element = re.sub(r"(\[\d*\])+$", "", str(part["type"]["qualType"]))
            if "const" not in element.rsplit("*", 1)[-1].split():
                yield part


def check(declaration: Node, zeros: set[str]) -> Iterator[tuple[str, Node]]:
    """いちばん外にある宣言1つの、破っている決まりと、その場所。"""
    for part in logic_in_statements(declaration):
        yield COMPARE, written_at(part)
    if body := body_of(declaration):
        yield from ((DECLARE_FIRST, part["range"]["begin"]) for part in late_declarations(body))
        yield from ((RESET, part["loc"]) for part in left_values(body, zeros))


def check_code(code: str) -> Iterator[tuple[int, str]]:
    """文字だけで決まるものの、行と決まり。code は、コメントを消した文字（行の数は変えない）。"""
    without_text = re.sub(TEXT, '""', code)
    for found in BOOL_NAME.finditer(without_text):
        yield without_text.count("\n", 0, found.start()) + 1, BOOL
    for found in DEFINE_LINE.finditer(code):
        value = found[2].replace("\\\n", " ").strip()
        has_parameters = code[found.end(1) : found.end(1) + 1] == "("
        if has_parameters or (value and not ONE_CONSTANT.fullmatch(value)):
            yield code.count("\n", 0, found.start(1)) + 1, CONSTANT_ONLY


def order_of(node: Node) -> int | None:
    if node["kind"] in ("TypedefDecl", "RecordDecl", "EnumDecl"):
        return TYPE
    if node["kind"] == "FunctionDecl":
        return PROTOTYPE if body_of(node) is None else FUNCTION
    return VARIABLE if node["kind"] == "VarDecl" else None


def out_of_order(code: str, declarations: list[Node]) -> Iterator[int]:
    """順番の違う所の行。code は、コメントを消した、1つのファイルの文字。declarations は、その中の宣言。"""
    guard = GUARD_LINE.search(code)
    items = [(code.count("\n", 0, found.start()) + 1, INCLUDE) for found in INCLUDE_LINE.finditer(code)]
    items += [
        (code.count("\n", 0, found.start(1)) + 1, DEFINE)
        for found in DEFINE_LINE.finditer(code)
        if guard is None or not guard.start() <= found.start() < guard.end()
    ]
    for node in declarations:
        if (order := order_of(node)) is not None and not node.get("isImplicit"):
            items.append((place(node["loc"]).line, order))
    latest = INCLUDE
    for line, order in sorted(items):
        if order < latest:
            yield line
        latest = max(latest, order)


@cache
def whole_path(file: str) -> Path:
    return Path(file).resolve()


def by_file(declarations: list[Node]) -> dict[Path, list[Node]]:
    """宣言を、書いてあるファイルごとに分ける。"""
    found: dict[Path, list[Node]] = defaultdict(list)
    for node in declarations:
        found[whole_path(place(node["loc"]).file)].append(node)
    return found
