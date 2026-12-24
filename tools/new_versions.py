"""git から取ってビルドする部品（wolfSSL・Unity・FreeRTOS）に、新しい安定版が出ていないかを調べる。

流し方：python3 tools/new_versions.py（Python の標準の機能と git だけで動く）
今の版は docker/Dockerfile から、新しい版は公式のリポジトリのタグから読む。
終わりの番号：0＝新しい版なし、1＝ある、2＝調べられなかった部品がある（「なし」と取り違えないため、これも赤にする）
"""

import argparse
import os
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
TIMEOUT_SECONDS = 60
GUIDE = "docs/standard/07-code-origin.md「版の上げ方」"

# 安定版のタグの形。全体が一致したものだけを見る。
# 試作の版（RC）や、別の系統の版（FreeRTOS の V202110.00-SMP など）を拾わないため
STABLE = {
    "https://github.com/wolfSSL/wolfssl.git": re.compile(r"v(\d+)\.(\d+)\.(\d+)-stable"),
    "https://github.com/ThrowTheSwitch/Unity.git": re.compile(r"v(\d+)\.(\d+)\.(\d+)"),
    "https://github.com/FreeRTOS/FreeRTOS-Kernel.git": re.compile(r"V(\d+)\.(\d+)\.(\d+)"),
}
CLONE = re.compile(r"\bgit clone --depth 1 --branch (\S+) (https://\S+) /\S+")


class NotExaminedError(Exception):
    """調べられなかった。"""


def read_current(dockerfile: Path) -> dict[str, str]:
    """公式のリポジトリの場所 → 今の版のタグ。読めない部品があれば止める。"""
    lines = dockerfile.read_text(encoding="utf-8").splitlines()
    text = "\n".join(line for line in lines if not line.lstrip().startswith("#"))
    text = re.sub(r"\s*\\\n\s*", " ", text)  # 次の行に続く命令は、1行にする
    found = CLONE.findall(text)
    if not found or len(found) != len(re.findall(r"\bgit\b[^&|;\n]*\bclone\b", text)):
        raise NotExaminedError("Dockerfile の git clone の行が読めない")
    current = {url: tag for tag, url in found}
    if len(current) != len(found):  # 片方の版だけを見て「最新」と言わないため
        raise NotExaminedError("同じ部品の git clone が2回出てくる")
    return current


def number(url: str, tag: str) -> tuple[int, ...] | None:
    """安定版のタグなら、比べるための数字の組。ほかは None。"""
    match = STABLE[url].fullmatch(tag)
    return tuple(map(int, match.groups())) if match else None


def find_latest(url: str, current: str) -> str:
    """いちばん新しい安定版のタグ。今の版が最新なら、今の版を返す。"""
    if url not in STABLE:
        raise NotExaminedError("安定版のタグの形を決めていない（STABLE に足す）")
    # S603・S607 を外す理由：決めた git のコマンドに、上の STABLE にある場所だけを渡す
    done = subprocess.run(  # noqa: S603
        ["git", "ls-remote", "--tags", "--refs", url],  # noqa: S607
        check=True,
        capture_output=True,
        text=True,
        timeout=TIMEOUT_SECONDS,
    )
    tags = [line.rpartition("refs/tags/")[2] for line in done.stdout.splitlines()]
    stable = {numbers: tag for tag in tags if (numbers := number(url, tag))}
    # 今の版がないなら、タグの付け方が変わったか、答えが途中で切れている
    if current not in stable.values():
        raise NotExaminedError(f"今の版 {current} が、公式の安定版のタグにない")
    return stable[max(stable)]


def examine(current: dict[str, str]) -> tuple[int, list[str]]:
    """終わりの番号と、知らせる文。1つが調べられなくても、残りは調べる。"""
    messages = []
    newer = failed = False
    for url, tag in current.items():
        page = url.removesuffix(".git")
        name = page.rpartition("/")[2]
        try:
            latest = find_latest(url, tag)
        except (NotExaminedError, OSError, subprocess.SubprocessError) as error:
            failed = True
            stderr = getattr(error, "stderr", None) or ""  # git が出した理由も残す
            messages.append(f"NG {name}：{tag}。調べられない：{error} {stderr}".strip())
            continue
        if latest == tag:
            messages.append(f"OK {name}：{tag}（最新）")
        else:
            newer = True
            messages.append(f"NG {name}：{tag}。新しい版 {latest} がある。変更履歴 {page}/releases")
    if newer:
        messages.append(f"変更履歴とセキュリティ情報を読んでから、人が上げる。手順は {GUIDE}")
    return (2 if failed else int(newer)), messages


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="git から取る部品の新しい版を調べる")
    parser.add_argument("--dockerfile", type=Path, default=ROOT / "docker/Dockerfile")
    args = parser.parse_args(argv)
    try:
        code, messages = examine(read_current(args.dockerfile))
    except (NotExaminedError, OSError, ValueError) as error:
        code, messages = 2, [f"NG 調べられない：{error}"]
    print("\n".join(messages))
    # GitHub Actions では、実行のまとめのページにも出す
    if summary := os.environ.get("GITHUB_STEP_SUMMARY"):
        with Path(summary).open("a", encoding="utf-8") as file:
            file.write("".join(f"- {message}\n" for message in messages))
    return code


if __name__ == "__main__":
    sys.exit(main())
