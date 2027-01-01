"""標準と規格の対応表（docs/standard-mapping/）に、抜け・切れた場所・合わない数がないことを確かめる。

判定そのものの正しさは、ここでは確かめられない（人が、書いた場所を読んで決める）。
"""

import csv
import re
from collections import Counter
from pathlib import Path

import pytest
import yaml

ROOT = Path(__file__).resolve().parents[2]
FOLDER = ROOT / "docs/standard-mapping"
LIST = ROOT / "docs/reference/requirements"
STANDARD = ROOT / "docs/standard"
NAMES = ["iso-sae-21434", "automotive-spice", "iatf-16949", "iso-26262", "misra-c", "cert-c"]
VERDICTS = ["満たす", "一部", "足りない", "対象外", "判定できない"]
# 件数の移り変わりの表での、規格の名前
SHORT = {
    "iso-sae-21434": "ISO/SAE 21434",
    "automotive-spice": "Automotive SPICE",
    "iatf-16949": "IATF 16949・ISO 9001",
    "iso-26262": "ISO 26262",
    "misra-c": "MISRA C",
    "cert-c": "CERT C",
}
# 標準の場所を書かない判定。「判定できない」は、要求の中身が公開資料で分からないもの
NO_PLACE = ["対象外", "判定できない"]
# 成果物の、章ごとの数（公開の VDA の見解書で数えた）
WORK_PRODUCTS = {
    "05": 5,
    "06": 4,
    "07": 1,
    "08": 6,
    "09": 7,
    "10": 7,
    "11": 1,
    "12": 1,
    "13": 1,
    "14": 1,
    "15": 8,
}
# 点数の合計 → 攻撃のしやすさ（この値より小さければ）。標準の 06 の表と同じ
EASE = [(14, "高"), (20, "中"), (25, "低"), (1000, "とても低い")]
# 影響を見る面
SIDES = ["安全", "金銭", "運用", "プライバシー"]
IMPACT = ["無視できる", "中くらい", "大きい", "重大"]
RISK = {
    "無視できる": {"とても低い": 1, "低": 1, "中": 1, "高": 1},
    "中くらい": {"とても低い": 1, "低": 2, "中": 2, "高": 3},
    "大きい": {"とても低い": 1, "低": 2, "中": 3, "高": 4},
    "重大": {"とても低い": 2, "低": 3, "中": 4, "高": 5},
}


def read(path: Path) -> list[dict[str, str]]:
    with path.open(encoding="utf-8", newline="") as file:
        return list(csv.DictReader(file))


def anchors(path: Path) -> set[str]:
    """GitHub が見出しに付ける、リンクの名前。"""
    heads = re.findall(r"^#{1,6} (.+)$", path.read_text(encoding="utf-8"), re.MULTILINE)
    return {re.sub(r"[^\w\- ]", "", head.strip().lower()).replace(" ", "-") for head in heads}


def is_there(place: str) -> bool:
    name, _, anchor = place.partition("#")
    path = ROOT / name
    return path.is_file() and (not anchor or anchor in anchors(path))


def table(text: str, first: str) -> list[list[str]]:
    """1つ目の欄が first に合う、表の行。"""
    lines = [line.strip().strip("|").split("|") for line in text.splitlines() if line.startswith("| ")]
    return [cells for line in lines if re.fullmatch(first, (cells := [cell.strip() for cell in line])[0])]


@pytest.mark.parametrize("name", NAMES)
def test_every_requirement_has_one_row(name: str) -> None:
    wanted = [(row["番号"], row["内容"]) for row in read(LIST / f"{name}.csv")]
    assert wanted
    assert [(row["番号"], row["内容"]) for row in read(FOLDER / f"{name}.csv")] == wanted


@pytest.mark.parametrize("name", NAMES)
def test_every_row_has_verdict_place_and_reason(name: str) -> None:
    for row in read(FOLDER / f"{name}.csv"):
        assert row["判定"] in VERDICTS, row
        assert row["満たし方・理由"], row
        assert not re.search("要判断|要確認|TODO|未定(?!義)", row["満たし方・理由"]), row
        assert bool(row["標準の記載箇所"]) == (row["判定"] not in NO_PLACE), row


@pytest.mark.parametrize("name", NAMES)
def test_every_place_exists(name: str) -> None:
    places = {row["標準の記載箇所"] for row in read(FOLDER / f"{name}.csv")} - {""}
    assert [place for place in sorted(places) if not is_there(place)] == []


def test_every_work_product_is_on_some_row() -> None:
    """ISO/SAE 21434 の成果物（WP）42件が、どれも、同じ章の要求の行に添えてある。"""
    wanted = {f"WP-{chapter}-{n:02}" for chapter, last in WORK_PRODUCTS.items() for n in range(1, last + 1)}
    written = set()
    for row in read(FOLDER / "iso-sae-21434.csv"):
        for product in filter(None, row["成果物"].split("・")):
            number, name = product.split(" ")
            assert name, row
            assert number.split("-")[1] == row["番号"].split("-")[1], row
            written.add(number)
    assert written == wanted


def test_broken_place_is_found() -> None:
    """上のテストの、見つける側が働いていること。"""
    assert is_there("docs/standard/06-safety-and-security.md#残るリスク")
    assert not is_there("docs/standard/06-safety-and-security.md#ない見出し")
    assert not is_there("docs/standard/ないファイル.md")


@pytest.mark.parametrize("name", NAMES)
def test_counts_in_readme_are_the_real_ones(name: str) -> None:
    rows = read(FOLDER / f"{name}.csv")
    count = Counter(row["判定"] for row in rows)
    text = (FOLDER / "README.md").read_text(encoding="utf-8")
    (cells,) = table(text, rf"\[[^\]]+\]\({name}\.csv\)")
    now = [count[verdict] for verdict in VERDICTS]
    assert [int(cell) for cell in cells[1:7]] == [len(rows), *now]
    # 「足りない所を減らした結果」の表の「今」も、同じ数にする
    history = [cells for cells in table(text, ".+") if cells[0] == SHORT[name] and cells[1] == "今"]
    assert [[int(cell) for cell in cells[2:7]] for cells in history] == [now]


def test_what_is_missing_is_explained_in_readme() -> None:
    text = (FOLDER / "README.md").read_text(encoding="utf-8")
    missing = [
        row["番号"] for name in NAMES for row in read(FOLDER / f"{name}.csv") if row["判定"] == "足りない"
    ]
    assert missing
    # 番号の一部だけが合う場合（2-6.4.5 と 2-6.4.5.1）は、書いたとみなさない
    assert [n for n in missing if not re.search(rf"(?<![\w.-]){re.escape(n)}(?![\w-]|\.\d)", text)] == []


def test_only_unreadable_requirements_are_left_unjudged() -> None:
    """「判定できない」は、一覧で「未確認」の要求だけ。ほかの要求の判定を、先送りにしていない。"""
    unread = {row["番号"] for row in read(LIST / "iso-26262.csv") if row["確かさ"] == "未確認"}
    for name in NAMES:
        left = {row["番号"] for row in read(FOLDER / f"{name}.csv") if row["判定"] == "判定できない"}
        assert left == (unread if name == "iso-26262" else set()), name


def test_readme_says_it_is_a_self_assessment() -> None:
    text = (FOLDER / "README.md").read_text(encoding="utf-8")
    assert "自己評価" in text
    assert "準拠していることを意味しない" in text
    # 列「内容」は規格の要求の文（供給者に認証を求める、など）なので、自分のことを書く欄だけを見る
    files = [text, *(row["満たし方・理由"] for name in NAMES for row in read(FOLDER / f"{name}.csv"))]
    claims = re.compile(r"(?:準拠し(?:た|ている)|認証を(?:受けた|取得))(?!ことを意味しない|と|わけ)")
    assert [found for file in files for found in claims.findall(file)] == []


def test_test_names_in_the_standard_exist() -> None:
    """要求と脅威の表に書いたテストの名前が、本当にある（名前を変えたときの、書き忘れに気づく）。"""
    paths = [path for path in (ROOT / "tests").rglob("*") if path.suffix in (".py", ".c", ".h")]
    names = {path.name for path in paths} | {path.stem for path in paths}
    for path in paths:
        names |= set(re.findall(r"\b\w+", path.read_text(encoding="utf-8")))
    for name in ("02-requirements.md", "06-safety-and-security.md"):
        text = (STANDARD / name).read_text(encoding="utf-8")
        written = set(re.findall(r"`((?:test_|SWR\d{3}_)[\w.]*\*?)`", text))
        assert written
        lost = [
            word
            for word in sorted(written)
            if not (any(n.startswith(word[:-1]) for n in names) if word.endswith("*") else word in names)
        ]
        assert lost == [], name


# ---- TARA（標準の 06）。表の見出しで場所を決め、番号のつながりと計算を確かめる ----


def tara(title: str, first: str) -> dict[str, list[str]]:
    """見出し「### title」の下の表。番号 → 残りの欄。"""
    text = (STANDARD / "06-safety-and-security.md").read_text(encoding="utf-8")
    parts = [part for part in re.split(r"^#{2,4} ", text, flags=re.MULTILINE) if part.startswith(title)]
    assert len(parts) == 1, title
    rows = table(parts[0], first)
    found = {cells[0]: cells[1:] for cells in rows}
    assert found, title
    assert len(found) == len(rows), f"{title}：同じ番号が2つある"
    return found


def assets() -> dict[str, list[str]]:
    return tara("資産（15.3）", r"AS-\d{3}")


def damages() -> dict[str, list[str]]:
    return tara("損害シナリオ（15.3）", r"DS-\d{3}")


def threats() -> dict[str, list[str]]:
    return tara("脅威シナリオ（15.4）", r"TS-\d{3}")


def impacts() -> dict[str, list[str]]:
    return tara("影響（15.5）", r"DS-\d{3}")


def paths() -> dict[str, list[str]]:
    return tara("攻撃の道筋（15.6）", r"AP-\d{3}")


def scores() -> dict[str, list[str]]:
    return tara("攻撃のしやすさ（15.7）", r"AP-\d{3}")


def risks() -> dict[str, list[str]]:
    return tara("リスクの値（15.8）", r"TS-\d{3}")


def treatments() -> dict[str, list[str]]:
    return tara("リスクの対処（15.9）", r"TS-\d{3}")


def ids(cell: str, kind: str) -> set[str]:
    return set(re.findall(rf"{kind}-\d{{3}}", cell))


def test_every_asset_property_leads_to_damage_and_threat() -> None:
    """守る性質ごとに、破られたときの損害があり、それを破る脅威もある。"""
    broken = {(asset, kind) for asset, kind, *_ in threats().values()}
    protected = set()
    for asset, cells in assets().items():
        for kind, cell in zip(["秘密", "完全性", "可用性"], cells[1:4], strict=True):
            if cell.startswith("—"):
                continue
            assert ids(cell, "DS"), (asset, kind)
            assert ids(cell, "DS") <= damages().keys(), (asset, kind)
            protected.add((asset, kind))
    written = {(asset, kind) for asset, kinds in broken for kind in kinds.split("・")}
    assert written == protected


def test_every_threat_leads_to_known_damage() -> None:
    """脅威の損害は、その資産・性質の損害のどれか。どの損害も、どれかの脅威から起こる。"""
    used = set()
    for threat, (asset, kinds, cause, cell) in threats().items():
        assert cause, threat
        column = {"秘密": 1, "完全性": 2, "可用性": 3}
        possible = set().union(*(ids(assets()[asset][column[kind]], "DS") for kind in kinds.split("・")))
        assert ids(cell, "DS"), threat
        assert ids(cell, "DS") <= possible, threat
        used |= ids(cell, "DS")
    assert used == damages().keys()


def test_impact_is_the_worst_of_four() -> None:
    assert impacts().keys() == damages().keys()
    for damage, (*four, worst, reason) in impacts().items():
        assert len(four) == len(SIDES), damage
        assert worst == max(four, key=IMPACT.index), damage
        assert reason, damage


def test_every_threat_has_attack_paths_with_steps() -> None:
    """道筋には、2つ以上の手順がある。どの脅威にも、道筋がある。"""
    assert {threat for threat, *_ in paths().values()} == threats().keys()
    for path, (_, steps, tests) in paths().items():
        assert re.search(r"①.+②", steps), path
        assert "`test_" in tests or tests.startswith("なし（"), path


def test_feasibility_follows_the_scores() -> None:
    """道筋ごとに、点数の合計と、しやすさの段階が合う。"""
    allowed = [{0, 1, 4, 17, 19}, {0, 3, 6, 8}, {0, 3, 7, 11}, {0, 1, 4, 10}, {0, 4, 7, 9}]
    assert scores().keys() == paths().keys()
    for path, (*five, total, ease, reason) in scores().items():
        assert all(int(value) in kind for value, kind in zip(five, allowed, strict=True)), path
        assert int(total) == sum(map(int, five)), path
        assert ease == next(name for limit, name in EASE if int(total) < limit), path
        assert reason, path


def test_risk_table_is_the_one_used_here() -> None:
    text = (STANDARD / "06-safety-and-security.md").read_text(encoding="utf-8")
    rows = {cells[0]: cells[1:] for cells in table(text, "|".join(IMPACT)) if cells[1].isdecimal()}
    assert rows == {name: [str(RISK[name][ease]) for _, ease in reversed(EASE)] for name in IMPACT}


def test_risk_values_follow_impact_and_easiest_path() -> None:
    """影響は、起こりうる損害のうち、いちばん大きいもの。しやすさは、いちばん攻撃しやすい道筋のもの。"""
    assert risks().keys() == threats().keys()
    order = [name for _, name in EASE]
    impact_of = {damage: worst for damage, (*_, worst, _) in impacts().items()}
    ease_of = {path: ease for path, (*_, ease, _) in scores().items()}
    for threat, (impact, ease, risk) in risks().items():
        worst = max((impact_of[damage] for damage in ids(threats()[threat][-1], "DS")), key=IMPACT.index)
        assert impact == worst, threat
        eases = [ease_of[path] for path, (target, *_) in paths().items() if target == threat]
        assert ease == min(eases, key=order.index), threat
        assert int(risk) == RISK[impact][ease], threat


def test_every_threat_has_one_treatment() -> None:
    assert treatments().keys() == threats().keys()
    for threat, (choice, demand, reason) in treatments().items():
        assert choice in ["避ける", "減らす", "分け合う", "受け入れる"], threat
        assert reason, threat
        assert ("SWR-" in demand) == (choice == "減らす"), threat


def test_unlocking_is_also_judged_while_moving() -> None:
    """点数は対策の前のもの。解錠できる（DS-001）なら、走行中にも解錠できる（DS-003）と見る。"""
    cells = [cell for _, *kinds in assets().values() for cell in kinds]
    cells += [damage for *_, damage in threats().values()]
    assert [cell for cell in cells if "DS-001" in cell and "DS-003" not in cell] == []


def test_not_unlocking_is_also_judged_with_people_inside() -> None:
    """解錠できない（DS-002）なら、車内の人を外から助けられない（DS-006）とも見る。"""
    cells = [cell for _, *kinds in assets().values() for cell in kinds]
    cells += [damage for *_, damage in threats().values()]
    assert [cell for cell in cells if ("DS-002" in cell) != ("DS-006" in cell)] == []
    assert impacts()["DS-006"][0] == "重大"


@pytest.mark.parametrize(
    "numbers",
    [
        # 要求と、それを受け持つ部品のつながり
        {"RQ-09-10", "RQ-10-02", "SYS.3.BP4", "SYS.4.BP4", "SWE.1.BP5", "SWE.2.BP4"},
        # 道具の版。apt で入れるコンパイラーなどは固定していない
        {"RQ-05-14", "RC-05-15"},
        # 詳細設計と、ユニット・テストのつながり
        {"SWE.3.BP4", "SWE.4.BP4", "SWE.5.BP6"},
        # 段階ごとの、合否の基準・環境・組み合わせる順番
        {"SYS.4.BP1", "SWE.5.BP1"},
        # 日程など、プロジェクトのリスクの一覧
        {"MAN.5.BP2", "MAN.5.BP3", "MAN.5.BP4"},
        # 決まった間隔での、リスクの見直し
        {"MAN.5.BP1", "MAN.5.BP6", "6.1"},
        # 確かめ終わった版の組に付ける名前（タグ）
        {"RQ-06-12", "SUP.8.BP5", "SUP.8.BP7", "8.3.6.1", "2-6.4.6.9", "8-7.4"},
        # 外の部品の分析
        {"RQ-06-17", "RQ-06-21", "REU.2.BP2", "8.4.1", "2-6.4.4", "6-7.4.7", "8-12.4.2"},
        # 拡張機能を知らせる、コンパイラーの設定
        {"Dir 1.2", "Rule 1.1", "MSC40-C"},
        # 中を見せない型の宣言
        {"Dir 4.8", "DCL12-C"},
        # 関数の形のマクロを使わない決まり
        {"Dir 4.9", "PRE00-C"},
        # 役割に見合う力の、一覧と確かめ
        {"RQ-05-07", "7.2", "7.2.1", "2-5.4.4", "2-5.4.4.1"},
        # MISRA C と CERT C で、同じ点を見る決まり
        {"Rule 5.1", "DCL23-C"},
        {"Rule 9.1", "EXP33-C"},
        {"Rule 10.1", "INT13-C"},
        {"Rule 10.6", "INT18-C"},
        {"Rule 18.1", "ARR30-C"},
        {"Rule 18.6", "DCL30-C"},
        {"Rule 21.18", "ARR38-C"},
    ],
)
def test_same_lack_has_same_verdict(numbers: set[str]) -> None:
    """同じ所の有無で決まる要求は、どちらの表でも同じ判定にする。"""
    found = {row["番号"]: row["判定"] for name in NAMES for row in read(FOLDER / f"{name}.csv")}
    assert len({found[number] for number in numbers}) == 1, {number: found[number] for number in numbers}


# 手書きの C と生成した C で使っていない機能 → （使っていれば見つかる形、「使うなら正しく」の決まり）
UNUSED = {
    "ビットフィールド": (r"^[ \t]*\w[\w \t]*[ \t]:[^;?\n]+;", ["Rule 6.1", "Rule 6.2"]),
    "goto": (r"\bgoto\b", ["Rule 15.2", "Rule 15.3"]),
    "大きさを書いた配列の引数": (
        r"\[\s*static\b|\b(?:\w+_t|bool|char|int)[ \t*]+\w+\[[^\]]+\][ \t]*[,)]",
        ["Rule 17.5"],
    ),
    "戻らない関数の宣言": (r"_Noreturn|noreturn", ["Rule 17.9", "Rule 17.10"]),
    "マクロの # と ##": (r"^\s*#\s*define\b.*#", ["Rule 20.11", "Rule 20.12"]),
    "memcmp": (r"\bmemcmp\b", ["Rule 21.14", "Rule 21.16"]),
    "アトミックな型": (r"\b_Atomic\b|\bstdatomic\.h\b", ["Rule 9.7", "Rule 12.6", "Rule 21.25"]),
    "ファイルの関数と動的なメモリー": (
        r"\bf(?:open|reopen|close|read|write|getc|gets|putc|puts|scanf|seek|tell|flush)\s*\(|\bFILE\b|\bEOF\b"
        r"|\b(?:m|c|re)alloc\b|\bfree\s*\(",
        [f"Rule 22.{n}" for n in range(1, 8)],
    ),
}
# 使っていない機能のうち、tools/c_rules.py が毎回断るもの
# 機能 → （config/c_banned.yaml にある言葉、使い方の決まり）
BANNED = {
    "アセンブリ言語": ({"asm", "__asm", "__asm__"}, ["Dir 4.2", "Dir 4.3"]),
    "浮動小数点": ({"float", "double"}, ["Dir 4.15", "Rule 14.1"]),
    "共用体": ({"union"}, ["Rule 6.3", "Rule 19.3"]),
    "整数の定数を作るマクロ": (
        {f"{sign}INT{size}_C" for sign in ("", "U") for size in ("8", "16", "32", "64", "MAX")},
        ["Rule 7.5"],
    ),
    "配置の境界の指定": ({"_Alignas", "alignas"}, ["Rule 8.15", "Rule 8.16", "Rule 8.17"]),
    "tgmath.h": ({"tgmath.h"}, ["Rule 21.22", "Rule 21.23"]),
    "C の標準のスレッド": ({"threads.h"}, ["Rule 21.26", *(f"Rule 22.{n}" for n in range(11, 21))]),
    "型ごとの選択": ({"_Generic"}, [f"Rule 23.{n}" for n in range(1, 9)]),
}
# 検査の範囲（docs/standard/03-coding.md「MISRA C の扱い」）と、生成する C のひな形
# MISRA C の検査は、流れている間だけ、同じフォルダに *.dump を置く。同時に流れるので、読まない
C_SUFFIXES = {".c", ".h", ".j2"}
MISRA_SCOPE = ["bsw", "ecu_a", "ecu_b", "tools/vecugen/templates"]


def misra_code() -> str:
    """範囲の C を、コメントを消してつなげたもの。"""
    files = [
        path
        for part in MISRA_SCOPE
        for path in sorted((ROOT / part).rglob("*.*"))
        if path.suffix in C_SUFFIXES
    ]
    assert files
    return "\n".join(
        re.sub(r"/\*.*?\*/", "", path.read_text(encoding="utf-8"), flags=re.DOTALL) for path in files
    )


# 8進の定数。cppcheck は、010U のように文字の付いたものを見つけない
OCTAL = r"(?<![\w.])0[0-7]+[uUlL]*\b(?!\.)"


@pytest.mark.parametrize("code", ["x = 010U;", "x = 010;", "Use(0600UL);", "#define MODE (0600U)"])
def test_octal_constant_is_found(code: str) -> None:
    assert re.search(OCTAL, code)


@pytest.mark.parametrize(
    "code", ["x = 0U;", "x = 0x10U;", "x = 100U;", "x = 1.05;", "x = 0.07;", "Name_010 = 1U;"]
)
def test_other_numbers_are_not_octal(code: str) -> None:
    assert not re.search(OCTAL, code)


def test_no_octal_constant_in_the_code() -> None:
    assert re.findall(OCTAL, misra_code()) == []


# コンパイラーは、同じ機能を、前後に __ の付いた名前でも書ける
OTHER_SPELLINGS = [
    ("戻らない関数の宣言", "static void Stop(void) __attribute__((noreturn));"),
    ("戻らない関数の宣言", "static void Stop(void) __attribute__((__noreturn__));"),
    ("ビットフィールド", "    uint32_t ready : 1;"),
    ("ビットフィールド", "    uint32_t ready : 1, failed : 1;"),
    ("ビットフィールド", "    uint32_t : 4;"),
    ("ビットフィールド", "    uint32_t ready : (WIDTH + 1U);"),
    ("大きさを書いた配列の引数", "void Set(uint8_t key[static 16]);"),
    ("大きさを書いた配列の引数", "void Set(uint8_t id, const uint8_t key[KEY_LENGTH]);"),
    ("大きさを書いた配列の引数", "void Set(uint8_t key[16], uint8_t id);"),
    ("ファイルの関数と動的なメモリー", 'file = fopen(path, "r");'),
    ("ファイルの関数と動的なメモリー", "data = malloc(length);"),
]


@pytest.mark.parametrize(("feature", "code"), OTHER_SPELLINGS)
def test_other_spellings_are_found(feature: str, code: str) -> None:
    assert re.search(UNUSED[feature][0], code, re.MULTILINE)


def test_work_files_of_the_checker_are_not_read(monkeypatch: pytest.MonkeyPatch, tmp_path: Path) -> None:
    for name in ("Part.c", "Part.h", "Part.c.j2", "Part.c.1.dump"):
        (tmp_path / name).write_text(name, encoding="utf-8")
    monkeypatch.setattr("test_standard_mapping.MISRA_SCOPE", [str(tmp_path)])
    assert misra_code().split() == ["Part.c", "Part.c.j2", "Part.h"]


@pytest.mark.parametrize("feature", UNUSED)
def test_feature_said_to_be_unused_is_not_in_the_code(feature: str) -> None:
    """使い始めたら落ちる。そのときは、下の決まりの判定を付け直す。"""
    assert re.findall(UNUSED[feature][0], misra_code(), re.MULTILINE) == []


def banned_in_product() -> set[str]:
    """製品の C で、1つの例外もなく断る言葉とヘッダー。"""
    groups = yaml.safe_load((ROOT / "config/c_banned.yaml").read_text(encoding="utf-8"))["groups"]
    return {
        name
        for group in groups
        if all(file.startswith("tests/") for file in group.get("allowed") or {})
        for name in [*group.get("words", []), *group.get("headers", [])]
    }


@pytest.mark.parametrize("feature", BANNED)
def test_feature_said_to_be_banned_is_refused(feature: str) -> None:
    """断る表から消すと落ちる。そのときは、下の決まりの判定を付け直す。"""
    assert BANNED[feature][0] - banned_in_product() == set()


def test_reason_names_the_check_that_looks() -> None:
    """根拠をたどった人が、実際に見ている検査に着く。"""
    reason = {row["番号"]: row["満たし方・理由"] for row in read(FOLDER / "misra-c.csv")}
    groups = [
        (UNUSED, "tests/docs/test_standard_mapping.py"),
        (BANNED, "tools/c_rules.py が、毎回断る。一覧は config/c_banned.yaml"),
    ]
    for features, check in groups:
        numbers = [number for _, rules in features.values() for number in rules]
        assert [number for number in numbers if check not in reason[number]] == []


def test_unused_feature_rule_is_the_same() -> None:
    """使っていない機能の、使い方の決まりは「対象外」。機能そのものを禁じる決まりは「対象外」にしない。"""
    verdict = {
        row["番号"]: row["判定"] for name in ("misra-c", "cert-c") for row in read(FOLDER / f"{name}.csv")
    }
    usage = {number for _, numbers in [*UNUSED.values(), *BANNED.values()] for number in numbers}
    assert {number for number in usage if verdict[number] != "対象外"} == set()
    assert {n for n, v in verdict.items() if n.startswith(("Rule", "Dir")) and v == "対象外"} == usage
    ban = {
        "Rule 15.1",
        "Rule 18.8",
        "Rule 19.2",
        "Rule 21.3",
        "Rule 21.21",
        "Rule 21.24",
        "ENV33-C",
        "MSC30-C",
    }
    assert {number for number in ban if verdict[number] == "対象外"} == set()


@pytest.mark.parametrize(
    "name, number, words",
    [
        # CAN の口の名前は、ないと既定の値で起動する（ほかの2つの環境変数と違う）
        ("cert-c", "ENV04-C", ["vcan0"]),
        # 「評価を行う」要求のうち、同じ「対象外」の番号を引く（「足りない」の番号は引かない）
        ("iso-26262", "2-6.4.12", ["RQ-06-26", "RQ-06-27"]),
        # 対象外にする理由と、別の行で「足りない」とした点のつながり
        ("iso-26262", "6-7.4.11", ["9-7.4"]),
        # 設計の部品へたどる表がある
        ("iso-26262", "8-6.4.3.2", ["部品と要求とテストの対応の表"]),
    ],
)
def test_reason_states_the_real_situation(name: str, number: str, words: list[str]) -> None:
    (row,) = [row for row in read(FOLDER / f"{name}.csv") if row["番号"] == number]
    assert [word for word in words if word not in row["満たし方・理由"]] == []
