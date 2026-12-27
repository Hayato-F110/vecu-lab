"""C の書き方の決まりのうち、値がどう使われるかを見るもの。tools/c_rules.py が呼ぶ。"""

import re
from collections.abc import Iterator
from itertools import pairwise

from c_rules_syntax import WRAPPERS, called_name, type_of
from c_tree import Node, children, descendants

EQUAL = "上限を == で見ている"
READ_ONLY = "読むだけの引数がポインター"
NULL = "引数の NULL を確かめていない"
SIGNED = "符号のある整数を使っている"
OVERFLOW = "足す前に上限を確かめていない"

COMPARE = {"<", "<=", ">", ">="}
SIGNED_TYPE = re.compile(r"(signed char|short|int|long|long long|__int128)")


def bare(node: Node) -> Node:
    """かっこと型の変換を外した式。"""
    while node["kind"] in WRAPPERS | {"ConstantExpr"} and children(node):
        node = children(node)[0]
    return node


def target(node: Node) -> str:
    """式が指す変数か、構造体の欄。どちらでもなければ空。"""
    node = bare(node)
    if node["kind"] == "MemberExpr":
        return str(node.get("referencedMemberDecl", ""))
    return str(node["referencedDecl"]["id"]) if node["kind"] == "DeclRefExpr" else ""


def targets(node: Node) -> set[str]:
    return {name for part in descendants(node) if (name := target(part))}


def is_increment(node: Node) -> bool:
    return node.get("opcode") == "++" or (
        node["kind"] == "CompoundAssignOperator" and node.get("opcode") == "+="
    )


def is_limit(node: Node) -> bool:
    """0 でない、決まった数か。"""
    numbers = [part for part in descendants(node) if part["kind"] == "IntegerLiteral"]
    return any(number["value"] != "0" for number in numbers) and not targets(node)


def limits_by_equal(function: Node) -> Iterator[Node]:
    counted = {target(children(part)[0]) for part in descendants(function) if is_increment(part)} - {""}
    for part in descendants(function):
        if part.get("opcode") == "==":
            left, right = children(part)
            if (target(left) in counted and is_limit(right)) or (target(right) in counted and is_limit(left)):
                yield part


def pointer_parameters(function: Node) -> list[Node]:
    return [part for part in children(function) if part["kind"] == "ParmVarDecl" and "*" in type_of(part)]


def uses(node: Node, variable: str, outer: tuple[Node, ...] = ()) -> Iterator[tuple[Node, ...]]:
    """変数を使う所ごとに、それを囲む式と文を、内側から順に出す。"""
    if node["kind"] == "DeclRefExpr" and node["referencedDecl"]["id"] == variable:
        yield outer
    for child in children(node):
        yield from uses(child, variable, (node, *outer))


def is_null(node: Node) -> bool:
    return any(part.get("castKind") == "NullToPointer" for part in descendants(node))


def is_null_check(outer: tuple[Node, ...]) -> bool:
    for node in outer:
        if node.get("castKind") == "PointerToBoolean" or node.get("opcode") == "!":
            return True
        if node["kind"] not in WRAPPERS:
            return node.get("opcode") in ("==", "!=") and any(is_null(part) for part in children(node))
    return False


def reads_one_value(outer: tuple[Node, ...]) -> bool:
    """*p か p->x で、値を読むだけか。p[1] は配列。"""
    around = [node for node in outer if node["kind"] != "ParenExpr"]
    if around and around[0].get("castKind") == "LValueToRValue":
        around = around[1:]
    if not around or not (around[0].get("opcode") == "*" or around[0]["kind"] == "MemberExpr"):
        return False
    while around and (around[0].get("opcode") == "*" or around[0]["kind"] == "MemberExpr"):
        around = around[1:]
    return bool(around) and around[0].get("castKind") == "LValueToRValue"


def is_discarded(outer: tuple[Node, ...]) -> bool:
    """(void)p で、使わないことを示しているだけか。"""
    return any(node.get("castKind") == "ToVoid" for node in outer[:2])


def broken_pointers(function: Node) -> Iterator[tuple[str, Node]]:
    for parameter in pointer_parameters(function):
        places = [o for o in uses(function, parameter["id"]) if not is_discarded(o)]
        rest = [outer for outer in places if not is_null_check(outer)]
        if places and len(rest) == len(places):
            yield NULL, parameter
        if rest and all(reads_one_value(outer) for outer in rest):
            yield READ_ONLY, parameter


def is_signed(node: Node) -> bool:
    kind = re.sub(r"\b(const|volatile|restrict|static)\b|\[\d*\]|\*", "", type_of(node))
    if node["kind"] == "FunctionDecl":
        kind = kind.split("(", 1)[0]
    return SIGNED_TYPE.fullmatch(kind.strip()) is not None


def given_to_outside(tree: Node, outside: set[str]) -> set[str]:
    """外の関数に渡す・外の関数から受ける変数。型は、外の関数が決めている。"""
    names: set[str] = set()
    for part in descendants(tree):
        calls_outside = part["kind"] == "CallExpr" and called_name(part) in outside
        if calls_outside:
            for argument in children(part)[1:]:
                names |= targets(argument)
        elif part.get("opcode") == "=" and part["kind"] == "BinaryOperator":
            left, right = children(part)
            if any(x["kind"] == "CallExpr" and called_name(x) in outside for x in descendants(right)):
                names.add(target(left))
    return names | same_parameters(tree, names)


def same_parameters(tree: Node, names: set[str]) -> set[str]:
    """宣言と実体に、同じ引数を別々に書く。片方が names にあれば、もう片方も同じに扱う。"""
    groups: dict[tuple[str, int], set[str]] = {}
    for function in (node for node in children(tree) if node["kind"] == "FunctionDecl"):
        parameters = [part for part in children(function) if part["kind"] == "ParmVarDecl"]
        for index, parameter in enumerate(parameters):
            groups.setdefault((function["name"], index), set()).add(parameter["id"])
    return {name for group in groups.values() if group & names for name in group}


def returned_variables(function: Node) -> set[str]:
    """return に書いた変数。"""
    return {
        name["referencedDecl"]["id"]
        for part in descendants(function)
        if part["kind"] == "ReturnStmt"
        for name in descendants(part)
        if name["kind"] == "DeclRefExpr"
    }


def signed_declarations(declaration: Node, allowed: set[str], given: set[str]) -> Iterator[Node]:
    # 戻り値と引数の型を、main は C の標準が、given の関数は外の部品が決めている。
    # 戻り値は、いったん変数に入れる（決まり41）
    is_fixed = declaration["kind"] == "FunctionDecl" and declaration["name"] in {"main", *given}
    returned = returned_variables(declaration) if is_fixed else set()
    for part in descendants(declaration):
        named = part["kind"] in ("VarDecl", "ParmVarDecl", "FieldDecl", "FunctionDecl")
        fixed = is_fixed and (part["kind"] in ("ParmVarDecl", "FunctionDecl") or part["id"] in returned)
        if named and not fixed and part["id"] not in allowed and is_signed(part):
            yield part


def known_order(condition: Node, holds: bool) -> Iterator[tuple[Node, Node]]:
    """条件が成り立つ（holds）か、成り立たないと分かったときに、必ず言える大小。（小さいほう、大きいほう）。

    a && b が成り立てば両方が成り立ち、a || b が成り立たなければ両方が成り立たない。
    その逆は、片方だけのことがあるので、何も言えない。
    """
    condition = bare(condition)
    operator = condition.get("opcode")
    if operator in COMPARE:
        left, right = children(condition)
        yield (left, right) if (operator in ("<", "<=")) == holds else (right, left)
    elif operator == ("&&" if holds else "||"):
        for part in children(condition):
            yield from known_order(part, holds)
    elif operator == "!":
        yield from known_order(children(condition)[0], not holds)


def has_limit(node: Node, outer: tuple[Node, ...]) -> bool:
    """足す変数が、囲んでいる if か for の条件で、上から押さえられているか。"""
    name = target(children(node)[0])
    orders: list[tuple[Node, Node]] = []
    for inner, statement in pairwise((node, *outer)):
        parts = children(statement)
        if statement["kind"] == "IfStmt" and inner is not parts[0]:
            orders += known_order(parts[0], holds=inner is parts[1])
        elif statement["kind"] == "ForStmt":
            orders += [order for part in parts[:-1] for order in known_order(part, holds=True)]
    return any(name in targets(small) - targets(large) for small, large in orders)


def unlimited_increments(node: Node, outer: tuple[Node, ...] = ()) -> Iterator[Node]:
    if is_increment(node) and not has_limit(node, outer):
        yield node
    for child in children(node):
        yield from unlimited_increments(child, (node, *outer))


def check(declaration: Node, allowed: set[str], given: set[str]) -> Iterator[tuple[str, Node]]:
    """いちばん外にある宣言1つの、破っている決まりと、その場所。

    allowed は given_to_outside の結果。given は、形を外の部品が決めている関数。
    """
    for part in signed_declarations(declaration, allowed, given):
        yield SIGNED, part["loc"]
    if any(part["kind"] == "CompoundStmt" for part in children(declaration)):
        for rule, parameter in broken_pointers(declaration):
            yield rule, parameter["loc"]
        for part in limits_by_equal(declaration):
            yield EQUAL, part["range"]["begin"]
        for part in unlimited_increments(declaration):
            yield OVERFLOW, part["range"]["begin"]
