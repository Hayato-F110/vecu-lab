"""C のインクルードの決まり（docs/standard/03-coding.md）が守られているかを確かめる。

使い方：python tools/c_includes.py [--generated <生成した C>] [--root <場所>]

見ること：並び順、使っていないヘッダー、ほかのヘッダー越しに使っている名前、層の境界（入れてよいヘッダー）。
表は config/c_includes.yaml に書く。1つでも破っていれば 1 で終わる。
テストの C（tests/）には、要らない取り込み（使っていない・ほかの取り込みが渡す）の検査だけを当てる。
見つけられないこと：表に書いていない標準・外の名前を、自分で取り込まずに使うこと（名前を表に足せば見つかる）。
"""

import argparse
import re
import sys
from collections.abc import Iterator
from fnmatch import fnmatchcase
from pathlib import Path
from typing import Any, NamedTuple

import yaml

ROOT = Path(__file__).resolve().parents[1]
FOLDERS = ("bsw", "ecu_a", "ecu_b")
TESTS = "tests"

FIRST = "自分のヘッダーが先頭でない"
ORDER = "並び順が違う"
UNUSED = "使っていないヘッダー"
GIVEN = "ほかの取り込みが渡すので要らない"
INDIRECT = "自分で取り込まずに使っている"
LAYER = "この部品が使ってよいヘッダーでない"
UNKNOWN = "表にないヘッダー"
TWICE = "2回取り込んでいる"
SAME = "表：同じ名前のヘッダーが2つ以上ある"
COPIED = "ほかのヘッダーが渡す名前を、宣言し直している"
UNREADABLE = "読めない書き方の include がある"

# コメントと文字列。中の名前を、使ったと数えない
IGNORED = re.compile(r'/\*.*?\*/|//[^\n]*|"(?:\\.|[^"\\\n])*"|' + r"'(?:\\.|[^'\\\n])*'", re.DOTALL)
# コメントか文字列。文字列の中の // や /* を、コメントの始まりと取り違えないように、一緒に読む
COMMENT = re.compile(r'"(?:\\.|[^"\\\n])*"|(?P<comment>/\*.*?\*/|//[^\n]*)', re.DOTALL)
INCLUDE = re.compile(r'^[ \t]*#[ \t]*include[ \t]*([<"])([^>"]+)[>"]', re.MULTILINE)
# include のほかの書き方（# の代わりの記号、define の名前、include_next）も数える
ANY_INCLUDE = re.compile(r"^[ \t]*(?:#|%:|\?\?=)[ \t]*include", re.MULTILINE)
INCLUDE_LINE = re.compile(r"^[ \t]*#[ \t]*include[^\n]*", re.MULTILINE)
NAME = re.compile(r"\b[A-Za-z_]\w*\b")
CALL = re.compile(r"\b([A-Za-z_]\w*)\(")  # 名前の表の「read()」と比べる。変数の read と取り違えないため

# ヘッダーが渡す名前
DEFINED = re.compile(r"^[ \t]*#[ \t]*define[ \t]+(\w+)", re.MULTILINE)
ENUM = re.compile(r"\benum\b[^{;]*\{([^}]*)\}")
TYPE = re.compile(r"\}\s*(\w+)\s*(?:\[[^\]]*\]\s*)*;|\btypedef\b[^{};]*?(\w+)\s*(?:\[[^\]]*\]\s*)*;")
# 関数と、関数の型。長い宣言は、戻り値の型と名前が別の行になる
FUNCTION = re.compile(r"^\w[\w\s*]*?\b(\w+)\(", re.MULTILINE)
# 関数ポインターの型と変数
POINTER = re.compile(r"^(?:typedef|extern)\b[^{};]*?\(\s*\*\s*(\w+)", re.MULTILINE)
VARIABLE = re.compile(r"\bextern\b[^;(]*?(\w+)\s*(?:\[[^\]]*\])*\s*;")

# C の中だけの名前（static の関数・変数と型）。行の頭のものだけ。
# 関数の中の static は、その関数の外で使う同じ名前とは別のもの
PRIVATE = re.compile(r"^static\b[^;{=(]*?\b(\w+)\s*(?:\[[^\]]*\]\s*)*[;=(]|^\}\s*(\w+)\s*;", re.MULTILINE)


class Include(NamedTuple):
    header: str
    line: int


class Source(NamedTuple):
    name: str  # 表と突き合わせる名前（例：bsw/csm/Csm.c、generated/ecu_a/Rte.c）
    includes: list[Include]
    used: set[str]
    given: set[str]
    private: set[str]  # この C の中だけの名前
    is_readable: bool  # include を、全部読めたか


def blank(found: re.Match[str]) -> str:
    """消した所の行の数を変えない"""
    return " " + "\n" * found[0].count("\n")


def without_comment(found: re.Match[str]) -> str:
    return blank(found) if found["comment"] else found[0]


def declared(code: str) -> set[str]:
    """ヘッダーが渡す名前。構造体の欄は、型の名前と一緒に渡るので数えない"""
    names = {name for form in (DEFINED, FUNCTION, POINTER, VARIABLE) for name in form.findall(code)}
    names |= {first or second for first, second in TYPE.findall(code)}
    for body in ENUM.findall(code):
        names |= {part.split("=")[0].strip() for part in body.split(",")}
    return names - {""}


def read(path: Path, name: str) -> Source:
    text = path.read_text(encoding="utf-8")
    plain = COMMENT.sub(without_comment, text)
    includes = [
        Include(found[2], plain.count("\n", 0, found.start()) + 1) for found in INCLUDE.finditer(plain)
    ]
    code = INCLUDE_LINE.sub("", IGNORED.sub(blank, text))
    used = set(NAME.findall(code)) | {f"{call}()" for call in CALL.findall(code)}
    is_readable = len(ANY_INCLUDE.findall(plain.replace("\\\n", ""))) == len(includes)
    private = {first or second for first, second in PRIVATE.findall(code)} if path.suffix == ".c" else set()
    return Source(name, includes, used, declared(code), private, is_readable)


def matches(name: str, patterns: list[str]) -> bool:
    return any(fnmatchcase(name, pattern) for pattern in patterns)


class Rules:
    """config/c_includes.yaml と、読んだファイルの全部。tests はテストの C"""

    def __init__(self, table: dict[str, Any], sources: list[Source], tests: list[Source]) -> None:
        self.table = table
        self.sources = sources
        self.tests = tests
        # 製品のヘッダーと混ぜない。混ぜると、テストの代役が、製品の名前を写したものに見える
        self.test_names = {Path(test.name).name: test.given for test in tests if test.name.endswith(".h")}
        self.names: dict[str, set[str]] = {}
        for source in sources:
            if source.name.endswith(".h"):
                self.names.setdefault(Path(source.name).name, set()).update(source.given)
        self.used_permits: set[tuple[str, str]] = set()

    def own_header(self, source: Source) -> str:
        """C の1行目に書くヘッダー。なければ空"""
        path = Path(source.name)
        if path.suffix != ".c":
            return ""
        named = self.table["own"].get(source.name, f"{path.stem}.h")
        return named if named in self.names else ""

    def group(self, include: Include, own: str) -> int:
        """並びの組。0 自分、1 C の標準、2 OS・外の部品、3 プロジェクト"""
        if include.header == own:
            return 0
        if include.header in self.table["standard"]:
            return 1
        return 2 if include.header in self.table["outside"] else 3

    def provided(self, header: str) -> list[str]:
        """そのヘッダーを取り込むと使ってよくなる名前（渡してよいと表に書いたヘッダーの分も含む）"""
        if header in self.names:
            found = sorted(self.names[header])
        elif header in self.test_names:
            found = sorted(self.test_names[header])
        else:
            found = [*(self.table["standard"].get(header) or self.table["outside"].get(header) or [])]
        for exported in self.table["exports"].get(header, []):
            found += self.provided(exported)
        return found

    def handed_on(self, header: str) -> set[str]:
        """そのヘッダーを取り込むと、一緒に渡ってくるヘッダー（何段か先のものも含む）"""
        found = set(self.table["exports"].get(header, []))
        for exported in [*found]:
            found |= self.handed_on(exported)
        return found

    def check(self) -> Iterator[str]:
        for source in self.sources:
            yield from (f"{source.name}：{problem}" for problem in self.check_source(source))
        for test in self.tests:
            yield from (f"{test.name}：{problem}" for problem in self.check_needless(test))
        yield from self.check_table()

    def check_source(self, source: Source) -> Iterator[str]:
        own = self.own_header(source)
        headers = [include.header for include in source.includes]
        known = {*self.names, *self.table["standard"], *self.table["outside"]}
        for include in source.includes:
            if include.header not in known:
                yield f"{include.line} 行 {UNKNOWN}：{include.header}"
            elif headers.count(include.header) > 1:
                yield f"{include.line} 行 {TWICE}：{include.header}"
        if own and headers[:1] != [own]:
            yield f"{FIRST}：{own}"
        groups = [self.group(include, own) for include in source.includes]
        if groups != sorted(groups):
            yield f"{ORDER}（自分 → C の標準 → OS・外の部品 → プロジェクト）"
        if not source.is_readable:
            yield UNREADABLE
        yield from self.check_needless(source)
        yield from self.check_names(source, own)
        yield from self.check_copies(source)
        yield from self.check_layer(source, own)

    def check_needless(self, source: Source) -> Iterator[str]:
        """消しても困らない取り込み。表の exports に書いたものも、ほかから渡るなら要らない"""
        headers = [include.header for include in source.includes]
        exported = self.table["exports"].get(Path(source.name).name, [])
        own = self.own_header(source) or f"{Path(source.name).stem}.h"
        for include in source.includes:
            givers = [header for header in headers if include.header in self.handed_on(header)]
            if givers:
                yield f"{include.line} 行 {GIVEN}：{include.header}（{'・'.join(givers)}）"
                continue
            if include.header in {*exported, own}:
                continue  # 取り込んだ側へ渡すためのものと、自分のヘッダー
            wanted = self.provided(include.header)
            # 名前が分からないもの（表にない外の部品、直に取り込む C など）は、使ったかを決められない
            is_known = include.header in self.names or wanted
            if is_known and not self.uses(source, wanted):
                yield f"{include.line} 行 {UNUSED}：{include.header}"

    def check_names(self, source: Source, own: str) -> Iterator[str]:
        headers = [include.header for include in source.includes]
        visible = [*headers, *self.includes_of(own)]
        ready = [name for header in visible for name in self.provided(header)]
        # C が作る、外から呼ばれる関数も見る。宣言と本体が食い違ったとき、コンパイラーに気づかせるため
        names = source.used - (source.private if source.name.endswith(".c") else source.given)
        for name in sorted(names):
            if matches(name, ready):
                continue
            givers = [header for header in self.all_headers() if matches(name, self.direct_names(header))]
            if givers and Path(source.name).name not in givers:
                yield f"{INDIRECT}：{name}（{'・'.join(givers)}）"

    def check_copies(self, source: Source) -> Iterator[str]:
        """名前を写したヘッダーを使うと、本物を取り込まずに呼べて、層の検査を通ってしまう"""
        header = Path(source.name).name
        for name in sorted(source.given) if header in self.names else []:
            givers = [other for other, names in self.names.items() if name in names and other != header]
            if givers:
                yield f"{COPIED}：{name}（{'・'.join(givers)}）"

    def includes_of(self, header: str) -> list[str]:
        """自分のヘッダーが取り込むもの。C と1組なので、C でも使ってよい"""
        return [
            include.header
            for source in self.sources
            if header and Path(source.name).name == header
            for include in source.includes
        ]

    def all_headers(self) -> list[str]:
        return [*self.names, *self.table["standard"], *self.table["outside"]]

    def direct_names(self, header: str) -> list[str]:
        if header in self.names:
            return sorted(self.names[header])
        return [*(self.table["standard"].get(header) or self.table["outside"].get(header) or [])]

    @staticmethod
    def uses(source: Source, wanted: list[str]) -> bool:
        return any(matches(name, wanted) for name in source.used)

    def check_layer(self, source: Source, own: str) -> Iterator[str]:
        modules = [module for module in self.table["modules"] if matches(source.name, module["files"])]
        if len(modules) != 1:
            yield f"表の modules の {len(modules)} 個に当てはまる（1個にする）"
            return
        module = modules[0]
        permits = [*module.get("may_use", []), *module.get("outside", [])]
        free = [*module.get("base", self.table["base"])]
        # 名前が同じだけの、ほかの部品のヘッダーは、自分のヘッダーとみなさない
        free += [Path(name).name for name in self.files_of(module) if Path(name).name == own]
        if module.get("standard", True):
            free += list(self.table["standard"])
        for include in source.includes:
            found = [permit for permit in permits if fnmatchcase(include.header, permit)]
            self.used_permits |= {(module["name"], permit) for permit in found}
            if not found and include.header not in free:
                yield f"{include.line} 行 {LAYER}：{include.header}（{module['name']}）"

    def places(self) -> dict[str, set[str]]:
        """ヘッダーの名前 → 場所。同じ名前が2か所にあると見分けられない。ECU ごとの Rte.h は1つに数える"""
        found: dict[str, set[str]] = {}
        for path in (Path(source.name) for source in self.sources if source.name.endswith(".h")):
            is_generated = path.parts[0] == "generated"
            found.setdefault(path.name, set()).add("generated" if is_generated else path.as_posix())
        return found

    def files_of(self, module: dict[str, Any]) -> list[str]:
        return [source.name for source in self.sources if matches(source.name, module["files"])]

    def check_table(self) -> Iterator[str]:
        """表に残った、もう当てはまらない行。残ると、境界がいつのまにか緩む"""
        for module in self.table["modules"]:
            if not self.files_of(module):
                yield f"表：{module['name']} に当てはまるファイルがない"
            if module["files"][0].startswith("generated/"):
                continue  # 生成した C が何を使うかは、設定で変わる
            for permit in [*module.get("may_use", []), *module.get("outside", [])]:
                if (module["name"], permit) not in self.used_permits:
                    yield f"表：{module['name']} は {permit} を使っていない"
        for header, places in self.places().items():
            if len(places) > 1:
                yield f"{SAME}：{header}（{'・'.join(sorted(places))}）"
        for name in self.table["own"]:
            if name not in {source.name for source in self.sources}:
                yield f"表：own の {name} がない"


def collect(root: Path, generated: Path | None) -> list[Source]:
    sources = [
        read(path, path.relative_to(root).as_posix())
        for folder in FOLDERS
        for path in sorted((root / folder).rglob("*.[ch]"))
    ]
    if generated:
        sources += [
            read(path, f"generated/{path.relative_to(generated).as_posix()}")
            for path in sorted(generated.rglob("*.[ch]"))
        ]
    return sources


def collect_tests(root: Path, made_by_others: list[str]) -> list[Source]:
    paths = {path.relative_to(root).as_posix(): path for path in sorted((root / TESTS).rglob("*.[ch]"))}
    return [read(path, name) for name, path in paths.items() if not matches(name, made_by_others)]


def main(arguments: list[str]) -> int:
    parser = argparse.ArgumentParser(description="C のインクルードの決まりを確かめる")
    parser.add_argument("--root", type=Path, default=ROOT)
    parser.add_argument("--config", type=Path, default=ROOT / "config/c_includes.yaml")
    parser.add_argument("--generated", type=Path, help="生成した C の場所。下に ECU ごとのフォルダがある")
    options = parser.parse_args(arguments)
    sources = collect(options.root, options.generated)
    table = yaml.safe_load(options.config.read_text(encoding="utf-8"))
    tests = collect_tests(options.root, table.get("made_by_others", []))
    problems = list(Rules(table, sources, tests).check())
    for problem in problems:
        print(problem)
    print(f"ファイル {len(sources) + len(tests)}個、問題 {len(problems)}件")
    # 1つも読めていないのを、「問題 0」と取り違えない
    return 1 if problems or not sources else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
