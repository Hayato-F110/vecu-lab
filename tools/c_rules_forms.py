"""C の書き方の決まりのうち、式と型の書き方の形を見るもの（決まり34〜41）。tools/c_rules.py が呼ぶ。"""

import re
from collections.abc import Iterator

from c_rules_syntax import WRAPPERS, called_name
from c_tree import Node, children, descendants

DEFINE = "define の値にかっこがない"
TERNARY = "三項演算子を使っている"
PADDING = "構造体の大きさが4の倍数でない"
VOID_POINTER = "void * を使っている"
CONDITION = "条件が1つの比較でない"
ARGUMENT = "引数に式を書いている"
CALL_IN_EXPRESSION = "式の中で関数を呼んでいる"
RETURN_VALUE = "return に式を書いている"

COMPARISONS = {"==", "!=", "<", "<=", ">", ">="}
LITERALS = {"IntegerLiteral", "CharacterLiteral", "FloatingLiteral", "StringLiteral"}
NAMED = {"VarDecl", "ParmVarDecl", "FieldDecl", "TypedefDecl", "FunctionDecl"}
DEFINE_LINE = re.compile(r"^[ \t]*#[ \t]*define[ \t]+(\w+)(?:\([^)\n]*\))?((?:\\\n|[^\n])*)", re.MULTILINE)
PROBE_ERROR = re.compile(r"PADDING:([^\"\n]+?)\"?$", re.MULTILINE)
VOID = re.compile(r"\bvoid(?: const| volatile)*\s*\*")


def is_named_constant(node: Node) -> bool:
    """式の全体が、1つのマクロの名前か。マクロの引数に書いた式は、書いた人の式なので当たらない。"""
    ends = [node["range"][side].get("expansionLoc", {}) for side in ("begin", "end")]
    if not all(ends) or ends[0].get("offset") != ends[1].get("offset"):
        return False
    begins = (part.get("range", {}).get("begin", {}) for part in descendants(node))
    is_written = any(begin.get("expansionLoc", {}).get("isMacroArgExpansion") for begin in begins)
    return not is_written and not has_call(node)


def is_call(node: Node) -> bool:
    """関数の呼び出しか。atomic_load などは、clang が別の種類にする。errno は変数として書くので、数えない。"""
    if node["kind"] == "CallExpr":
        return called_name(node) != "__errno_location"
    return node["kind"] == "AtomicExpr"


def has_call(node: Node) -> bool:
    return any(is_call(part) for part in descendants(node))


def is_value(node: Node, literal: bool = True) -> bool:
    """変数・構造体の欄・配列の要素・それらのアドレス・名前付きの定数か。literal なら、数や文字列もよい。"""
    if is_named_constant(node):
        return True
    kind, parts = node["kind"], children(node)
    if kind in WRAPPERS | {"ConstantExpr", "MemberExpr"}:
        return is_value(parts[0], literal)
    if kind == "ArraySubscriptExpr":
        return is_value(parts[0]) and is_value(parts[1])
    if kind == "UnaryOperator":
        return node["opcode"] in ("&", "*") and is_value(parts[0], literal)
    if kind == "CompoundLiteralExpr" and is_made_by_type(node):
        return is_value(children(parts[0])[0], literal)
    return kind == "DeclRefExpr" or (literal and kind in LITERALS)


def is_made_by_type(literal: Node) -> bool:
    """書いた人の (型){値} でなく、bind などの引数の型（GNU の共用体）が、包んだだけのものか。"""
    begins = [part["range"]["begin"] for part in (literal, children(literal)[0])]
    return begins[0].get("offset") == begins[1].get("offset")


def is_comparison(node: Node) -> bool:
    while node["kind"] in WRAPPERS:
        node = children(node)[0]
    return node.get("opcode") in COMPARISONS and all(is_value(part) for part in children(node))


def condition_of(node: Node) -> Node | None:
    if node["kind"] == "IfStmt":
        return children(node)[0]
    # 書いていない所は、空の辞書。for (;;) は、わざと止まらないくり返し
    return (node["inner"][2] or None) if node["kind"] == "ForStmt" else None


def is_expression(node: Node) -> bool:
    """計算か比較か。代入だけなら、関数の結果を受けてよい。"""
    if node["kind"] == "UnaryOperator":
        return node["opcode"] in ("!", "-", "+", "~")
    if node["kind"] == "BinaryOperator":
        return node["opcode"] not in ("=", ",")
    return node["kind"] == "CompoundAssignOperator"


def calls_in(node: Node) -> Iterator[Node]:
    for part in descendants(node):
        if is_call(part):
            yield part


def names_given_to_outside(tree: Node, outside: set[str]) -> set[str]:
    """外の関数に渡す関数。引数と戻り値の型は、外の部品が決めている。"""
    return outside | {
        part["referencedDecl"]["name"]
        for call in calls_in(tree)
        if call["kind"] == "CallExpr" and called_name(call) in outside
        for argument in children(call)[1:]
        for part in descendants(argument)
        if part["kind"] == "DeclRefExpr" and part["referencedDecl"]["kind"] == "FunctionDecl"
    }


def void_pointers(declaration: Node, allowed: set[str], given: set[str]) -> Iterator[Node]:
    """自分で void * と書いた所。allowed は外の関数とやり取りする変数、given は外の関数に渡す関数。"""
    is_given = declaration.get("name") in given
    for part in descendants(declaration):
        written = str(part.get("type", {}).get("qualType", ""))
        if part["kind"] == "FunctionDecl":
            written = written.split("(", 1)[0]
        elif part["kind"] == "CStyleCastExpr" and is_named_constant(part):
            continue  # NULL
        elif part["kind"] not in NAMED | {"CStyleCastExpr"}:
            continue
        if VOID.search(written) and not is_given and part["id"] not in allowed:
            yield part


def broken_forms(node: Node) -> Iterator[tuple[str, Node]]:
    """式か文1つの、破っている決まりと、その式。"""
    condition = condition_of(node)
    if condition is not None and not is_comparison(condition):
        yield CONDITION, node
    if node["kind"] in ("ConditionalOperator", "BinaryConditionalOperator"):
        yield TERNARY, node
    if is_call(node):
        # AtomicExpr は、呼ばれる関数を持たず、引数だけを持つ
        given = children(node)[node["kind"] == "CallExpr" :]
        # 引数が関数の呼び出しなら、外側の場所で知らせる（atomic_load は、場所が外のヘッダーになる）
        yield from ((ARGUMENT, node if is_call(part) else part) for part in given if not is_value(part))
    if node["kind"] == "ReturnStmt" and not all(is_value(part, literal=False) for part in children(node)):
        yield RETURN_VALUE, node
    if is_expression(node):
        yield from ((CALL_IN_EXPRESSION, node) for _ in calls_in(node))


def written_at(node: Node) -> Node:
    """式を書いた場所。外のマクロで始まる式（atomic_load(&x) == 1 など）を、外の部品のものと取り違えない。"""
    begin, end = node["range"]["begin"], node["range"]["end"]
    used = [location.get("expansionLoc", location) for location in (begin, end)]
    if used[0].get("offset") != used[1].get("offset"):
        return dict(used[0])
    return dict(end if used[1].get("isMacroArgExpansion") else begin)


def check(declaration: Node, allowed: set[str], given: set[str]) -> Iterator[tuple[str, Node]]:
    """いちばん外にある宣言1つの、破っている決まりと、その場所。"""
    for part in void_pointers(declaration, allowed, given):
        yield VOID_POINTER, part.get("loc") or part["range"]["begin"]
    for part in descendants(declaration):
        yield from ((rule, written_at(broken)) for rule, broken in broken_forms(part))


def is_wrapped(value: str) -> bool:
    """値の全体が、1組のかっこで囲まれているか。(a) + (b) は囲まれていない。"""
    depth = 0
    for index, letter in enumerate(value):
        depth += (letter == "(") - (letter == ")")
        if depth == 0:
            return index == len(value) - 1 and index > 0
    return False


def bare_defines(code: str) -> Iterator[int]:
    """かっこのない define の行。code は、コメントを消した文字（行の数は変えない）。"""
    for found in DEFINE_LINE.finditer(code):
        value = found[2].replace("\\\n", " ").strip()
        if value and not is_wrapped(value):
            yield code.count("\n", 0, found.start(1)) + 1


def structs(declarations: list[Node]) -> dict[str, Node]:
    """大きさを確かめる構造体の、C で書ける名前と場所。名前のない構造体は、typedef の名前で呼ぶ。"""
    found = {}
    for node, after in zip(declarations, [*declarations[1:], {}], strict=True):
        if node["kind"] != "RecordDecl" or not node.get("completeDefinition"):
            continue
        if "name" in node:
            found[f"{node['tagUsed']} {node['name']}"] = node["loc"]
        elif after.get("kind") == "TypedefDecl":
            found[after["name"]] = after["loc"]
    return found


def size_probe(source: str, names: set[str]) -> str:
    """大きさが4の倍数でない構造体があると、名前を出して止まる C。"""
    checks = [f'_Static_assert((sizeof({name}) % 4U) == 0U, "PADDING:{name}");' for name in sorted(names)]
    return "\n".join([f'#include "{source}"', *checks, ""])
