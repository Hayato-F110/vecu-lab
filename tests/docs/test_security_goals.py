"""サイバーセキュリティの目標（標準の 06 の CG）が、脅威・要求・攻撃の道筋と食い違わないことを確かめる。"""

import re

import test_standard_mapping
from test_safety_goals import requirements
from test_standard_mapping import (
    IMPACT,
    RISK,
    ROOT,
    SIDES,
    STANDARD,
    ids,
    impacts,
    paths,
    risks,
    scores,
    table,
    tara,
    treatments,
)

GOALS = "サイバーセキュリティの目標（9章）"
REDUCED = "減らす"
REMAINING = "対策のあとの値と、受け入れた人（15.8・15.9）"
NOT_STOPPED = re.compile(r"^なし|防げない|断れない")  # 断るテストの欄が、こうなら残る道筋
ACCEPTABLE = 2  # 受け入れてよい線
DECIDED = r"まだ|(受け入れない（DTE-\d+）。)?オーナー、\d{4}-\d{2}-\d{2}"  # 線を超えるもの
PROTECTIONS = re.compile(r"SWR-0[1-4]\d")  # 通信の守り・鍵の更新・車速の要求
DOCKERFILE = ROOT / "docker/Dockerfile"
PLACES = {  # 決めた手順と条件 → 書く文書
    "## 脆弱性の扱い": "docs/standard/05-process.md",
    "## 最初に鍵を書く手順": "docs/standard/10-key-procedures.md",
    "## 鍵を消す手順": "docs/standard/10-key-procedures.md",
    "## サポートの終わり": "SECURITY.md",
}


def goals() -> dict[str, list[str]]:
    """ID → 目標・脅威・対策の要求・確かめる攻撃の道筋。番号は「〜」で縮めずに書く。"""
    return tara(GOALS, r"CG-\d{3}")


def remaining() -> list[list[str]]:
    """対策のあとに残る道筋。1つの脅威に、道筋の数だけ行がある。"""
    text = (STANDARD / "06-safety-and-security.md").read_text(encoding="utf-8")
    return table(text.partition(f"### {REMAINING}")[2].partition("\n### ")[0], r"TS-\d{3}")


def test_every_path_that_is_not_stopped_remains() -> None:
    """断るテストがない・防げない道筋は、全部、残る道筋にある。残らない脅威は「なし」が1行だけ。"""
    rows = remaining()
    assert {row[0] for row in rows} == set(treatments())
    written = sorted((row[1], row[0]) for row in rows if row[1] != "なし")
    not_stopped = {(path, cells[0]) for path, cells in paths().items() if NOT_STOPPED.search(cells[-1])}
    assert not_stopped <= set(written)
    assert len(written) == len(set(written))
    assert all(paths()[path][0] == threat for path, threat in written)
    for threat in (row[0] for row in rows if row[1] == "なし"):
        assert [row[0] for row in rows].count(threat) == 1, threat


def test_remaining_risk_follows_the_path() -> None:
    """対策のあとの値が、残る道筋のしやすさと影響から決まり、受け入れた人と日がある。"""
    for threat, path, impact, ease, value, reason, accepted in remaining():
        assert ease == ("とても低い" if path == "なし" else scores()[path][6]), path
        assert IMPACT.index(impact) <= IMPACT.index(risks()[threat][0]), path
        assert int(value) == RISK[impact][ease], path
        assert reason, path
        wanted = "線より下" if int(value) <= ACCEPTABLE else DECIDED
        assert re.fullmatch(wanted, accepted), path


def test_numbers_in_other_documents_follow_the_tables() -> None:
    """計画と対応表に書いた数が、06 の表と同じ。"""
    worst = [name for name, cells in risks().items() if int(cells[-1]) == max(RISK[IMPACT[-1]].values())]
    plan = (STANDARD / "08-security-plan.md").read_text(encoding="utf-8")
    short = "・".join([worst[0], *(name.removeprefix("TS-") for name in worst[1:])])
    assert f"{len(worst)}つある（{short}）" in plan
    reasons = {
        row["番号"]: row["満たし方・理由"]
        for row in test_standard_mapping.read(test_standard_mapping.FOLDER / "iso-sae-21434.csv")
    }
    assert f"いちばん高い脅威が{len(worst)}つある" in reasons["RQ-06-24"]
    over = [row[-1] for row in remaining() if int(row[4]) > ACCEPTABLE]
    refused = [who for who in over if who.startswith("受け入れない")]
    taken = len(over) - len(refused)
    counts = f"線を超える{len(over)}件のうち、{taken}件は受け入れ、{len(refused)}件は受け入れない"
    assert counts in reasons["RQ-08-07"]


def test_basis_shows_how_each_value_was_calculated() -> None:
    """計算の根拠の表が、点数・損害・値の表と同じ。"""
    basis = tara("値の計算の根拠", r"AP-\d{3}")
    left = {row[1]: row for row in remaining() if row[1] != "なし"}
    assert basis.keys() == left.keys()
    for path, (total, ease, damage, value) in basis.items():
        threat, _, impact, _, risk, *_ = left[path]
        *five, points, wanted, _ = scores()[path]
        assert (total, ease) == (f"{' ＋ '.join(five)} ＝ {points}", wanted), path
        name = damage[:6]
        assert name in ids(test_standard_mapping.threats()[threat][-1], "DS"), path
        *four, worst, _ = impacts()[name]
        heavy = "・".join(side for side, level in zip(SIDES, four, strict=True) if level == worst)
        assert damage == f"{name}（{heavy}が「{impact}」）", path
        assert worst == impact, path
        assert value == f"{impact} × {ease} ＝ {risk}", path


def test_every_reduced_threat_has_one_goal() -> None:
    """減らすと決めた脅威には、目標がちょうど1つある。受け入れた脅威には、ない。"""
    written = [threat for cells in goals().values() for threat in sorted(ids(cells[1], "TS"))]
    assert sorted(written) == sorted(name for name, cells in treatments().items() if cells[0] == REDUCED)


def test_goal_has_the_requirements_of_its_threats() -> None:
    for name, (_, threats, written, _) in goals().items():
        wanted = set().union(*(ids(treatments()[threat][1], "SWR") for threat in ids(threats, "TS")))
        assert ids(written, "SWR") == wanted, name


def test_goal_has_the_attack_paths_of_its_threats() -> None:
    for name, (_, threats, _, attacks) in goals().items():
        wanted = {path for path, cells in paths().items() if cells[0] in ids(threats, "TS")}
        assert ids(attacks, "AP") == wanted, name


def test_decided_procedures_are_written() -> None:
    missing = [
        head for head, name in PLACES.items() if f"\n{head}" not in (ROOT / name).read_text(encoding="utf-8")
    ]
    assert missing == []


def test_review_covers_every_threat_and_requirement() -> None:
    """突き合わせの記録に全部の脅威があり、脅威につながらない要求には理由がある。"""
    text = (ROOT / "docs/reviews/security-trace.md").read_text(encoding="utf-8")
    assert ids(text, "TS") == set(treatments())
    treated = set().union(*(ids(cells[1], "SWR") for cells in treatments().values()))
    protections = {name for name in requirements() if PROTECTIONS.fullmatch(name)}
    reasons = text.partition("## 脅威につながらない")[2].partition("\n## ")[0]
    assert protections - treated == ids(reasons, "SWR")


def test_every_apt_tool_has_its_version() -> None:
    """Dockerfile の apt で入れる道具が、版の一覧に全部ある。"""
    lines = re.findall(r"--no-install-recommends(.+?)&&", DOCKERFILE.read_text(encoding="utf-8"), re.DOTALL)
    wanted = {name.partition("=")[0] for line in lines for name in re.findall(r"[a-z][\w.=+*-]+", line)}
    listed = (ROOT / "docs/tool-versions.md").read_text(encoding="utf-8")
    names = {cells[0].replace("gcc-14", "gcc") for cells in table(listed, r"[a-z][\w-]+")}
    assert wanted == names


def test_goal_ids_are_explained() -> None:
    assert "| `CG-001` |" in (STANDARD / "05-process.md").read_text(encoding="utf-8")


def drawn(name: str) -> list[str]:
    """図の、矢印か箱がある行。"""
    text = (ROOT / f"docs/diagrams/{name}.mmd").read_text(encoding="utf-8")
    return [line for line in text.splitlines() if '["' in line]


def one(lines: list[str], words: str) -> str:
    """この言葉がある、ただ1つの行。"""
    (found,) = [line for line in lines if words in line]
    return found


def test_goal_diagram_matches_the_table() -> None:
    """目標の図の、脅威と要求の数が、表と同じ。目標のない脅威は、受け入れたもの。"""
    lines = drawn("security-goals")
    assert len(lines) == len(goals()) + 1
    for name, (_, threats, requirements_, _) in goals().items():
        line = one(lines, f'["{name}<br/>')
        assert ids(line, "TS") == ids(threats, "TS"), name
        assert f"要求 {len(ids(requirements_, 'SWR'))}件" in line, name
    accepted = {name for name, cells in treatments().items() if cells[0] != REDUCED}
    assert ids(one(lines, "目標なし"), "TS") == accepted


def test_remaining_risk_diagram_matches_the_table() -> None:
    """残るリスクの図の、受け入れた道筋・受け入れない道筋と作業項目・線より下の脅威が、表と同じ。"""
    lines = drawn("remaining-risk")
    over = {row[1]: row[-1] for row in remaining() if int(row[4]) > ACCEPTABLE}
    refused: dict[str, set[str]] = {}
    for path, decision in over.items():
        if found := re.match(r"受け入れない（(DTE-\d+)）", decision):
            refused.setdefault(found[1], set()).add(path)
    given = re.findall(r"(DTE-\d+)：([^<\"]+)", one(lines, "|受け入れない|"))
    assert {issue: ids(written, "AP") for issue, written in given} == refused
    assert ids(one(lines, "|受け入れる|"), "AP") == over.keys() - set().union(*refused.values())
    assert ids(one(lines, "|はい|"), "TS") == {row[0] for row in remaining() if int(row[4]) <= ACCEPTABLE}
    # 「残るリスク」の節の文も同じ。違うと、受け入れない道筋を、受け入れ済みと読んでしまう
    text = (STANDARD / "06-safety-and-security.md").read_text(encoding="utf-8")
    sentence = one(text.splitlines(), "**攻撃の道筋で、受け入れない")
    said = re.findall(r"（([^（）]*AP-[^（）]*)）は (DTE-\d+)", sentence)
    assert {issue: ids(written, "AP") for written, issue in said} == refused


def test_trace_diagram_matches_the_table() -> None:
    """突き合わせの図に、全部の脅威が1回ずつあり、「足りなかった」と「受け入れる」が表と同じ。"""
    lines = drawn("security-trace")
    text = (ROOT / "docs/reviews/security-trace.md").read_text(encoding="utf-8")
    rows = table(text, r"TS-\d{3} .+")
    written = [name for line in lines for name in sorted(ids(line, "TS"))]
    assert sorted(written) == sorted(row[0][:6] for row in rows)
    lacking = {row[0][:6] for row in rows if "足りなかった" in row[2]}
    assert ids(one(lines, "要求が足りなかった"), "TS") == lacking
    accepted = {row[0][:6] for row in rows if "受け入れる" in row[1]}
    assert ids(one(lines, "受け入れた"), "TS") == accepted
