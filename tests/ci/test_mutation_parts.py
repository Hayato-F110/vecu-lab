"""守りを外す確かめ（tests/mutation/mutate.py）を CI で分けて流しても、1つも抜けないことを確かめる。"""

import subprocess
from collections import Counter
from pathlib import Path
from typing import Any

import mutate
import pytest
import yaml

ROOT = Path(__file__).resolve().parents[2]
PART_COUNT = 9  # CI で同時に流す組の数
GUARD_PART_COUNT = 8  # そのうち、守りの確かめを分けた組の数


def job() -> dict[str, Any]:
    workflow = yaml.safe_load((ROOT / ".github/workflows/ci.yml").read_text(encoding="utf-8"))
    found: dict[str, Any] = workflow["jobs"]["mutation"]
    return found


def pairs(argument: str) -> Counter[tuple[str, str]]:
    """流すもの（区分、壊し方の名前）。何も壊さない版は、名前が空。"""
    return Counter((group, name) for group, names in mutate.selected(argument).items() for name in names)


def test_no_argument_runs_everything() -> None:
    names = {
        "guard": ["", *mutate.MUTANTS],
        "gen": ["", *mutate.GEN_MUTANTS],
        "os": [*mutate.OS_MUTANTS],
        "audit": ["", *mutate.AUDIT_MUTANTS],
        "fuzz": [*mutate.FUZZ_MUTANTS],
    }
    assert mutate.selected("") == names


def test_ci_parts_cover_everything_once() -> None:
    parts = [pairs(part) for part in job()["strategy"]["matrix"]["part"]]
    total = sum(parts, Counter())
    assert set(total) == set(pairs(""))
    # 2回流してよいのは、何も壊さない版だけ
    assert {pair for pair, count in total.items() if count > 1} == {("guard", "")}


def test_every_part_first_runs_the_unbroken_version() -> None:
    # 「壊さなければ通る」を見ないと、いつも落ちるテストでも合格になる
    for part in job()["strategy"]["matrix"]["part"]:
        group, names = next(iter(mutate.selected(part).items()))
        assert group in ("guard", "gen"), part
        assert names[0] == "", part


def test_generator_part_has_no_guards() -> None:
    # 生成器の確かめは長い。守りの確かめと同じ組に入れると、その組だけが20分に近づく
    parts = [[*mutate.selected(part)] for part in job()["strategy"]["matrix"]["part"]]
    assert len(parts) == PART_COUNT
    # 短い区分は、生成器の組に集める。守りの組に足すと、20分を超えて打ち切られた
    assert parts.count(["gen", "os", "audit", "fuzz"]) == 1
    assert sum("guard" in groups for groups in parts) == GUARD_PART_COUNT


def test_ci_gives_the_part_and_does_not_stop_early() -> None:
    assert job()["steps"][-1]["run"].endswith("tests/mutation/mutate.py ${{ matrix.part }}")
    assert job()["strategy"]["fail-fast"] is False


@pytest.mark.parametrize("argument", ["10/9", "0/9", "1/6", "all"])
def test_unknown_argument_is_rejected(argument: str) -> None:
    with pytest.raises(ValueError, match="知らない引数"):
        mutate.selected(argument)


def test_guard_parts_have_almost_the_same_number() -> None:
    sizes = [len(mutate.selected(part)["guard"]) for part in mutate.GUARD_PARTS]
    assert max(sizes) - min(sizes) <= 1


def test_warning_comes_before_the_job_is_cut_off() -> None:
    # 確かめの前に、イメージ作りなどで1分ほどかかる（18組を測って、最長66秒）。余りを見て2分とする
    preparation = 2 * 60
    limit = job()["timeout-minutes"] * 60
    assert mutate.SLOW_SECONDS + preparation <= limit * 0.8


@pytest.mark.parametrize(("over", "warned"), [(-1, False), (0, False), (1, True)])
def test_slow_part_is_warned(over: int, warned: bool) -> None:
    text = mutate.slow_warning("2/9", mutate.SLOW_SECONDS + over)
    assert text.startswith("::warning title=") is warned
    assert ("2/9" in text) is warned


def test_run_without_part_is_not_warned() -> None:
    # 手元で全部を流すと、いつも長い。CI の上限とは関係がない
    assert mutate.slow_warning("", mutate.SLOW_SECONDS * 10) == ""


@pytest.mark.parametrize(("result", "code"), [("落ちた", 0), ("通った", 1)])
def test_main_warns_and_keeps_the_result(
    result: str, code: int, monkeypatch: pytest.MonkeyPatch, capsys: pytest.CaptureFixture[str]
) -> None:
    """長くかかったら警告を出す。警告は、合否を変えない。"""
    label, nothing, _, expected = mutate.GROUPS["guard"]

    def fake(name: str, _work: Path) -> str:
        return result if name else "通った"

    times = iter([0.0, mutate.SLOW_SECONDS + 1.0])
    monkeypatch.setitem(mutate.GROUPS, "guard", (label, nothing, fake, expected))
    monkeypatch.setattr(mutate, "monotonic", lambda: next(times))
    monkeypatch.setattr("sys.argv", ["mutate.py", next(iter(mutate.GUARD_PARTS))])
    assert mutate.main() == code
    assert "\n::warning title=" in capsys.readouterr().out


@pytest.mark.parametrize("failing", ["cmake", "ctest", "python"])
@pytest.mark.parametrize("name", ["", next(iter(mutate.MUTANTS))])
def test_reason_is_kept_only_when_nothing_is_broken(
    monkeypatch: pytest.MonkeyPatch,
    capsys: pytest.CaptureFixture[str],
    tmp_path: Path,
    failing: str,
    name: str,
) -> None:
    """何も外さない版は落ちないはずなので、落ちたら理由が要る。壊した版の出力は、多すぎるので出さない。"""

    def run(command: tuple[str, ...], **_: object) -> subprocess.CompletedProcess[bytes]:
        code = 1 if command[0] == failing else 0
        return subprocess.CompletedProcess(command, code, "落ちた理由".encode(), b"stderr too")

    monkeypatch.setattr(mutate, "make_copy", lambda *_: "")
    monkeypatch.setattr(mutate.subprocess, "run", run)
    assert mutate.test_copy(name, tmp_path) in ("ビルドできない", "落ちた")
    out = capsys.readouterr().out
    assert ("落ちた理由" in out) == (name == "")
    assert ("stderr too" in out) == (name == "")
