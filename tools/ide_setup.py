"""VS Code で C のコードを、エラーの表示なしで読むための設定を作る。

使い方（リポジトリの根で）：uv run python tools/ide_setup.py

wolfSSL・Unity・Linux のヘッダーは、開発用のイメージの中だけにある。使うものだけを .vscode/ide/ に写し、
本物のビルドの指定（compile_commands.json）を、Windows 側の場所に書きかえて VS Code に渡す。
.vscode/ide/ は Git の対象外。wolfSSL は GPLv3 なので、写したヘッダーをリポジトリに入れない・配らない。

同じファイルが、イメージの中でも動く（--export）。集めたものを、tar にして標準出力へ出す。
"""

import io
import json
import posixpath
import re
import shlex
import subprocess
import sys
import tarfile
from pathlib import Path
from typing import Any

OUTPUT = Path(".vscode/ide")
BUILD = "/tmp/ide"  # noqa: S108  イメージの中だけの置き場所。コンテナと一緒に消える
# gcc が自分で決めている値のうち、型の大きさなどだけを使う。ほかは VS Code の解析が自分で持っている
FACTS = re.compile(
    r"#define (__(?:\w+_TYPE|\w+_WIDTH|SIZEOF_\w+|CHAR_BIT|ORDER_\w+|BYTE_ORDER|LP64|x86_64|linux"
    r"|(?:SCHAR|SHRT|INT|LONG|LONG_LONG|WCHAR|WINT|PTRDIFF|SIZE|INTMAX|UINTMAX|INTPTR|UINTPTR|SIG_ATOMIC"
    r"|U?INT(?:_LEAST|_FAST)?\d+)_MAX)__) (.+)"
)


def gcc_facts(text: str) -> list[str]:
    return [f"{m[1]}={m[2]}" for m in map(FACTS.fullmatch, text.splitlines()) if m]


def host_path(path: str, root: Path) -> str:
    """イメージの中の場所を、手元の場所にする。"""
    base = root.as_posix()
    if path == "/work" or path.startswith("/work/"):
        return base + path.removeprefix("/work")
    return f"{base}/{OUTPUT.as_posix()}{path.removeprefix(BUILD)}"


def host_commands(
    commands: list[dict[str, str]], root: Path, facts: list[str], system: list[str]
) -> list[dict[str, Any]]:
    """読むのに要る指定（C の版・-D・-I）だけを残し、場所を手元のものにする。"""
    entries = []
    first: dict[str, dict[str, str]] = {}
    for command in commands:
        # bsw/ は2つの ECU とテストで使われるが、読む分には最初の1つの指定で足りる
        first.setdefault(command["file"], command)
    for command in first.values():
        words = shlex.split(command["command"])
        includes = [w[2:] for w in words if w.startswith("-I")]
        includes += [words[i + 1] for i, w in enumerate(words) if w == "-isystem"]
        file = host_path(command["file"], root)
        entries.append(
            {
                "directory": root.as_posix(),
                "file": file,
                "arguments": [
                    "gcc",
                    *(w for w in words if w.startswith("-std=")),
                    *(w for w in words if w.startswith("-D")),
                    *(f"-D{fact}" for fact in facts),
                    *(f"-I{host_path(path, root)}" for path in [*includes, *system]),
                    "-c",
                    file,
                ],
            }
        )
    return entries


def install(data: bytes, root: Path) -> int:
    """受け取った tar を .vscode/ の中に広げ、設定を書く。写したヘッダーの数を返す。"""
    folder = root / OUTPUT
    folder.mkdir(parents=True, exist_ok=True)
    with tarfile.open(fileobj=io.BytesIO(data)) as archive:
        meta_file = archive.extractfile("meta.json")
        assert meta_file is not None  # noqa: S101  すぐ上で名前を指定して開いている
        meta = json.load(meta_file)
        headers = [member for member in archive.getmembers() if member.name != "meta.json"]
        archive.extractall(folder, members=headers, filter="data")  # 外に出る名前は、例外で止まる

    facts = gcc_facts(meta["defines"])
    entries = host_commands(meta["commands"], root, facts, meta["system"])
    (folder / "compile_commands.json").write_text(json.dumps(entries, indent=1), encoding="utf-8")
    # 一覧にないファイル（ヘッダーなど）は、全部の C ファイルの指定を合わせたもので読む
    includes = dict.fromkeys(a[2:] for e in entries for a in e["arguments"] if a.startswith("-I"))
    defines = dict.fromkeys(a[2:] for e in entries for a in e["arguments"] if a.startswith("-D"))
    settings = {
        "version": 4,
        "configurations": [
            {
                "name": "vecu-lab",
                "compilerPath": "",  # 手元のコンパイラーを探させない
                "intelliSenseMode": "linux-gcc-x64",
                "cStandard": "c11",
                "defines": list(defines),
                "includePath": [p.replace(root.as_posix(), "${workspaceFolder}", 1) for p in includes],
                "compileCommands": [f"${{workspaceFolder}}/{OUTPUT.as_posix()}/compile_commands.json"],
            }
        ],
    }
    path = root / ".vscode/c_cpp_properties.json"
    path.write_text(json.dumps(settings, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    return len(headers)


def run(*command: str) -> str:
    """失敗したら、受け取った出力も見せて止まる。ninja は、本当の原因（設定の誤りなど）を標準出力に出す。"""
    result = subprocess.run(command, stdout=subprocess.PIPE, text=True, check=False)  # noqa: S603
    if result.returncode != 0:
        print(result.stdout, file=sys.stderr)
        raise SystemExit(f"NG：{command[0]} が {result.returncode} で終わった")
    return result.stdout


def compile_commands(build: str) -> list[dict[str, str]]:
    """ビルドの指定のうち、リポジトリの中の C ファイルの分。"""
    commands = json.loads(Path(build, "compile_commands.json").read_text(encoding="utf-8"))
    return [c for c in commands if c["file"].startswith("/work/")]


def export() -> None:
    """イメージの中で動く。設定を生成し、各 C ファイルが読むヘッダーを gcc に数えさせて、tar にする。"""
    run("cmake", "-S", "/work", "-B", BUILD, "-G", "Ninja", "-DPython3_EXECUTABLE=/opt/venv/bin/python")
    run("cmake", "--build", BUILD, "--target", "generate")
    # FreeRTOS の版でだけ使うファイルもある。両方にあるファイルは、生成ずみの自作の版の指定で読む
    rtos = f"{BUILD}/freertos"
    python = "-DPython3_EXECUTABLE=/opt/venv/bin/python"
    run("cmake", "-S", "/work", "-B", rtos, "-G", "Ninja", python, "-DVECU_OS=freertos")
    commands = compile_commands(BUILD)
    known = {c["file"] for c in commands}
    commands += [c for c in compile_commands(rtos) if c["file"] not in known]

    headers: set[str] = set()
    for command in commands:
        words = shlex.split(command["command"])
        words = words[: words.index("-o")]  # 後ろは、出力の名前と C ファイルの名前だけ
        # この指定がないと、asm/ などが実体の場所の名前で出て、写した先で見つからない
        rule = run(*words, "-M", "-fno-canonical-system-headers", command["file"])
        found = rule.replace("\\\n", " ").split(":", 1)[1].split()
        headers |= {posixpath.normpath(name) for name in found if not name.startswith("/work/")}

    # gcc が、指定がなくても探す場所
    search = subprocess.run(
        ["gcc", "-E", "-v", "-x", "c", "/dev/null"],  # noqa: S607
        check=True,
        capture_output=True,
        text=True,
    ).stderr
    system = re.findall(r"^ (/\S+)$", search.split("#include <...>")[1], re.MULTILINE)
    meta = {
        "commands": commands,
        "defines": run("gcc", "-dM", "-E", "-x", "c", "/dev/null"),
        "system": system,
    }

    with tarfile.open(fileobj=sys.stdout.buffer, mode="w|", dereference=True) as archive:
        text = json.dumps(meta).encode()
        info = tarfile.TarInfo("meta.json")
        info.size = len(text)
        archive.addfile(info, io.BytesIO(text))
        for header in sorted(headers):
            archive.add(header, header.removeprefix(BUILD).lstrip("/"))


def main() -> int:
    if sys.argv[1:] == ["--export"]:
        export()
        return 0
    root = Path(__file__).resolve().parents[1]
    command = ["docker", "compose", "run", "--rm", "-T", "dev", "python", "tools/ide_setup.py", "--export"]
    result = subprocess.run(command, cwd=root, stdout=subprocess.PIPE, check=False)  # noqa: S603
    if result.returncode != 0:
        print("NG：イメージの中で集められなかった。原因は上の出力にある", file=sys.stderr)
        return 1
    count = install(result.stdout, root)
    print(f"OK：ヘッダー {count} 個を {OUTPUT.as_posix()}/ に写し、VS Code の設定を書いた")
    return 0


if __name__ == "__main__":
    sys.exit(main())
