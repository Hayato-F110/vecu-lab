"""サイバーセキュリティの目標（標準の 06 の CG）が、脅威・要求・攻撃の道筋と食い違わないことを確かめる。"""

import re

from test_safety_goals import requirements
from test_standard_mapping import ROOT, STANDARD, ids, paths, table, tara, treatments

GOALS = "サイバーセキュリティの目標（9章）"
REDUCED = "減らす"
PROTECTIONS = re.compile(r"SWR-0[1-4]\d")  # 通信の守り・鍵の更新・車速の要求
DOCKERFILE = ROOT / "docker/Dockerfile"
PLACES = {  # 決めた手順と条件 → 書く文書
    "## 脆弱性の扱い": "docs/standard/05-process.md",
    "## 最初に鍵を書く手順": "docs/standard/06-safety-and-security.md",
    "## 鍵を消す手順": "docs/standard/06-safety-and-security.md",
    "## サポートの終わり": "SECURITY.md",
}


def goals() -> dict[str, list[str]]:
    """ID → 目標・脅威・対策の要求・確かめる攻撃の道筋。番号は「〜」で縮めずに書く。"""
    return tara(GOALS, r"CG-\d{3}")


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
