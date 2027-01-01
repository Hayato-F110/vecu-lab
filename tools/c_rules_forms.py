"""C の書き方の決まりのうち、式と型の書き方の形を見るもの（決まり34〜41・50）。tools/c_rules.py が呼ぶ。"""

import re
from collections.abc import Iterator

from c_rules_syntax import WRAPPERS, called_name, type_of
from c_tree import Node, children, descendants

DEFINE = "define の値にかっこがない"
TERNARY = "三項演算子を使っている"
PADDING = "構造体の大きさが4の倍数でない"
UNMEASURED = "構造体の大きさを確かめられない（名前がないか、関数の中）"
VOID_POINTER = "void * を使っている"
FUNCTION_ADDRESS = "関数の番地を持っている"
STATIC_ASSERT = "_Static_assert を使っている"
CONDITION = "条件が、変数と定数の比較でない"
ARGUMENT = "引数が、変数か定数でない"
CALL_IN_EXPRESSION = "式の中で関数を呼んでいる"
RETURN_VALUE = "return が、変数でない"
POINTER_ORDER = "ポインターの大小を比べている"
BARE_FUNCTION = "関数の名前に & がない"

ORDERS = {"<", "<=", ">", ">="}
COMPARISONS = {"==", "!="} | ORDERS
NAMED = {"VarDecl", "ParmVarDecl", "FieldDecl", "TypedefDecl", "FunctionDecl"}
DEFINE_LINE = re.compile(r"^[ \t]*#[ \t]*define[ \t]+(\w+)(?:\([^)\n]*\))?((?:\\\n|[^\n])*)", re.MULTILINE)
PROBE_ERROR = re.compile(r"PADDING:([^\"\n]+?)\"?$", re.MULTILINE)
VOID = re.compile(r"\bvoid(?: const| volatile)*\s*\*")
# void (*)(void)・void (*const[1])(void)。配列へのポインター uint8_t (*)[4] は、後ろが [ なので当たらない
TO_FUNCTION = re.compile(r"\(\*[^()]*\)\s*\(")


def is_written_here(location: Node) -> bool:
    """マクロの引数に、その場で書いた文字か。#define は使う所より前にあるので、前の文字は名前の中身。"""
    used, spelled = location.get("expansionLoc", {}), location.get("spellingLoc", {})
    is_same_file = spelled.get("file") == used.get("file")
    return "isMacroArgExpansion" in used and is_same_file and spelled["offset"] >= used["offset"]


def is_from_one_define(node: Node) -> bool:
    """式の初めと終わりが、同じ行の #define にあるか。A | B は、2つの #define にまたがる。"""
    begin, end = (node["range"][side]["spellingLoc"] for side in ("begin", "end"))
    return (begin.get("file"), begin.get("line")) == (end.get("file"), end.get("line"))


def is_named_constant(node: Node) -> bool:
    """式の全体が、1つのマクロの名前か。マクロの引数に、名前を渡したときも当たる。"""
    ends = [node["range"][side].get("expansionLoc", {}) for side in ("begin", "end")]
    if not all(ends) or ends[0].get("offset") != ends[1].get("offset"):
        return False
    if ends[0].get("isMacroArgExpansion") and not is_from_one_define(node):
        return False
    begins = (part.get("range", {}).get("begin", {}) for part in descendants(node))
    return not any(is_written_here(begin) for begin in begins) and not has_call(node)


def is_call(node: Node) -> bool:
    """関数の呼び出しか。atomic_load などは、clang が別の種類にする。errno は変数として書くので、数えない。"""
    if node["kind"] == "CallExpr":
        return called_name(node) != "__errno_location"
    return node["kind"] == "AtomicExpr"


def has_call(node: Node) -> bool:
    return any(is_call(part) for part in descendants(node))


def is_value(node: Node) -> bool:
    """変数・構造体の欄・配列の要素・それらのアドレス・名前を付けた定数か。数や文字列を、そのまま書いたものは違う。"""
    if is_named_constant(node):
        return True
    kind, parts = node["kind"], children(node)
    if kind in WRAPPERS | {"ConstantExpr", "MemberExpr"}:
        return is_value(parts[0])
    if kind == "ArraySubscriptExpr":
        return is_value(parts[0]) and is_value(parts[1])
    if kind == "UnaryOperator":
        return node["opcode"] in ("&", "*") and is_value(parts[0])
    if kind == "CompoundLiteralExpr" and is_made_by_type(node):
        return is_value(children(parts[0])[0])
    return kind == "DeclRefExpr"


def is_variable(node: Node) -> bool:
    """変数・構造体の欄・配列の要素か。名前を付けた定数・型の変換・アドレスは違う。"""
    if is_named_constant(node):
        return False
    while node["kind"] in ("ImplicitCastExpr", "ParenExpr"):
        node = children(node)[0]
    if node["kind"] == "DeclRefExpr":
        return node["referencedDecl"]["kind"] in ("VarDecl", "ParmVarDecl")
    return node["kind"] in ("MemberExpr", "ArraySubscriptExpr") and is_value(node)


def is_made_by_type(literal: Node) -> bool:
    """書いた人の (型){値} でなく、bind などの引数の型（GNU の共用体）が、包んだだけのものか。"""
    begins = [part["range"]["begin"] for part in (literal, children(literal)[0])]
    return begins[0].get("offset") == begins[1].get("offset")


def is_comparison(node: Node, allowed: set[str] = COMPARISONS) -> bool:
    """変数と定数の比較1つか。"""
    while node["kind"] in WRAPPERS:
        node = children(node)[0]
    return node.get("opcode") in allowed and all(is_value(part) for part in children(node))


def is_joined(node: Node) -> bool:
    """比較1つか、かっこで囲んだ比較を && と || でつないだものか。"""
    while node["kind"] in WRAPPERS:
        node = children(node)[0]
    opcode = node.get("opcode")
    if opcode not in ("&&", "||"):
        return is_comparison(node)
    # (a) && (b) && (c) は、左の (a) && (b) が、かっこのない同じ演算子の式になる
    return all(
        (part["kind"] == "ParenExpr" or part.get("opcode") == opcode) and is_joined(part)
        for part in children(node)
    )


def is_good_condition(node: Node, condition: Node) -> bool:
    return is_comparison(condition, {"<"}) if node["kind"] == "ForStmt" else is_joined(condition)


def condition_of(node: Node) -> Node | None:
    if node["kind"] == "IfStmt":
        return children(node)[0]
    # 書いていない所は、空の辞書。for (;;) は、わざと止まらないくり返し
    return (node["inner"][2] or None) if node["kind"] == "ForStmt" else None


def is_expression(node: Node) -> bool:
    """計算・比較・要素や欄の取り出しか。代入だけなら、関数の結果を受けてよい。"""
    if node["kind"] in ("UnaryOperator", "ArraySubscriptExpr", "MemberExpr"):
        return True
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
        if is_given and part["kind"] in ("FunctionDecl", "ParmVarDecl"):
            continue  # 引数と戻り値の型だけ。本体の中は、自分で決められる
        written = str(part.get("type", {}).get("qualType", ""))
        if part["kind"] == "FunctionDecl":
            written = written.split("(", 1)[0]
        elif part["kind"] == "CStyleCastExpr" and is_named_constant(part):
            continue  # NULL
        elif part["kind"] not in NAMED | {"CStyleCastExpr"}:
            continue
        if VOID.search(written) and part["id"] not in allowed:
            yield part


def function_addresses(declaration: Node, allowed: set[str], given: set[str]) -> Iterator[Node]:
    """関数の番地を入れる変数・欄・引数と、その型に付けた名前。allowed と given は void_pointers と同じ。"""
    is_given = declaration.get("name") in given
    for part in descendants(declaration):
        if part["kind"] not in NAMED - {"FunctionDecl"} or (is_given and part["kind"] == "ParmVarDecl"):
            continue
        if TO_FUNCTION.search(type_of(part)) and part["id"] not in allowed:
            yield part


def is_pointer(node: Node) -> bool:
    """ポインターの値か。typedef で付けた名前は、元の型に戻した desugaredQualType で見る。"""
    written = node.get("type", {})
    return "*" in written.get("desugaredQualType", written.get("qualType", ""))


def is_order_of_pointers(node: Node) -> bool:
    """違う配列を指すポインターの大小は、C の規格で決まっていない（MISRA C 18.3）。"""
    return node.get("opcode") in ORDERS and any(is_pointer(part) for part in children(node))


def bare_functions(node: Node) -> Iterator[Node]:
    """呼び出しでも & 付きでもない、関数の名前。() の書き忘れと見分けられない（MISRA C 17.12）。

    マクロに渡した名前は、マクロの中で呼ばれるので通す（Unity の RUN_TEST など）。
    """
    for index, part in enumerate(children(node)):
        if part.get("castKind") != "FunctionToPointerDecay" or (node["kind"] == "CallExpr" and index == 0):
            continue
        if not part["range"]["begin"].get("expansionLoc", {}).get("isMacroArgExpansion"):
            yield part


def broken_forms(node: Node) -> Iterator[tuple[str, Node]]:
    """式か文1つの、破っている決まりと、その式。"""
    condition = condition_of(node)
    if condition is not None and not is_good_condition(node, condition):
        yield CONDITION, node
    if node["kind"] in ("ConditionalOperator", "BinaryConditionalOperator"):
        yield TERNARY, node
    if is_order_of_pointers(node):
        yield POINTER_ORDER, node
    yield from ((BARE_FUNCTION, part) for part in bare_functions(node))
    if is_call(node):
        # AtomicExpr は、呼ばれる関数を持たず、引数だけを持つ
        given = children(node)[node["kind"] == "CallExpr" :]
        # 引数が関数の呼び出しなら、外側の場所で知らせる（atomic_load は、場所が外のヘッダーになる）
        yield from ((ARGUMENT, node if is_call(part) else part) for part in given if not is_value(part))
    if node["kind"] == "ReturnStmt" and not all(is_variable(part) for part in children(node)):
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
    for part in function_addresses(declaration, allowed, given):
        yield FUNCTION_ADDRESS, part["loc"]
    for part in descendants(declaration):
        if part["kind"] == "StaticAssertDecl":
            yield STATIC_ASSERT, written_at(part)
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
        # { で始まる値は、構造体の初めの値。( ) で囲むと、C にならない
        if value and not is_wrapped(value) and not value.startswith("{"):
            yield code.count("\n", 0, found.start(1)) + 1


def names_struct(after: Node) -> bool:
    """名前のない構造体に、すぐ後ろで名前を付ける typedef か。ポインターや配列では、大きさが分からない。"""
    return after.get("kind") == "TypedefDecl" and not re.search(r"[*\[]", after["type"]["qualType"])


def structs(declarations: list[Node]) -> tuple[dict[str, Node], list[Node]]:
    """大きさを確かめる構造体の、C で書ける名前と場所。もう1つは、ファイルの外から呼べない構造体の場所。"""
    found, unmeasured = {}, []
    for node, after in zip(declarations, [*declarations[1:], {}], strict=True):
        for part in descendants(node):
            if part["kind"] != "RecordDecl" or not part.get("completeDefinition"):
                continue
            if node["kind"] == "RecordDecl" and "name" in part:
                found[f"{part['tagUsed']} {part['name']}"] = part["loc"]
            elif part is node and names_struct(after):
                found[after["name"]] = after["loc"]
            else:
                unmeasured.append(part["loc"])
    return found, unmeasured


def size_probe(source: str, names: set[str]) -> str:
    """大きさが4の倍数でない構造体があると、名前を出して止まる C。"""
    checks = [f'_Static_assert((sizeof({name}) % 4U) == 0U, "PADDING:{name}");' for name in sorted(names)]
    return "\n".join([f'#include "{source}"', *checks, ""])
