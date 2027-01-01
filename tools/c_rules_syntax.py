"""C の書き方の決まりのうち、構文の木の1か所を見れば決まるもの。tools/c_rules.py が呼ぶ。"""

import re
from collections.abc import Callable, Iterator

from c_tree import Node, children, descendants

INIT = "宣言と初期化が同時"
PROTOTYPE = "プロトタイプ宣言がない"
POINTER = "ポインターの足し算"
BRACES = "波括弧がない"
LOOP = "while・do・goto を使っている"
DIVIDE = "割り算を使っている"
DECREMENT = "変数を減らしている（--・-=・x = x - …）"
ADDRESS = "ローカル変数のアドレスを渡している"
TABLE = "表に const がない"
SWITCH = "switch に default か break がない"
HEAP = "メモリーを動的に確保している"

HEAP_FUNCTIONS = {"malloc", "calloc", "realloc", "free", "aligned_alloc", "strdup", "strndup", "alloca"}
WRAPPERS = {"ParenExpr", "ImplicitCastExpr", "CStyleCastExpr"}


def type_of(node: Node) -> str:
    """typedef をほどいた型。"""
    kind = node.get("type", {})
    return str(kind.get("desugaredQualType", kind.get("qualType", "")))


def table_kind(node: Node) -> tuple[bool, bool]:
    """値を並べて作る表か、それが const か。"""
    written = str(node["type"]["qualType"])
    element = re.sub(r"(\[\d*\])+$", "", written)
    value = children(node)[-1]["kind"] if children(node) else ""
    # ポインターの表は、指す先ではなく、表そのものが書き換えられないこと
    is_const = re.search(r"\bconst\b", element.rsplit("*", 1)[-1]) is not None
    is_table = element != written or value == "InitListExpr"
    return is_table, is_const


def is_const_table(node: Node, in_function: bool) -> bool:
    """書き換えない表の定義か。表は、作る所で値を並べるしかないので、初期化してよい。"""
    return all(table_kind(node)) and (not in_function or node.get("storageClass") == "static")


def is_writable_table(node: Node, in_function: bool) -> bool:
    """値を並べて作ったのに、書き換えられる表か。0 で埋めるものと、関数を抜けると消えるものは、作業用。"""
    if in_function and node.get("storageClass") != "static":
        return False
    is_table, is_const = table_kind(node)
    has_value = any(
        part["kind"] == "StringLiteral" or (part["kind"] == "IntegerLiteral" and part["value"] != "0")
        for part in descendants(node)
    )
    return is_table and not is_const and has_value


def called_name(call: Node) -> str:
    """呼ばれる関数の名前。関数ポインターなら空。"""
    callee = children(call)[0]
    while callee["kind"] in WRAPPERS:
        callee = children(callee)[0]
    return str(callee.get("referencedDecl", {}).get("name", ""))


def last_statement(node: Node) -> Node:
    """case や波括弧の中の、最後の文。"""
    while node["kind"] in ("CaseStmt", "DefaultStmt", "CompoundStmt") and children(node):
        node = children(node)[-1]
    return node


def is_incomplete_switch(node: Node) -> bool:
    """default がないか、次の case へ落ちる所があるか。case 1: case 2: の並びは、1つの道とみなす。"""
    parts = children(children(node)[-1])
    labels = [i for i, part in enumerate(parts) if part["kind"] in ("CaseStmt", "DefaultStmt")]
    ends = [i - 1 for i in labels if i > 0] + [len(parts) - 1]
    falls = any(last_statement(parts[i])["kind"] != "BreakStmt" for i in ends) if parts else True
    return falls or not any(has_default(parts[i]) for i in labels)


def has_default(label: Node) -> bool:
    while label["kind"] == "CaseStmt":
        label = children(label)[-1]
    return label["kind"] == "DefaultStmt"


def is_pointer(node: Node) -> bool:
    return re.sub(r"\s*\b(const|volatile|restrict)\b\s*$", "", type_of(node)).endswith("*")


def bodies(node: Node) -> list[Node]:
    """波括弧が要る所。else if の if は、波括弧がなくてよい。"""
    parts = children(node)
    if node["kind"] == "IfStmt":
        inner = parts[-2:] if node.get("hasElse") else parts[-1:]
        return [part for i, part in enumerate(inner) if i == 0 or part["kind"] != "IfStmt"]
    if node["kind"] in ("ForStmt", "WhileStmt", "SwitchStmt"):
        return parts[-1:]
    return parts[:1] if node["kind"] == "DoStmt" else []


def is_hidden_while(node: Node) -> bool:
    """for (; 条件;) は、while の書きかえ。止まらない for (;;) は、条件がないので当たらない。"""
    if node["kind"] != "ForStmt":
        return False
    _, _, condition, step, _ = node["inner"]  # 書いていない所は、空の辞書
    return bool(condition) and not step


def is_local(node: Node, local: set[str]) -> bool:
    """関数を抜けると消える変数か、その一部か。"""
    kind, parts = node["kind"], children(node)
    if kind == "DeclRefExpr":
        return node["referencedDecl"]["id"] in local
    if kind == "MemberExpr" and node.get("isArrow"):
        return False  # ポインターの先
    if kind == "ImplicitCastExpr" and node.get("castKind") == "LValueToRValue":
        return False  # 変数の値（アドレスではない）
    if kind in ("MemberExpr", "ArraySubscriptExpr", *WRAPPERS):
        return is_local(parts[0], local)
    return kind == "CompoundLiteralExpr"


def gives_local_address(node: Node, local: set[str]) -> bool:
    """引数に書いた式が、ローカル変数のアドレスになるか。配列は、名前だけでアドレスになる。"""
    parts = children(node)
    if node["kind"] == "UnaryOperator" and node.get("opcode") == "&":
        return is_local(parts[0], local)
    if node.get("castKind") == "ArrayToPointerDecay":
        return is_local(parts[0], local)
    if node["kind"] == "ConditionalOperator":
        return any(gives_local_address(part, local) for part in parts[1:])
    return node["kind"] in WRAPPERS and gives_local_address(parts[0], local)


def takes_from_itself(node: Node) -> bool:
    """x = x - …。x と同じ名前の変数・欄から引いて、自分に入れる形。"""
    if node["kind"] != "BinaryOperator" or node.get("opcode") != "=":
        return False
    left, right = (inside(part) for part in children(node))
    return right.get("opcode") == "-" and shape(left) == shape(inside(children(right)[0]))


def inside(node: Node) -> Node:
    """かっこと型の変換を外した式。"""
    while node["kind"] in WRAPPERS and children(node):
        node = children(node)[0]
    return node


def shape(node: Node) -> tuple[str, ...]:
    """式の形。場所を除いて、使う変数・欄・数が同じなら、同じになる。"""
    parts = [part for part in descendants(node) if part["kind"] not in WRAPPERS]
    fields = ("kind", "referencedMemberDecl", "value")
    used = [str(part.get("referencedDecl", {}).get("id", "")) for part in parts]
    return (*used, *(str(part.get(field, "")) for part in parts for field in fields))


# 1か所を見て、破っている決まりを返す
def broken_rules(node: Node, local: set[str], in_function: bool) -> Iterator[str]:
    kind, opcode = node["kind"], node.get("opcode")
    checks: dict[str, Callable[[], bool]] = {
        INIT: lambda: kind == "VarDecl" and "init" in node and not is_const_table(node, in_function),
        POINTER: lambda: (
            (
                (kind == "BinaryOperator" and opcode in ("+", "-"))
                or (kind == "CompoundAssignOperator" and opcode in ("+=", "-="))
            )
            and is_pointer(node)
        ),
        BRACES: lambda: any(part["kind"] != "CompoundStmt" for part in bodies(node)),
        LOOP: lambda: (
            kind in ("WhileStmt", "DoStmt", "GotoStmt", "IndirectGotoStmt") or is_hidden_while(node)
        ),
        DIVIDE: lambda: opcode in ("/", "%", "/=", "%="),
        DECREMENT: lambda: opcode in ("--", "-=") or takes_from_itself(node),
        TABLE: lambda: kind == "VarDecl" and "init" in node and is_writable_table(node, in_function),
        SWITCH: lambda: kind == "SwitchStmt" and is_incomplete_switch(node),
        HEAP: lambda: kind == "CallExpr" and called_name(node) in HEAP_FUNCTIONS,
        ADDRESS: lambda: (
            kind == "CallExpr" and any(gives_local_address(part, local) for part in children(node)[1:])
        ),
    }
    yield from (rule for rule, is_broken in checks.items() if is_broken())


def local_variables(function: Node) -> set[str]:
    return {
        part["id"]
        for part in descendants(function)
        if part["kind"] == "ParmVarDecl"
        or (part["kind"] == "VarDecl" and part.get("storageClass") not in ("static", "extern"))
    }


def check(declaration: Node) -> Iterator[tuple[str, Node]]:
    """ファイルのいちばん外にある宣言1つの、破っている決まりと、その場所。"""
    is_function = declaration["kind"] == "FunctionDecl"
    has_body = is_function and any(part["kind"] == "CompoundStmt" for part in children(declaration))
    if has_body and "previousDecl" not in declaration and declaration["name"] != "main":
        yield PROTOTYPE, declaration["loc"]
    if has_body or declaration["kind"] == "VarDecl":
        local = local_variables(declaration) if is_function else set()
        for part in descendants(declaration):
            for rule in broken_rules(part, local, is_function):
                yield rule, part["loc"] if part["kind"] == "VarDecl" else part["range"]["begin"]
