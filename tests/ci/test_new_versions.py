"""tools/new_versions.py と versions.yml のテスト（docs/test-plans/DTE-43.md の番号）。

公式のリポジトリの代わりに偽の答えを使う。外で新しい版が出ても、このテストの結果は変わらない。
"""

import importlib.util
import re
import subprocess
from collections.abc import Callable
from pathlib import Path
from typing import Any

import pytest
import yaml

ROOT = Path(__file__).resolve().parents[2]
SPEC = importlib.util.spec_from_file_location("new_versions", ROOT / "tools/new_versions.py")
assert SPEC and SPEC.loader
versions = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(versions)

DOCKERFILE = (ROOT / "docker/Dockerfile").read_text(encoding="utf-8")
WOLFSSL = "https://github.com/wolfSSL/wolfssl.git"
UNITY = "https://github.com/ThrowTheSwitch/Unity.git"
FREERTOS = "https://github.com/FreeRTOS/FreeRTOS-Kernel.git"
NOT_CHECKED = 2  # 終わりの番号：調べられなかった
# 安定版のほかに、試作の版や、別の系統の版も混ざっている。どれも実物にある形
TAGS = {
    WOLFSSL: ["v5.9.4-stable", "v5.9.6-stable", "wolfEntropyv7.0.0-CHKIN", "WCv6.0.0-RC1"],
    UNITY: ["v2.6.1", "v2.7.0", "v2.8.0_RC1"],
    FREERTOS: ["V11.3.2", "V11.3.3", "V202110.00-SMP", "V12.0.0-rc1", "V12.0.0-LTS-Patch-1"],
}
Run = Callable[..., tuple[int, str]]


@pytest.fixture
def run(monkeypatch: pytest.MonkeyPatch, tmp_path: Path, capsys: pytest.CaptureFixture[str]) -> Run:
    def run_(
        changes: dict[str, list[str] | Exception] | None = None, dockerfile: str = DOCKERFILE
    ) -> tuple[int, str]:
        answers = TAGS | (changes or {})

        def fake(command: list[str], **options: Any) -> subprocess.CompletedProcess[str]:
            assert command[:-1] == ["git", "ls-remote", "--tags", "--refs"]
            assert options["check"] is True
            assert options["timeout"] > 0
            answer = answers[command[-1]]
            if isinstance(answer, Exception):
                raise answer
            text = "".join(f"{'0' * 40}\trefs/tags/{tag}\n" for tag in answer)
            return subprocess.CompletedProcess(command, 0, text, "")

        monkeypatch.setattr(subprocess, "run", fake)
        file = tmp_path / "Dockerfile"
        file.write_text(dockerfile, encoding="utf-8")
        monkeypatch.setenv("GITHUB_STEP_SUMMARY", str(tmp_path / "summary.md"))
        code = versions.main(["--dockerfile", str(file)])
        captured = capsys.readouterr()
        return code, captured.out + captured.err

    return run_


def test_v1_no_new_version_is_green(run: Run) -> None:
    code, output = run()
    assert code == 0
    for text in ("wolfssl：v5.9.6-stable", "Unity：v2.7.0", "FreeRTOS-Kernel：V11.3.3"):
        assert text in output


@pytest.mark.parametrize(
    ("url", "tag", "old"),
    [
        pytest.param(WOLFSSL, "v5.9.10-stable", "v5.9.6-stable", id="桁が増える"),
        pytest.param(WOLFSSL, "v6.0.0-stable", "v5.9.6-stable", id="大きい版"),
        pytest.param(UNITY, "v2.7.1", "v2.7.0", id="Unity"),
        pytest.param(FREERTOS, "V11.4.0", "V11.3.3", id="FreeRTOS"),
    ],
)
def test_v2_new_version_is_red_and_shown(run: Run, tmp_path: Path, url: str, tag: str, old: str) -> None:
    code, output = run({url: [tag, *TAGS[url]]})  # 並び順に頼らないよう、先頭に置く
    assert code == 1
    summary = (tmp_path / "summary.md").read_text(encoding="utf-8")
    for text in (output, summary):
        assert tag in text
        assert old in text
        assert f"{url.removesuffix('.git')}/releases" in text
        assert "07-code-origin.md" in text  # 上げ方の手順


def test_v3_only_the_latest_is_shown(run: Run) -> None:
    code, output = run({UNITY: [*TAGS[UNITY], "v2.7.1", "v2.10.0", "v2.9.0"]})
    assert code == 1
    assert "v2.10.0" in output
    assert "v2.9.0" not in output


def test_v4_all_parts_are_shown_at_once(run: Run) -> None:
    code, output = run({WOLFSSL: ["v5.9.6-stable", "v6.0.0-stable"], FREERTOS: ["V11.3.3", "V12.0.0"]})
    assert code == 1
    assert "v6.0.0-stable" in output
    assert "V12.0.0" in output


@pytest.mark.parametrize(
    "changes",
    [
        pytest.param({UNITY: []}, id="タグが0件"),
        pytest.param({UNITY: ["v2.8.0"]}, id="今の版がタグにない"),
        pytest.param({UNITY: subprocess.CalledProcessError(128, "git")}, id="git の失敗"),
        pytest.param({UNITY: subprocess.TimeoutExpired("git", 60)}, id="時間切れ"),
        pytest.param({UNITY: FileNotFoundError("git")}, id="git がない"),
    ],
)
def test_v5_not_examined_is_not_green(run: Run, changes: dict[str, Any]) -> None:
    code, output = run(changes)
    assert code == NOT_CHECKED
    assert "調べられない" in output


def test_v5_reason_from_git_is_shown(run: Run) -> None:
    """通信の失敗か、場所が変わったのかを、記録だけで見分けられるように。"""
    reason = "fatal: Could not resolve host: github.com"
    code, output = run({UNITY: subprocess.CalledProcessError(128, "git", stderr=f"{reason}\n")})
    assert code == NOT_CHECKED
    assert reason in output


def test_v5_other_parts_are_still_shown(run: Run) -> None:
    """1つが調べられなくても、ほかの部品の新しい版は知らせる。"""
    code, output = run({WOLFSSL: subprocess.TimeoutExpired("git", 60), FREERTOS: ["V11.3.3", "V11.4.0"]})
    assert code == NOT_CHECKED
    assert "V11.4.0" in output


@pytest.mark.parametrize(
    "dockerfile",
    [
        pytest.param("FROM debian\n", id="部品が0個"),
        pytest.param(DOCKERFILE.replace("--branch v2.7.0 ", ""), id="版の名前がない"),
        pytest.param(DOCKERFILE.replace("--branch v2.7.0 ", "--branch main "), id="版の名前が枝"),
        pytest.param(DOCKERFILE.replace("ThrowTheSwitch/Unity", "x/new"), id="タグの形を決めていない部品"),
        pytest.param(DOCKERFILE + "RUN git clone git@github.com:x/b.git /src/b\n", id="読めない clone"),
        pytest.param(
            DOCKERFILE.replace(
                "# Unity：", f"RUN git clone --depth 1 --branch v2.6.1 {UNITY} /src/old\n# Unity："
            ),
            id="同じ部品が2回（古い版が先）",
        ),
    ],
)
def test_v6_unreadable_dockerfile_is_not_green(run: Run, dockerfile: str) -> None:
    code, output = run(dockerfile=dockerfile)
    assert code == NOT_CHECKED
    assert "調べられない" in output


def test_v6_clone_split_over_lines_is_examined(run: Run) -> None:
    split = DOCKERFILE.replace(
        "git clone --depth 1 --branch v2.7.0", "git \\\n clone --depth 1 --branch v2.7.0"
    )
    assert split != DOCKERFILE
    code, output = run({UNITY: ["v2.7.0", "v2.8.0"]}, dockerfile=split)
    assert code == 1
    assert "v2.8.0" in output


# ---- versions.yml ----


def test_v7_workflow_runs_weekly_with_read_only_permission() -> None:
    text = (ROOT / ".github/workflows/versions.yml").read_text(encoding="utf-8")
    workflow = yaml.safe_load(text)
    assert set(workflow) == {"name", True, "permissions", "jobs"}  # YAML 1.1 では on が真と読まれる
    # PR では動かさない。新しい版が出ただけで、PR を止めないため
    assert workflow[True] == {
        "schedule": [{"cron": "23 13 * * 4", "timezone": "Asia/Tokyo"}],
        "workflow_dispatch": None,
    }
    assert workflow["permissions"] == {"contents": "read"}
    assert not re.search(r"secrets|github\.token|GITHUB_TOKEN", text)
    [job] = workflow["jobs"].values()
    assert set(job) == {"runs-on", "timeout-minutes", "steps"}
    checkout, check = job["steps"]
    assert re.fullmatch(r"actions/checkout@[0-9a-f]{40}", checkout["uses"])
    assert checkout["with"] == {"persist-credentials": False}
    assert set(check) == {"name", "run"}
    assert check["run"] == "python3 tools/new_versions.py"
