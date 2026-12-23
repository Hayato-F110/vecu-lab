"""git から取ってビルドする部品（wolfSSL・Unity）に、公開された脆弱性がないかを調べる。

流し方：python3 tools/audit_native.py（Python の標準の機能だけで動く）
docker/Dockerfile からコミットの番号を読み、OSV（公開の脆弱性のデータベース。https://osv.dev/）に聞く。
終わりの番号：0＝なし、1＝脆弱性がある、2＝調べられなかった（「0件」と取り違えないため、必ず赤にする）

名前ではなく番号で聞く。名前だと、大文字・小文字の違いだけで「0件」と返るため（2026-12-23 に実測）。
"""

import argparse
import datetime
import http.client
import json
import re
import sys
import tomllib
import urllib.error
import urllib.request
from pathlib import Path
from typing import Any

ROOT = Path(__file__).resolve().parents[1]
OSV = "https://api.osv.dev/v1/query"
TIMEOUT_SECONDS = 60
MAX_PAGES = 100
# 脆弱性があると分かっている古い版（wolfSSL 5.9.4）と、その CVE（5.9.6 で直った）。
# 毎回これも聞き、この CVE が出なければ、調べ方が壊れているとみなす。
# 件数では見ない：今の版にも当てはまる古い報告が残り、CVE が全部消えても0件にならないため
KNOWN_BAD = "3c5eead44904df64e6a5a1f4ebdce377d35a849a"
KNOWN_CVE = "CVE-2026-150191"
MAX_IGNORE_DAYS = 180  # 除外の期限は、これより先にできない

# 知らない指定は読めないとみなす（--recurse-submodules は、番号を確かめていない部品も取るため）
CLONE = re.compile(r"\bgit clone (?:--(?:depth|branch) \S+ )*https://\S+/([\w.-]+?)(?:\.git)? (/\S+)")
CHECK = re.compile(r'&& test "\$\(git -C (/\S+) rev-parse HEAD\)" = ([0-9a-f]{40})(?![0-9A-Za-z])')
# git clone のほかの取り方。使われたら、調べ漏れになるので止める
OTHER_WAYS = re.compile(
    r"^\s*(?:ONBUILD\s+)?ADD\b|\b(?:curl|wget)\b|\bgit\b[^&|;]*\s(?:fetch|pull|submodule|remote)\b",
    re.IGNORECASE,
)


class NotExaminedError(Exception):
    """調べられなかった。"""


def read_parts(dockerfile: Path) -> dict[str, str]:
    """部品の名前 → コミットの番号。番号の確かめがない部品や、知らない取り方があれば止める。"""
    lines = dockerfile.read_text(encoding="utf-8").splitlines()
    text = "\n".join(line for line in lines if not line.lstrip().startswith("#"))
    parts: dict[str, str] = {}
    for line in re.sub(r"\s*\\\n\s*", " ", text).splitlines():
        if OTHER_WAYS.search(line):
            raise NotExaminedError(f"Dockerfile に、git clone でない取り方がある：{line[:100]}")
        clones = CLONE.findall(line)
        if len(clones) != len(re.findall(r"\bgit\b[^&|;]*\bclone\b", line)):
            raise NotExaminedError(f"git clone の行が読めない：{line[:100]}")
        # ; や || があると、番号が合わなくてもビルドが進みうる
        if clones and re.search(r";|\|\|", line):
            raise NotExaminedError(f"git clone の行に ; か || がある：{line[:100]}")
        checks = dict(CHECK.findall(line))
        for name, folder in clones:
            if folder not in checks:
                raise NotExaminedError(f"{name} に、コミットの番号（40桁）の確かめがない")
            if name in parts:
                raise NotExaminedError(f"{name} が2回出てくる")
            parts[name] = checks[folder]
    if not parts:
        raise NotExaminedError("Dockerfile に、git から取る部品が1つも見つからない")
    return parts


def read_ignores(path: Path, today: datetime.date) -> dict[str, datetime.date]:
    """除外する番号 → 期限。番号・理由・期限の3つがそろっていなければ止める。"""
    data = tomllib.loads(path.read_text(encoding="utf-8"))
    entries = data.pop("ignore", [])
    if data or not isinstance(entries, list):
        raise NotExaminedError(f"{path.name} に、[[ignore]] でないものがある")
    ignores: dict[str, datetime.date] = {}
    for item in entries:
        if not isinstance(item, dict) or set(item) != {"id", "reason", "expires"}:
            raise NotExaminedError(f"{path.name} の項目が、id・reason・expires の3つでない：{item}")
        name, reason, expires = item["id"], item["reason"], item["expires"]
        if not all(isinstance(value, str) and value.strip() for value in (name, reason)):
            raise NotExaminedError(f"{path.name} の id か reason が空：{item}")
        if type(expires) is not datetime.date:  # 時刻つきの値も断る
            raise NotExaminedError(f"{path.name} の expires が日付でない：{item}")
        if expires > today + datetime.timedelta(days=MAX_IGNORE_DAYS):
            raise NotExaminedError(f"{path.name} の expires が、{MAX_IGNORE_DAYS} 日より先：{item}")
        if name in ignores:
            raise NotExaminedError(f"{path.name} に、{name} が2回出てくる")
        ignores[name] = expires
    return ignores


def ask_page(body: dict[str, str]) -> tuple[list[str], str]:
    """1ページ分の、脆弱性の番号と、次のページの印（なければ空）。"""
    # S310（宛先の確かめ）を外す理由：宛先は上で決めた https だけ
    request = urllib.request.Request(OSV, json.dumps(body).encode(), {"Content-Type": "application/json"})
    with urllib.request.urlopen(request, timeout=TIMEOUT_SECONDS) as response:  # noqa: S310
        answer: Any = json.loads(response.read())
    # 0件の正しい答えは、空の {}
    if not isinstance(answer, dict) or not set(answer) <= {"vulns", "next_page_token"}:
        raise NotExaminedError(f"OSV の答えの形が違う：{str(answer)[:200]}")
    found, token = answer.get("vulns", []), answer.get("next_page_token", "")
    if not isinstance(found, list) or not isinstance(token, str):
        raise NotExaminedError(f"OSV の答えの形が違う：{str(answer)[:200]}")
    names = [item.get("id") if isinstance(item, dict) else None for item in found]
    if not all(isinstance(name, str) and name for name in names):
        raise NotExaminedError("OSV の答えに、番号のない脆弱性がある")
    return [str(name) for name in names], token


def ask(commit: str) -> list[str]:
    """このコミットに当てはまる脆弱性の番号。答えが複数のページに分かれていれば、全部を読む。"""
    names: list[str] = []
    token = ""
    for _ in range(MAX_PAGES):
        page, token = ask_page({"commit": commit} | ({"page_token": token} if token else {}))
        names += page
        if not token:
            return names
    raise NotExaminedError(f"OSV の答えのページが {MAX_PAGES} を超えた")


def examine(dockerfile: Path, ignore_file: Path, today: datetime.date) -> bool:
    """全部を調べて結果を出す。除外していない脆弱性があれば True。"""
    parts = read_parts(dockerfile)
    ignores = read_ignores(ignore_file, today)
    if KNOWN_CVE not in ask(KNOWN_BAD):
        raise NotExaminedError(f"古い版（wolfSSL 5.9.4）に、あるはずの {KNOWN_CVE} が出てこない")
    found = {name: ask(commit) for name, commit in parts.items()}

    failed = False
    for name, commit in parts.items():
        print(f"{name}（{commit[:10]}）：{len(found[name])} 件")
        for vulnerability in found[name]:
            expires = ignores.get(vulnerability)
            if expires and today < expires:
                state = f"除外（期限 {expires}）"
            else:
                state = f"赤（除外の期限 {expires} が来た）" if expires else "赤"
                failed = True
            print(f"  {state} https://osv.dev/vulnerability/{vulnerability}")
    for vulnerability in ignores.keys() - {v for names in found.values() for v in names}:
        print(f"{vulnerability} はもう出てこない。{ignore_file.name} から消してよい")
    return failed


def main(argv: list[str] | None = None, today: datetime.date | None = None) -> int:
    parser = argparse.ArgumentParser(description="git から取る部品の脆弱性を調べる")
    parser.add_argument("--dockerfile", type=Path, default=ROOT / "docker/Dockerfile")
    parser.add_argument("--ignore", type=Path, default=ROOT / "tools/audit_ignore.toml")
    args = parser.parse_args(argv)
    try:
        failed = examine(args.dockerfile, args.ignore, today or datetime.datetime.now(datetime.UTC).date())
    # ValueError：JSON・TOML・文字コードの誤り。OSError：ファイルと通信（URLError・時間切れを含む）
    except (NotExaminedError, OSError, ValueError, http.client.HTTPException) as error:
        print(f"NG 調べられない：{error}", file=sys.stderr)
        return 2
    print("NG 脆弱性がある" if failed else "OK")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
