"""C で使わない関数・言葉・ヘッダーを断る。表は config/c_banned.yaml。tools/c_rules.py が呼ぶ。

見つけられないこと：表に書いていない関数。取り込んでよいヘッダーの表（config/c_includes.yaml）と合わせて狭める。
"""

import re
from collections.abc import Iterable, Iterator
from pathlib import Path
from typing import Any

import yaml
from c_rules_files import TOKEN
from c_tree import Node, Place, descendants, place

BANNED = "使わないと決めた言葉がある"

INCLUDE = re.compile(r'^[ \t]*#[ \t]*include[ \t]*[<"]([^>"]+)[>"]', re.MULTILINE)
WORD = re.compile(r"\b[A-Za-z_]\w*\b")
KINDS = ("functions", "words", "headers")
FRACTION = "小数の値"
# float・double のほかに、大きさを名前に書いた型（_Float16・__float128 など）
FRACTION_TYPE = re.compile(r"\b(?:float|double|_Float\d+x?|__float128|__fp16|__bf16|_Decimal\d+)\b")


def is_test(file: str) -> bool:
    return file.startswith("tests/")


class Banned:
    """使わない言葉の表と、許可を実際に使った所。"""

    def __init__(self, config: Path) -> None:
        self.groups: dict[tuple[str, str], dict[str, Any]] = {}  # （種類、言葉）→ その言葉の行
        self.used: set[tuple[str, str]] = set()  # （行の理由、許したファイル）
        for group in yaml.safe_load(config.read_text(encoding="utf-8"))["groups"]:
            reasons = [group["reason"], *(group.get("allowed") or {}).values()]
            if "tests_may_use" in group:
                reasons.append(group["tests_may_use"])
            if not all((reason or "").strip() for reason in reasons):
                raise ValueError(f"使わない言葉の表に、理由のない行がある：{group}")
            for kind in KINDS:
                self.groups |= {(kind, name): group for name in group.get(kind, [])}

    def is_refused(self, kind: str, name: str, file: str) -> bool:
        group = self.groups.get((kind, name))
        if group is None:
            return False
        if file in (group.get("allowed") or {}):
            self.used.add((group["reason"], file))
            return False
        return not (is_test(file) and "tests_may_use" in group)

    def check_calls(self, node: Node) -> Iterator[tuple[str, Place]]:
        """いちばん外にある宣言1つの中で、名前を使った関数。"""
        for part in descendants(node):
            target = part.get("referencedDecl", {})
            if part["kind"] == "DeclRefExpr" and target.get("kind") == "FunctionDecl":
                yield target["name"], place(part["range"]["begin"])

    def check_fractions(self, node: Node) -> Iterator[Place]:
        """小数の値。0.5 のように、float・double と書かなくても小数になる所を、型で見つける。

        配列の大きさに書いた小数は、構文の木に残らないので、見つけられない。
        """
        for part in descendants(node):
            kind = part.get("type", {}) if "range" in part else {}  # 型の説明の行には、場所がない
            if FRACTION_TYPE.search(kind.get("desugaredQualType", kind.get("qualType", ""))):
                yield place(part["range"]["begin"])

    def check_text(self, text: str, file: str) -> Iterator[tuple[int, str]]:
        """言葉とヘッダー。構文の木に出ないので、コメントと文字列を除いた文字で見る。"""

        def blank(token: re.Match[str]) -> str:
            return "\n" * token[0].count("\n")  # 行の番号が変わらないように、改行は残す

        # 取り込みの "" は文字列ではないので、先に見る。コメントにした取り込みは数えない
        no_comments = TOKEN.sub(lambda m: blank(m) if m[0].startswith("/") else m[0], text)
        for found in INCLUDE.finditer(no_comments):
            if self.is_refused("headers", found[1], file):
                yield no_comments.count("\n", 0, found.start()) + 1, found[1]
        code = TOKEN.sub(blank, INCLUDE.sub("", no_comments))
        for found in WORD.finditer(code):
            if self.is_refused("words", found[0], file):
                yield code.count("\n", 0, found.start()) + 1, found[0]

    def unused(self, files: Iterable[str]) -> list[str]:
        """使わなくなった許可。残すと、あとでそのファイルに書いても気づけない。見ていないファイルは数えない。"""
        seen = set(files)
        rows = {
            (group["reason"], file) for group in self.groups.values() for file in group.get("allowed") or {}
        }
        return [
            f"許可に当てはまる所がない（消す）：{file}（{reason}）"
            for reason, file in sorted(rows - self.used)
            if file in seen
        ]
