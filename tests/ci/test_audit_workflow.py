""".github/workflows/audit.yml と tools/audit_image.sh のテスト（docs/test-plans/DTE-16.md の W-1〜W-8）。"""

import json
import os
import re
import subprocess
import sys
import tomllib
from pathlib import Path
from typing import Any

import pytest
import yaml

ROOT = Path(__file__).resolve().parents[2]
WORKFLOW = ROOT / ".github/workflows/audit.yml"
TRIVY = "https://github.com/aquasecurity/trivy/releases/download/v0.77.0/trivy_0.77.0_Linux-64bit.tar.gz"
TRIVY_SHA256 = "c9504e6ff8184b91e8e7266c84ad8538f76347f1e5488e07cb083855883cd9a6"

# uv 0.14.0（Linux の x86_64 用）の公式のハッシュ。版を上げるときは、一緒に直す
UV_SHA256 = "5ef099434875a9c9178db4c6d058b829f9b0619aaf9258ee38dec848acc216b9"
# docker/Dockerfile と同じ版の uv を使う
[UV_VERSION] = re.findall(r"astral-sh/uv:([\d.]+)@", (ROOT / "docker/Dockerfile").read_text(encoding="utf-8"))

# ジョブごとの、実行する行。完全に同じことを見る（中身が空・失敗を無視する書き方でも通る、を防ぐ）
COMMANDS = {
    "python": ["uv audit --locked"],
    "native": ["python3 tools/audit_native.py"],
    "image": [
        f"curl --fail --silent --show-error --location --retry 3 --output trivy.tar.gz {TRIVY}\n"
        f'echo "{TRIVY_SHA256}  trivy.tar.gz" | sha256sum --check --strict\n'
        'mkdir -p "$RUNNER_TEMP/trivy"\n'
        'tar -xzf trivy.tar.gz -C "$RUNNER_TEMP/trivy" trivy\n'
        'echo "$RUNNER_TEMP/trivy" >> "$GITHUB_PATH"\n',
        "docker compose build dev",
        "sh tools/audit_image.sh vecu-lab-dev",
    ],
}


@pytest.fixture(scope="module")
def workflow() -> dict[Any, Any]:
    loaded = yaml.safe_load(WORKFLOW.read_text(encoding="utf-8"))
    assert isinstance(loaded, dict)
    return loaded


def test_w1_triggers(workflow: dict[Any, Any]) -> None:
    triggers = workflow[True]  # YAML 1.1 では on が真と読まれる
    assert set(triggers) == {"pull_request", "schedule", "workflow_dispatch"}
    assert triggers["pull_request"] is None  # 絞り込みなし
    # 毎週水曜 17:47（日本時間）。オーナーが決めた時刻
    assert triggers["schedule"] == [{"cron": "47 17 * * 3", "timezone": "Asia/Tokyo"}]


def test_w2_least_privilege(workflow: dict[Any, Any]) -> None:
    assert workflow["permissions"] == {"contents": "read"}
    text = WORKFLOW.read_text(encoding="utf-8")
    assert not re.search(r"secrets|github\.token|GITHUB_TOKEN", text)
    for job in workflow["jobs"].values():
        assert set(job) == {
            "runs-on",
            "timeout-minutes",
            "steps",
        }  # permissions・if・continue-on-error などがない
        assert job["runs-on"] == "ubuntu-24.04"
        for step in job["steps"]:
            if "uses" in step:
                assert re.fullmatch(r"(actions/checkout|astral-sh/setup-uv)@[0-9a-f]{40}", step["uses"])
            if step.get("uses", "").startswith("actions/checkout"):
                assert step["with"] == {"persist-credentials": False}
            if step.get("uses", "").startswith("astral-sh/setup-uv"):
                assert step["with"] == {
                    "version": UV_VERSION,
                    "checksum": UV_SHA256,
                    "python-version": "3.13",
                    "enable-cache": False,
                    "require-checksums": True,
                }


def test_w3_not_the_required_check(workflow: dict[Any, Any]) -> None:
    assert "ci-ok" not in workflow["jobs"]


def test_w4_commands_are_exact(workflow: dict[Any, Any]) -> None:
    jobs = workflow["jobs"]
    assert {name: [s["run"] for s in job["steps"] if "run" in s] for name, job in jobs.items()} == COMMANDS


def test_w5_failures_are_not_hidden(workflow: dict[Any, Any]) -> None:
    assert set(workflow) == {"name", True, "permissions", "concurrency", "defaults", "jobs"}
    # 途中で止めるのは、同じ PR の古い実行だけ。週1回と手での起動は止めない
    assert workflow["concurrency"] == {
        "group": "audit-${{ github.event_name == 'pull_request' && github.ref || github.run_id }}",
        "cancel-in-progress": "${{ github.event_name == 'pull_request' }}",
    }
    assert workflow["defaults"] == {"run": {"shell": "bash"}}  # 途中（パイプの前）の失敗も失敗にする
    for job in workflow["jobs"].values():
        for step in job["steps"]:
            assert set(step) <= {"name", "uses", "with", "run"}  # if・continue-on-error・env・shell がない


def test_w6_only_one_place_to_ignore() -> None:
    for pattern in (".trivyignore*", "trivy*.yaml", "trivy*.yml", "uv.toml"):
        assert list(ROOT.glob(pattern)) == []
    project = tomllib.loads((ROOT / "pyproject.toml").read_text(encoding="utf-8"))
    assert "audit" not in project["tool"].get("uv", {})


# ---- W-4・W-7：tools/audit_image.sh。Trivy の代わりに、決めた結果を書く偽物を使う ----

FAKE_TRIVY = """#!/bin/sh
echo "$*" >> "$FAKE/calls"
case "$*" in
  *--format*)
    [ -f "$FAKE/report.json" ] || exit "$FAKE_REPORT_EXIT"
    while [ "$1" != --output ]; do shift; done
    cp "$FAKE/report.json" "$2"
    exit "$FAKE_REPORT_EXIT" ;;
esac
exit "$FAKE_GATE_EXIT"
"""


def vulnerability(number: int, severity: str, fixed: str = "") -> dict[str, str]:
    """Trivy の結果の1件。直した版がないときは、FixedVersion の欄がなく、Status が fixed でない。"""
    found = {
        "VulnerabilityID": f"CVE-{number}",
        "Severity": severity,
        "PkgName": f"lib{number}",
        "InstalledVersion": f"{number}.0",
        "Status": "fixed" if fixed else "affected",
    }
    return found | ({"FixedVersion": fixed} if fixed else {})


FOUND = [
    vulnerability(1, "CRITICAL"),
    vulnerability(2, "HIGH"),
    vulnerability(3, "HIGH"),
    vulnerability(4, "LOW", fixed="4.1"),
]


def report(packages: int, found: list[dict[str, str]] = FOUND) -> str:
    os_part = {"Class": "os-pkgs", "Packages": [{"Name": "x"}] * packages, "Vulnerabilities": found}
    return json.dumps({"Results": [os_part, {"Class": "lang-pkgs", "Packages": [{"Name": "y"}]}]})


def audit_image(
    folder: Path, content: str | None, report_exit: int = 0, gate_exit: int = 0
) -> tuple[int, str, list[str]]:
    trivy = folder / "trivy"
    trivy.write_text(FAKE_TRIVY, encoding="utf-8", newline="\n")
    trivy.chmod(0o755)
    # Windows の python3 は、入っていないと店の入口が開くだけなので、このテストの Python を使わせる
    python3 = folder / "python3"
    python3.write_text(
        f'#!/bin/sh\nexec "{Path(sys.executable).as_posix()}" "$@"\n', encoding="utf-8", newline="\n"
    )
    python3.chmod(0o755)
    if content is not None:
        (folder / "report.json").write_text(content, encoding="utf-8")
    env = os.environ | {
        "PATH": f"{folder}{os.pathsep}{os.environ['PATH']}",
        "FAKE": str(folder),
        "FAKE_REPORT_EXIT": str(report_exit),
        "FAKE_GATE_EXIT": str(gate_exit),
        "GITHUB_STEP_SUMMARY": str(folder / "summary.md"),
    }
    done = subprocess.run(
        ["sh", "tools/audit_image.sh", "vecu-lab-dev"], cwd=ROOT, env=env, capture_output=True, timeout=60
    )
    calls = folder / "calls"
    return (
        done.returncode,
        (done.stdout + done.stderr).decode("utf-8", errors="replace"),
        calls.read_text(encoding="utf-8").splitlines() if calls.exists() else [],
    )


def test_w4_trivy_options_are_exact(tmp_path: Path) -> None:
    code, _, calls = audit_image(tmp_path, report(3))
    assert code == 0
    assert calls[-1] == (
        "image --scanners vuln --severity HIGH,CRITICAL --ignore-unfixed --exit-code 1 vecu-lab-dev"
    )
    assert calls[0].startswith("image --scanners vuln --format json --list-all-pkgs --output ")
    assert calls[0].endswith(" vecu-lab-dev")


def test_w4_vulnerability_fails(tmp_path: Path) -> None:
    code, _, calls = audit_image(tmp_path, report(3), gate_exit=1)
    assert code != 0
    assert len(calls) == 2


def test_w7_packages_and_counts_are_shown(tmp_path: Path) -> None:
    code, output, _ = audit_image(tmp_path, report(3))
    assert code == 0
    for text in (output, (tmp_path / "summary.md").read_text(encoding="utf-8")):
        assert "OS の部品 3 個" in text
        assert "CRITICAL 1 件・HIGH 2 件" in text


def shown(tmp_path: Path, found: list[dict[str, str]]) -> str:
    """画面と、実行のまとめのページの両方に出た文。"""
    code, output, _ = audit_image(tmp_path, report(3, found))
    assert code == 0
    summary = (tmp_path / "summary.md").read_text(encoding="utf-8")
    assert summary.strip() in output.replace("\r\n", "\n")
    return summary


def test_w8_waiting_for_a_fix(tmp_path: Path) -> None:
    text = shown(tmp_path, FOUND)
    assert "判定：直した版待ち" in text
    assert "CRITICAL CVE-1：lib1 1.0（直した版待ち）" in text
    # HIGH で直した版がないものは、多いので件数だけ。LOW は判定に使わない
    for name in ("CVE-2", "CVE-3", "CVE-4"):
        assert name not in text


def test_w8_fix_exists(tmp_path: Path) -> None:
    text = shown(
        tmp_path, [*FOUND, vulnerability(5, "HIGH", fixed="5.1"), vulnerability(6, "CRITICAL", "6.1")]
    )
    assert "判定：直す（直した版があるもの 2 件）" in text
    assert "HIGH CVE-5：lib5 5.0（直した版 5.1）" in text
    assert "CRITICAL CVE-6：lib6 6.0（直した版 6.1）" in text
    assert "CRITICAL CVE-1：lib1 1.0（直した版待ち）" in text


def test_w8_nothing_serious(tmp_path: Path) -> None:
    text = shown(tmp_path, [vulnerability(4, "LOW", fixed="4.1")])
    assert "判定：重大なものはない" in text


def test_w8_same_vulnerability_in_two_places_is_shown_once(tmp_path: Path) -> None:
    text = shown(tmp_path, [vulnerability(1, "CRITICAL"), vulnerability(1, "CRITICAL")])
    assert text.count("CVE-1：") == 1


@pytest.mark.parametrize(
    ("content", "report_exit"),
    [
        pytest.param(report(0), 0, id="OS の部品が0個"),
        pytest.param('{"Results": []}', 0, id="結果が空"),
        pytest.param("{}", 0, id="結果の欄がない"),
        pytest.param("", 0, id="空のファイル"),
        pytest.param(None, 0, id="結果のファイルがない"),
        pytest.param(report(3), 1, id="Trivy の失敗"),
        pytest.param(report(3, [{"Severity": "HIGH"}]), 0, id="番号のない脆弱性"),
        pytest.param(
            report(3, [{k: v for k, v in FOUND[0].items() if k != "Status"}]),
            0,
            id="直した版の有無が分からない",
        ),
    ],
)
def test_w7_not_examined_fails(tmp_path: Path, content: str | None, report_exit: int) -> None:
    code, _, calls = audit_image(tmp_path, content, report_exit=report_exit)
    assert code != 0
    assert len(calls) == 1  # Trivy まで動いて、その結果で止まった
