"""clang が出す構文の木を読む部品。C の書き方の検査（tools/c_rules.py・tools/c_rules_syntax.py）が使う。"""

from collections.abc import Iterator
from typing import Any, NamedTuple

Node = dict[str, Any]


class Place(NamedTuple):
    """文字がある場所。offset はファイルの先頭からのバイト数。"""

    file: str
    line: int
    offset: int


def fill_places(tree: Node) -> None:
    """場所にファイル名と行を入れる。clang は、1つ前に出した場所と同じなら省くので、出した順にたどる。"""
    file, line = "", 0
    stack: list[Any] = [tree]
    while stack:
        item = stack.pop()
        if isinstance(item, list):
            stack.extend(reversed(item))
        elif isinstance(item, dict):
            if "offset" in item:
                file = item.setdefault("file", file)
                line = item.setdefault("line", line)
            else:
                stack.extend(reversed(item.values()))


def place(location: Node) -> Place:
    """マクロの中なら、マクロを書いた所。## でつないだ名前のように書いた所がなければ、使った所。"""
    spelling = location.get("spellingLoc", location)
    if str(spelling.get("file", "<")).startswith("<"):
        spelling = location.get("expansionLoc", spelling)
    return Place(spelling.get("file", ""), spelling.get("line", 0), spelling.get("offset", 0))


def children(node: Node) -> list[Node]:
    return [child for child in node.get("inner", []) if child]


def descendants(node: Node) -> Iterator[Node]:
    """自分と、中のすべて。"""
    yield node
    for child in children(node):
        yield from descendants(child)
