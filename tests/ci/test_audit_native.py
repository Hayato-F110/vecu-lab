"""tools/audit_native.py のテスト（docs/test-plans/DTE-16.md の N-1〜N-9）。

OSV（公開の脆弱性のデータベース）の代わりに偽の答えを使う。外のデータで結果が変わらないようにするため。
"""

import datetime
import importlib.util
import io
import json
import re
import subprocess
import urllib.error
import urllib.request
from collections.abc import Callable
from pathlib import Path
from typing import Any

import pytest

ROOT = Path(__file__).resolve().parents[2]
SPEC = importlib.util.spec_from_file_location("audit_native", ROOT / "tools/audit_native.py")
assert SPEC and SPEC.loader
audit = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(audit)

WOLFSSL = "e45c9bb894c69176b7c1b8c45aa04fbe258a3370"
UNITY = "b6763fbd9cedfacaa89e2ad9fd00d615a234e355"
OLD_WOLFSSL = "3c5eead44904df64e6a5a1f4ebdce377d35a849a"  # 5.9.4。脆弱性があると分かっている
LIBRARY = Path("/opt/wolfssl/lib/libwolfssl.a")
TODAY = datetime.date(2026, 12, 23)
OK_OLD: dict[str, Any] = {OLD_WOLFSSL: {"vulns": [{"id": "CVE-2026-150191"}, {"id": "CVE-OLD"}]}}

Answer = Any  # 辞書などは JSON にして返す。バイト列はそのまま返す。例外は投げる


class FakeOsv:
    """番号ごとに決めた答えを返し、何を聞かれたかを記録する。決めていない番号は0件（空の {}）。"""

    def __init__(self, answers: dict[str, Answer]) -> None:
        self.answers = answers
        self.asked: list[dict[str, Any]] = []

    def __call__(self, request: urllib.request.Request, timeout: float) -> io.BytesIO:
        assert request.full_url == "https://api.osv.dev/v1/query"
        assert timeout > 0
        assert isinstance(request.data, bytes)
        body = json.loads(request.data)
        self.asked.append(body)
        answer = self.answers.get(body["commit"] + body.get("page_token", ""), {})
        if isinstance(answer, Exception):
            raise answer
        return io.BytesIO(answer if isinstance(answer, bytes) else json.dumps(answer).encode())


Run = Callable[..., tuple[int, str, FakeOsv]]


@pytest.fixture
def run(monkeypatch: pytest.MonkeyPatch, tmp_path: Path, capsys: pytest.CaptureFixture[str]) -> Run:
    def run_(
        answers: dict[str, Answer],
        ignore: str = "",
        dockerfile: str | None = None,
        today: datetime.date = TODAY,
    ) -> tuple[int, str, FakeOsv]:
        osv = FakeOsv(OK_OLD | answers)
        monkeypatch.setattr(urllib.request, "urlopen", osv)
        ignore_file = tmp_path / "ignore.toml"
        ignore_file.write_text(ignore, encoding="utf-8")
        docker = ROOT / "docker/Dockerfile"
        if dockerfile is not None:
            docker = tmp_path / "Dockerfile"
            docker.write_text(dockerfile, encoding="utf-8")
        code = audit.main(["--dockerfile", str(docker), "--ignore", str(ignore_file)], today=today)
        captured = capsys.readouterr()
        return code, captured.out + captured.err, osv

    return run_


def vulns(*names: str) -> dict[str, Any]:
    return {"vulns": [{"id": name} for name in names]}


def entry(**changes: str) -> str:
    """除外1件の TOML。値を空の文字にした項目は、書かない。"""
    fields = {"id": '"CVE-1"', "reason": '"使っていない機能のため"', "expires": "2026-12-24"} | changes
    return "[[ignore]]\n" + "".join(f"{k} = {v}\n" for k, v in fields.items() if v)


def clone(name: str = "a", sha: str = WOLFSSL, check: bool = True) -> str:
    text = f"RUN git clone --depth 1 --branch v1 https://github.com/x/{name}.git /src/{name}"
    return text + (f' \\\n && test "$(git -C /src/{name} rev-parse HEAD)" = {sha}\n' if check else "\n")


# ---- N-1・N-3・N-4：聞く番号と、赤・緑 ----


def test_n1_real_dockerfile_commits_are_asked(run: Run) -> None:
    code, _, osv = run({})
    assert code == 0
    assert all(set(body) == {"commit"} for body in osv.asked)
    assert sorted(body["commit"] for body in osv.asked) == sorted([WOLFSSL, UNITY, OLD_WOLFSSL])


@pytest.mark.parametrize("commit", [WOLFSSL, UNITY])
def test_n3_one_vulnerability_fails_and_is_shown(run: Run, commit: str) -> None:
    code, output, _ = run({commit: vulns("CVE-2099-1")})
    assert code != 0
    assert "CVE-2099-1" in output


def test_n4_no_vulnerability_passes(run: Run) -> None:
    code, _, _ = run({})
    assert code == 0


# ---- N-2：番号が読めない ----


@pytest.mark.parametrize(
    "dockerfile",
    [
        pytest.param(clone("a") + clone("b", check=False), id="番号の確認がない部品"),
        pytest.param(clone("a") + clone("b").replace("-C /src/b", "-C /src/a"), id="確認の流用"),
        pytest.param(clone("a", sha=WOLFSSL[:39]), id="39桁"),
        pytest.param(clone("a", sha=WOLFSSL[:12]), id="12桁"),
        pytest.param(clone("a", sha=WOLFSSL + "0"), id="41桁"),
        pytest.param("FROM debian\nRUN true\n", id="部品が0個"),
        pytest.param("", id="空のファイル"),
        pytest.param(clone("a") + "RUN curl -LO https://example.com/b.tar.gz\n", id="curl"),
        pytest.param(clone("a") + "RUN true && \\\n  wget https://example.com/b.tar.gz\n", id="wget"),
        pytest.param(clone("a") + "ADD https://example.com/b.tar.gz /src/\n", id="ADD"),
        pytest.param(clone("a") + "RUN git -C /src/b fetch https://github.com/x/b.git\n", id="git fetch"),
        pytest.param(clone("a") + "RUN git clone git@github.com:x/b.git /src/b\n", id="知らない書き方"),
        pytest.param(clone("a") + "RUN git clone https://github.com/x/b.git\n", id="置き場所のない clone"),
        pytest.param(clone("a").replace("--depth 1", "--recurse-submodules"), id="recurse-submodules"),
        pytest.param(clone("a").replace("--depth 1", "--recursive"), id="recursive"),
        pytest.param(clone("a") + "  ADD https://example.com/b.tar.gz /src/\n", id="字下げした ADD"),
        pytest.param(clone("a") + "ONBUILD ADD https://example.com/b.tar.gz /src/\n", id="ONBUILD ADD"),
        pytest.param(clone("a") + "RUN git -c a=b -C /src/b fetch https://x.com/b.git\n", id="git -c fetch"),
        pytest.param(clone("a") + "RUN git -C /src/b remote update\n", id="git remote update"),
        pytest.param(clone("a").rstrip() + " || true\n", id="確かめの失敗を無視"),
        pytest.param(clone("a").rstrip() + " ; make\n", id="確かめのあとが ;"),
        pytest.param(clone("a").rstrip() + " && make || true\n", id="ずっとあとで失敗を無視"),
        pytest.param(clone("a").replace("&& test", "; test"), id="確かめの前が ;"),
        pytest.param(clone("a").replace("--depth 1", "-c x=y"), id="知らない指定"),
    ],
)
def test_n2_unreadable_source_fails(run: Run, dockerfile: str) -> None:
    code, output, _ = run({}, dockerfile=dockerfile)
    assert code != 0
    assert "調べられない" in output


def test_n2_missing_dockerfile_fails(run: Run, tmp_path: Path) -> None:
    run({})
    assert (
        audit.main(["--dockerfile", str(tmp_path / "ない"), "--ignore", str(tmp_path / "ignore.toml")]) != 0
    )


def test_n2_same_form_with_check_passes(run: Run) -> None:
    code, _, osv = run({}, dockerfile="# curl はコメント\n" + clone("a") + clone("b", sha=UNITY))
    assert code == 0
    assert {"commit": UNITY} in osv.asked


# ---- N-5・N-6：除外 ----


@pytest.mark.parametrize(
    ("today", "passes"),
    [
        ("2026-12-22", True),
        ("2026-12-23", True),
        ("2026-12-24", False),
        ("2026-12-25", False),
        ("2027-12-24", False),
    ],
)
def test_n5_ignore_works_until_the_day_before_expiry(run: Run, today: str, passes: bool) -> None:
    code, _, _ = run({WOLFSSL: vulns("CVE-1")}, ignore=entry(), today=datetime.date.fromisoformat(today))
    assert (code == 0) is passes


@pytest.mark.parametrize(
    "ignore",
    [
        pytest.param(entry(id=""), id="番号がない"),
        pytest.param(entry(reason=""), id="理由がない"),
        pytest.param(entry(expires=""), id="期限がない"),
        pytest.param(entry(id='""'), id="空の番号"),
        pytest.param(entry(reason='"  "'), id="空白だけの理由"),
        pytest.param(entry(expires='"2026-12-24"'), id="文字の期限"),
        pytest.param(entry(expires="2026-12-24T00:00:00"), id="時刻つきの期限"),
        pytest.param(entry(expires="2027-06-22"), id="181日先の期限"),
        pytest.param(entry(expires="9999-12-31"), id="ずっと先の期限"),
        pytest.param(entry(extra="1"), id="知らない項目"),
        pytest.param(entry() + entry(), id="同じ番号が2つ"),
        pytest.param('ignored = ["CVE-1"]\n', id="知らない書き方"),
        pytest.param("[[ignore\n", id="TOML でない"),
    ],
)
def test_n6_broken_ignore_fails(run: Run, ignore: str) -> None:
    code, output, _ = run({}, ignore=ignore)
    assert code != 0
    assert "調べられない" in output


def test_n6_only_the_listed_one_is_ignored(run: Run) -> None:
    code, output, _ = run({WOLFSSL: vulns("CVE-1", "CVE-2")}, ignore=entry())
    assert code != 0
    assert "CVE-2" in output


def test_n6_unused_ignore_is_reported_but_passes(run: Run) -> None:
    code, output, _ = run({}, ignore=entry())
    assert code == 0
    assert "消してよい" in output


def test_n6_expiry_180_days_ahead_is_accepted(run: Run) -> None:
    code, _, _ = run({WOLFSSL: vulns("CVE-1")}, ignore=entry(expires="2027-06-21"))
    assert code == 0


def test_n6_real_ignore_file_is_valid() -> None:
    # 形が違えば例外になる。0件でもよい
    audit.read_ignores(ROOT / "tools/audit_ignore.toml", datetime.datetime.now(datetime.UTC).date())


@pytest.mark.skipif(not LIBRARY.exists(), reason="開発用のイメージの中だけで見る")
def test_n6_ignored_features_are_not_in_the_library() -> None:
    """除外の理由（Ed448 と OCSP を入れていない）が、作ったライブラリで今も正しいこと。"""
    symbols = subprocess.run(["nm", LIBRARY], capture_output=True, text=True, check=True).stdout
    assert " T wc_AesGcmDecrypt" in symbols  # 読めていること
    assert not re.search(r"ed448|DecodeBasicOcspResponse", symbols, re.IGNORECASE)


# ---- N-7〜N-9：答えの形 ----

BROKEN = [
    pytest.param(urllib.error.URLError("届かない"), id="通信の失敗"),
    pytest.param(TimeoutError("時間切れ"), id="時間切れ"),
    pytest.param(
        urllib.error.HTTPError("https://api.osv.dev", 500, "error", None, None),  # type: ignore[arg-type]
        id="HTTP 500",
    ),
    pytest.param(b"<html>", id="JSON でない"),
    pytest.param(b"\xff\xfe", id="文字でない"),
    pytest.param([], id="いちばん外が配列"),
    pytest.param({"error": "x"}, id="知らないキーだけ"),
    pytest.param({"vulns": {}}, id="vulns が配列でない"),
    pytest.param({"vulns": None}, id="vulns が null"),
    pytest.param({"vulns": ["CVE-1"]}, id="中身が文字"),
    pytest.param({"vulns": [{"summary": "x"}]}, id="番号がない"),
    pytest.param({"vulns": [{"id": ""}]}, id="空の番号"),
    pytest.param({"next_page_token": 1}, id="次のページの印が文字でない"),
]


@pytest.mark.parametrize("commit", [WOLFSSL, UNITY, OLD_WOLFSSL])
@pytest.mark.parametrize("answer", BROKEN)
def test_n7_broken_answer_fails(run: Run, commit: str, answer: Answer) -> None:
    code, output, _ = run({commit: answer}, ignore=entry())
    assert code != 0
    assert "調べられない" in output
    assert "消してよい" not in output


def test_n8_known_bad_version_without_vulnerability_fails(run: Run) -> None:
    code, output, _ = run({OLD_WOLFSSL: {}})
    assert code != 0
    assert "調べられない" in output


def test_n8_known_bad_version_with_only_ignored_ones_fails(run: Run) -> None:
    """5.9.4 にも今の版にも当てはまる報告だけが返るなら、CVE は調べられていない。"""
    code, output, _ = run({OLD_WOLFSSL: vulns("CVE-1"), WOLFSSL: vulns("CVE-1")}, ignore=entry())
    assert code != 0
    assert "調べられない" in output


def test_n9_second_page_is_read(run: Run) -> None:
    code, output, _ = run({WOLFSSL: {"next_page_token": "p2"}, WOLFSSL + "p2": vulns("CVE-2099-2")})
    assert code != 0
    assert "CVE-2099-2" in output


@pytest.mark.parametrize("answer", BROKEN)
def test_n9_broken_second_page_fails(run: Run, answer: Answer) -> None:
    code, output, _ = run({WOLFSSL: {"next_page_token": "p2"}, WOLFSSL + "p2": answer})
    assert code != 0
    assert "調べられない" in output


def test_n9_endless_pages_fail(run: Run) -> None:
    page = {"next_page_token": "p2"}
    code, output, _ = run({WOLFSSL: page, WOLFSSL + "p2": page})
    assert code != 0
    assert "調べられない" in output
