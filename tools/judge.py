"""PR と観点の58個の組み合わせごとに、まだ直していない所を数える。

使い方：python tools/judge.py            58個の残りの数
        python tools/judge.py ① 4       その組み合わせで残っている所（ファイルと行）

何を数えるかは、docs/refactoring-2026-12-23.md の「3. 観点と達成の線」。
「読む」は、数だけでは決められないので、0 でも、直した本人ではない人か Claude が読む。
「検査」は、ここの数のほかに、文書に書いた検査で決まる。
"""

import ast
import io
import re
import sys
from collections import defaultdict
from collections.abc import Callable, Iterable, Iterator
from pathlib import Path
from typing import NamedTuple

import yaml

ROOT = Path(__file__).resolve().parents[1]
C_RULES = ROOT / "config/c_rules.yaml"
WITH_PLACES = 2  # 引数が2つ（PR と観点）なら、見つかった所を出す

# 線。超えたものを数える
MAX_FILE_LINES = 500
MAX_FUNCTION_LINES = 40
COMMENT_GAP = 40
SAME_LINES = 8
SHOWN_LENGTH = 60  # 見つけた行を出す長さ

POINTS = {
    1: "先頭の説明",
    2: "流用の妨げ",
    3: "理解を助けるコメント",
    4: "長さ",
    5: "重なり",
    6: "古い記述",
    7: "複雑さ",
    8: "名前",
    9: "使っていないもの",
    10: "環境や流用で変わる値",
    11: "エラーの扱い",
    12: "文書の分け方",
    13: "流用の条件",
    14: "C の決まり4つ",
    15: "MISRA C・CERT C",
    16: "数字に名前がある",
    17: "層の境界",
    18: "リンク・図と文の食い違い",
}
REPEAT, COMPLEXITY, C_FOUR_RULES = 5, 7, 14
COMPLEX_RULE = "分かれ道が多い"  # tools/c_rules.py の BRANCH
EVERY = [*range(1, 12), 16]
PLAN = {
    "①": sorted([*EVERY, 14, 15, 17]),
    "②": sorted([*EVERY, 14, 15, 17]),
    "③": sorted([*EVERY, 13]),
    "④": sorted([*EVERY, 12, 13, 18]),
}

# 開いてよい場所と種類。ここにないものは開かない（公開しないものを、まちがって読まないため）
# 値は、そこを見る PR。FIRST に当たるファイルだけは、先に ① が見る
FOLDERS = {
    **dict.fromkeys(("bsw", "ecu_a", "ecu_b"), "②"),
    **dict.fromkeys(("tools", "tests", "config", "docker", ".github"), "③"),
    **dict.fromkeys(("docs", ".claude"), "④"),
}
TOP_FILES = {
    **dict.fromkeys(("CMakeLists.txt", "pyproject.toml", "docker-compose.yml", ".clang-format"), "③"),
    **dict.fromkeys((".dockerignore", ".gitattributes", ".gitignore"), "③"),
    **dict.fromkeys(("CLAUDE.md", "README.md", "SECURITY.md", "LICENSE"), "④"),
}
KINDS = re.compile(
    r"\.(c|h|py|sh|mjs|j2|rs|m|ya?ml|toml|txt|md|json|svg|mmd|dbc|cmake|csv)$|/(Dockerfile|LICENSE)$"
)
# 対象だが、文字ではないので、この道具では見ないもの（図の画像、ファジングの入力）
NOT_TEXT = re.compile(r"\.png$|^tests/fuzz/regressions/")
# 対象にしないもの：道具が作るもの・写し・その時の記録（理由は文書の「対象のファイル」）
SKIPPED_FOLDERS = {"build", "worktrees", "agent-reports", "node_modules"}
OUTSIDE = re.compile(
    r"docs/(devlog|retro|test-plans|manual|reference)/|docs/(handoff|backlog)\.md|tests/model/(recorded|generated)/"
    r"|\.vscode/|uv\.lock|tools/[a-z_]+\.py\.lock|\.claude/settings\.local\.json|\.env"
)
FIRST = re.compile(
    r"tools/(vecugen/|c_rules\.py|judge\.py)|tests/gen/|tests/ci/test_(c_rules|judge)\.py|config/c_rules\.yaml"
)

C_FILES = (".c", ".h")
CODE = (*C_FILES, ".py", ".sh", ".mjs", ".j2", ".rs", ".m", ".yml", ".yaml", ".toml", ".txt")
# 設定は、欄の名前が説明になるので、コメントの間隔を数えない
SETTINGS = (".yml", ".yaml", ".toml", ".txt")

# 日本語がすぐ隣にある番号も見つけるため、re.ASCII を付ける
# 「月/日」は、日が2けたのものだけ。1/2（前の半分）や 38/38（割合）と見分けるため
DATE = re.compile(
    r"\b20\d\d-[01]\d-[0-3]\d\b|(?<![\d/.])(?:0?[1-9]|1[0-2])/(?:[12]\d|3[01])(?![\d/.])", re.ASCII
)
# 課題のキーはプロジェクトごとに違うので、決めつけない。「英大文字-数字」は、KEPT のほかを全部見つける
TRACE = re.compile(rf"\b[A-Z][A-Z\d]+-\d+\b|PR ?#\d+|指摘 ?#?\d+|{DATE.pattern}", re.ASCII)
# 残すもの：標準でたどれる番号（docs/standard/05-process.md）、外の規格・脆弱性の番号、記録の文書の名前
KEPT = re.compile(
    r"\b(?:SWR|SYS|SG|HE|SA|DF|DD|AS|DS|TS|AP|CG|DEV|RK|CVE|OSV|PYSEC|AES|UTF|GPL|ISO|SHA|[RC]\d\d|C)-\d+"
    r"|docs/(?:test-plans/[A-Z]+-\d+|refactoring-[\d-]+)\.md",
    re.ASCII,
)
# Hook のテストの中の、言葉の部分：コメントと、テストの名前。ほかは Hook に渡す値で、課題番号や日付が要る
HOOK_TESTS = "tests/hooks/"
HOOK_WORDS = re.compile(r"""^\s*/?\*.*|(?:^|\s)//.*|\b(?:test|describe)\((["'`]).*?\1""")
# 期限と出典は、日付がないと意味がない
DATED = re.compile(r"期限|出典|expires")
OWN_PATH = re.compile(rf"`((?:{'|'.join(map(re.escape, sorted(FOLDERS)))})/[^`\s*<…]+\.\w+)`")
LINK = re.compile(r"\]\(([^)#\s]+)[^)]*\)")
NUMBER = re.compile(r"(?<![\w.])(?:0x[0-9A-Fa-f]+|[2-9]|\d{2,})[UuLl]*\b")


class Hit(NamedTuple):
    """線を超えた所。"""

    file: str
    line: int
    point: int
    what: str


def targets() -> list[str]:
    """対象のファイル。"""
    names = [path.relative_to(ROOT).as_posix() for folder in FOLDERS for path in (ROOT / folder).rglob("*")]
    return sorted(name for name in [*names, *TOP_FILES] if is_target(name) and (ROOT / name).is_file())


def is_target(name: str) -> bool:
    """開いてよく、対象でもあるファイルか。名前だけで決める。"""
    *folders, _ = name.split("/")
    if not folders:
        return name in TOP_FILES
    skipped = any(part in SKIPPED_FOLDERS or part.endswith(("cache__", "_cache")) for part in folders)
    return folders[0] in FOLDERS and not skipped and bool(KINDS.search(name)) and not OUTSIDE.match(name)


def owner(name: str) -> str:
    """そのファイルを見る PR。どのファイルも、1つの PR だけが見る。"""
    if FIRST.match(name):
        return "①"
    folder, slash, _ = name.partition("/")
    return FOLDERS[folder] if slash else TOP_FILES[name]


def filled(lines: Iterable[str]) -> int:
    """空の行を除いた行数。"""
    return sum(bool(line.strip()) for line in lines)


def is_code(name: str) -> bool:
    return name.endswith(CODE) or Path(name).name == "Dockerfile"


# ---- 観点ごとの数え方。（行、何が超えたか）を返す ----
Found = Iterator[tuple[int, str]]


def has_introduction(name: str, text: str) -> bool:
    """はじめの行（#! と MATLAB の function を除く）が、説明か。JSON は title か description を見る。"""
    if name.endswith(".json"):
        return bool(re.match(r'\s*\{\s*("\$\w+":\s*"[^"]*",\s*)*"(title|description)":\s*"[^"]+"', text))
    body = re.sub(r"\A#!.*\n", "", text).lstrip()
    if name.endswith(".m"):
        # MATLAB の help は、function の行のすぐ下のコメントを出す
        body = re.sub(r"\Afunction\b.*\n", "", body)
    if name.endswith(".j2"):
        # ひな形の先頭の C のコメントは、生成したファイルの説明。ひな形の説明は {# #} に書く
        return bool(re.match(r"\{#\s*\S", body))
    return bool(re.match(r'"""\s*[^\s"]|/\*+\s*[^\s*]|//[/!]?\s*\S|#(?!\w)\s*\S|%+\s*[^\s%]', body))


def no_introduction(name: str, text: str) -> Found:
    if is_code(name) and text.strip() and not has_introduction(name, text):
        yield 1, "先頭に説明がない"


def traces(name: str, text: str) -> Found:
    for number, line in enumerate(text.splitlines(), 1):
        words = line
        if name.startswith(HOOK_TESTS):
            words = " ".join(part[0] for part in HOOK_WORDS.finditer(line))
        rest = KEPT.sub("", words)
        if DATED.search(line):
            rest = DATE.sub("", rest)
        if TRACE.search(rest):
            yield number, line.strip()[:SHOWN_LENGTH]


def comment_gaps(name: str, text: str) -> Found:
    # テストの表は、行の名前が説明になるので数えない
    if not is_code(name) or name.endswith(SETTINGS) or name.startswith("tests/"):
        return
    mark = r"%" if name.endswith(".m") else r'/\*|\*/|//|#(?!include|define|if|endif|ifndef|else)|"""'
    gap, inside = 0, False
    for number, line in enumerate(text.splitlines(), 1):
        if line.count('"""') == 1:
            inside = not inside
        if inside or re.search(mark, line):
            gap = 0
        elif line.strip():
            gap += 1
            if gap == COMMENT_GAP:
                yield number, f"コメントなしで {COMMENT_GAP} 行以上続く"


def functions(name: str, text: str) -> Iterator[tuple[int, int]]:
    """関数の（始まりの行、空の行を除いた行数）。

    C は行の先頭の {、JavaScript は function の行から、行の先頭の } まで。
    """
    lines = text.splitlines()
    if name.endswith(".py"):
        for node in ast.walk(ast.parse(text)):
            if isinstance(node, ast.FunctionDef):
                yield node.lineno, filled(lines[node.lineno - 1 : node.end_lineno])
        return
    begin = re.compile(r"\{$") if name.endswith(C_FILES) else re.compile(r"(export )?(async )?function\b")
    start = None
    for index, line in enumerate(lines):
        if begin.match(line):
            start = index
        elif line.rstrip() == "}" and start is not None:
            yield start + 1, filled(lines[start : index + 1])
            start = None


def too_long(name: str, text: str) -> Found:
    count = filled(text.splitlines())
    if count > MAX_FILE_LINES:
        yield 1, f"ファイルが {count} 行"
    if name.endswith((*C_FILES, ".py", ".mjs")):
        yield from (
            (line, f"関数が {size} 行") for line, size in functions(name, text) if size > MAX_FUNCTION_LINES
        )


def lost_paths(name: str, text: str) -> Found:
    if not name.endswith(".md"):
        return
    for number, line in enumerate(text.splitlines(), 1):
        for path in OWN_PATH.findall(line):
            # 日付や番号の代わりの文字が入ったものは、名前の見本
            if not re.search(r"YYYY|xx|-N\.", path) and not (ROOT / path).exists():
                yield number, f"ないファイル：{path}"


# 失敗を返さないか、返しても見なくてよい C の関数（CERT C の ERR33-C の例外 EX1）。捨てる理由は求めない
NO_REASON = re.compile(r"\s*\(void\)(memcpy|memmove|memset|strcpy|strncat|printf)\(")


def dropped_errors(name: str, text: str) -> Found:
    lines = text.splitlines()
    for index, line in enumerate(lines):
        near = line + (lines[index - 1] if index else "")
        if (
            name.endswith(C_FILES)
            and re.match(r"\s*\(void\)\w+\(", line)
            and not NO_REASON.match(line)
            and "/*" not in near
            and "*/" not in near
        ):
            yield index + 1, "戻り値を捨てる理由がない"
        if name.endswith(".py") and re.match(r"\s*pass$", line) and "except" in near:
            yield index + 1, "例外を捨てる理由がない"
        if name.endswith(".mjs") and re.search(r"catch\s*(\(\w+\))?\s*\{\s*\}", line):
            yield index + 1, "例外を捨てる理由がない"


def bare_numbers(name: str, text: str) -> Found:
    if name.endswith(".py"):
        for node in ast.walk(ast.parse(text)):
            values = [node.left, *node.comparators] if isinstance(node, ast.Compare) else []
            for value in values:
                if isinstance(value, ast.Constant) and type(value.value) is int and value.value not in (0, 1):
                    yield value.lineno, f"名前のない数字：{value.value}"
    if name.endswith(C_FILES):
        plain = re.sub(r"/\*.*?\*/", lambda m: re.sub(r"[^\n]", "", m[0]), text, flags=re.DOTALL)
        for number, line in enumerate(plain.splitlines(), 1):
            values_in_c = NUMBER.findall(re.sub(r"\"[^\"]*\"|'[^']*'", "", line))
            if values_in_c and not line.lstrip().startswith("#"):
                yield number, f"名前のない数字：{'、'.join(values_in_c)}"


def unchecked_branches(name: str, text: str) -> Found:
    """分かれ道の数の検査（ruff の C901）を外している所。"""
    for number, line in enumerate(text.splitlines(), 1):
        if name.endswith(".py") and re.search(r"#\s*noqa:\s*C901", line):
            yield number, "分かれ道の数の検査を外している"


def wrong_includes(name: str, text: str) -> Found:
    for number, line in enumerate(text.splitlines(), 1):
        header = re.match(r'#include\s+[<"]([^>"]+)', line)
        if not header:
            continue
        if "/swc/" in name and header[1] not in ("Rte.h", "LockCheck.h"):
            yield number, f"SWC が {header[1]} を読む"
        if header[1].startswith("wolfssl/") and name.startswith("bsw/") and "bsw/crypto/" not in name:
            yield number, "wolfSSL を bsw/crypto の外で読む"


def broken_links(name: str, text: str) -> Found:
    if not name.endswith(".md"):
        return
    for number, line in enumerate(text.splitlines(), 1):
        for link in LINK.findall(re.sub(r"`[^`]*`", "", line)):
            if not re.match(r"https?:|mailto:", link) and not (ROOT / name).parent.joinpath(link).exists():
                yield number, f"切れたリンク：{link}"


CHECKS: dict[int, Callable[[str, str], Found]] = {
    1: no_introduction,
    2: traces,
    3: comment_gaps,
    4: too_long,
    6: lost_paths,
    7: unchecked_branches,
    11: dropped_errors,
    16: bare_numbers,
    17: wrong_includes,
    18: broken_links,
}
# 数だけで決まるのは、長さと層の境界。7 と 14 は、ほかの検査（ruff・c_rules・生成器のテスト）で決まる
COUNTED = {4, 17}
CHECKED = {("①", 7), ("②", 7), ("①", 14), ("②", 14)}


def inspect(name: str, text: str) -> list[Hit]:
    """1つのファイルで、線を超えた所。"""
    return [
        Hit(name, line, point, what) for point, check in CHECKS.items() for line, what in check(name, text)
    ]


def without_empty_else(lines: list[tuple[int, str]]) -> list[tuple[int, str]]:
    """説明のコメントだけの else を除く。必ず書く決まりなので、同じ形でも、まとめられない。"""
    kept: list[tuple[int, str]] = []
    for line in lines:
        kept.append(line)
        if [text for _, text in kept[-3:]] == ["else", "{", "}"]:
            del kept[-3:]
    return kept


def repeats(texts: dict[str, str]) -> list[Hit]:
    """同じ種類のファイルの中で、同じ並びが続く所。空の行・コメント・取り込みの行は数えない。"""
    places: dict[tuple[str, ...], list[tuple[str, int, int]]] = defaultdict(list)
    for name, text in texts.items():
        if not is_code(name):
            continue
        lines = [
            (number, " ".join(line.split()))
            for number, line in enumerate(text.splitlines(), 1)
            if line.strip() and not re.match(r"\s*(#|/\*|\*|//|import |from )", line)
        ]
        lines = without_empty_else(lines)
        for index in range(len(lines) - SAME_LINES + 1):
            window = lines[index : index + SAME_LINES]
            places[Path(name).suffix, *(line for _, line in window)].append((name, index, window[0][0]))
    found = {(name, index): line for same in places.values() if len(same) > 1 for name, index, line in same}
    # 長い重なりは、始まりの1か所だけを出す（1行ずつずれて、何度も見つかるため）
    return [
        Hit(name, line, REPEAT, f"{SAME_LINES} 行以上が、ほかの所と同じ")
        for (name, index), line in sorted(found.items())
        if (name, index - 1) not in found
    ]


def unfinished_c_rules() -> list[Hit]:
    """C の決まりの検査（tools/c_rules.py）が、まだ直していないと数えているもの。"""
    remaining = yaml.safe_load(C_RULES.read_text(encoding="utf-8")).get("remaining") or {}
    return [
        Hit(file, 1, COMPLEXITY if rule == COMPLEX_RULE else C_FOUR_RULES, rule)
        for file, rules in remaining.items()
        for rule, count in rules.items()
        for _ in range(count)
    ]


# ---- まとめ ----
def collect() -> dict[tuple[str, int], list[Hit]]:
    """対象の全部を見て、PR と観点ごとに分ける。"""
    texts = {}
    for name in targets():
        try:
            texts[name] = (ROOT / name).read_text(encoding="utf-8")
        except UnicodeDecodeError:
            continue  # 図・文書などの、文字でないファイル
    hits = [hit for name, text in texts.items() for hit in inspect(name, text)]
    hits += repeats(texts) + unfinished_c_rules()
    result: dict[tuple[str, int], list[Hit]] = defaultdict(list)
    for hit in hits:
        result[owner(hit.file), hit.point].append(hit)
    return result


def main(arguments: list[str]) -> int:
    hits = collect()
    if len(arguments) == WITH_PLACES:
        pr, number = arguments
        if not number.isdigit() or int(number) not in PLAN.get(pr, []):
            print(f"{pr} と {number} の組み合わせは、58個の中にない", file=sys.stderr)
            return 1
        places = hits.get((pr, int(number)), [])
        for hit in places:
            print(f"{hit.file}:{hit.line} {hit.what}")
        print(f"残り {len(places)}")
        return 0
    print("| PR | 観点 | 残り | 決め方 |\n| --- | --- | --- | --- |")
    for pr, points in PLAN.items():
        for point in points:
            how = "数える" if point in COUNTED else "検査" if (pr, point) in CHECKED else "読む"
            print(f"| {pr} | {point} {POINTS[point]} | {len(hits.get((pr, point), []))} | {how} |")
    return 0


if __name__ == "__main__":
    if isinstance(sys.stdout, io.TextIOWrapper):
        # Windows でファイルやパイプに書くと、☑ などの文字コード 932 にない字で落ちる。その字だけ番号で出す
        sys.stdout.reconfigure(errors="backslashreplace")
    sys.exit(main(sys.argv[1:]))
