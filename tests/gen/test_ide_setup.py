"""VS Code の設定を作る道具（tools/ide_setup.py）。docker のコマンドは呼ばない。"""

import importlib.util
import io
import json
import os
import subprocess
import sys
import tarfile
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[2]


def load():  # tools/ide_setup.py は、パッケージに入れない1つだけのスクリプト
    spec = importlib.util.spec_from_file_location("ide_setup", ROOT / "tools/ide_setup.py")
    assert spec is not None and spec.loader is not None
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


ide = load()
HOST = Path("C:/lab")


def exported(**files: str) -> bytes:
    """コンテナから受け取る tar の見本。"""
    data = io.BytesIO()
    with tarfile.open(fileobj=data, mode="w") as archive:
        for name, text in files.items():
            info = tarfile.TarInfo(name)
            info.size = len(text.encode())
            archive.addfile(info, io.BytesIO(text.encode()))
    return data.getvalue()


@pytest.mark.parametrize(
    ("inside", "outside"),
    [
        ("/work/bsw/include", "C:/lab/bsw/include"),
        ("/opt/wolfssl/include", "C:/lab/.vscode/ide/opt/wolfssl/include"),
        ("/usr/include", "C:/lab/.vscode/ide/usr/include"),
        (f"{ide.BUILD}/generated/ecu_a", "C:/lab/.vscode/ide/generated/ecu_a"),
    ],
)
def test_container_paths_become_host_paths(inside: str, outside: str) -> None:
    assert ide.host_path(inside, HOST) == outside


def test_each_ecu_reads_its_own_rte() -> None:
    """ecu_a のファイルは ecu_a の Rte.h を、ecu_b のファイルは ecu_b の Rte.h を読む。"""
    commands = [
        {
            "directory": ide.BUILD,
            "file": f"/work/{ecu}/main.c",
            "command": f"/usr/bin/cc -I{ide.BUILD}/generated/{ecu} -isystem /opt/unity -DX=1 -std=c11 "
            f"-fsanitize=address -o main.o -c /work/{ecu}/main.c",
        }
        for ecu in ("ecu_a", "ecu_b")
    ]
    entries = ide.host_commands(commands, HOST, ["__INT_MAX__=0x7fffffff"], ["/usr/include"])
    for ecu, entry in zip(("ecu_a", "ecu_b"), entries, strict=True):
        assert entry["file"] == f"C:/lab/{ecu}/main.c"
        assert entry["arguments"] == [
            "gcc",
            "-std=c11",
            "-DX=1",
            "-D__INT_MAX__=0x7fffffff",
            f"-IC:/lab/.vscode/ide/generated/{ecu}",
            "-IC:/lab/.vscode/ide/opt/unity",
            "-IC:/lab/.vscode/ide/usr/include",
            "-c",
            f"C:/lab/{ecu}/main.c",
        ]


def test_first_command_wins_for_shared_files() -> None:
    commands = [
        {"directory": "/", "file": f"/work/{name}.c", "command": f"cc -DN={n} -c /work/{name}.c"}
        for n, name in enumerate(["b", "a", "b"])
    ]
    entries = ide.host_commands(commands, HOST, [], [])
    assert [(e["file"], e["arguments"][1]) for e in entries] == [
        ("C:/lab/b.c", "-DN=0"),
        ("C:/lab/a.c", "-DN=1"),
    ]


def test_only_plain_type_facts_are_taken_from_gcc() -> None:
    """型の大きさなどだけを使う。VS Code の解析が自分で持つ値（__STDC__ など）を上書きしない。"""
    text = "\n".join(
        [
            "#define __INT_MAX__ 0x7fffffff",
            "#define __SIZE_TYPE__ long unsigned int",
            "#define __SIZEOF_POINTER__ 8",
            "#define __CHAR_BIT__ 8",
            "#define __ORDER_LITTLE_ENDIAN__ 1234",
            "#define __x86_64__ 1",
            "#define __STDC__ 1",
            "#define __INT64_C(c) c ## L",
            "#define __FLT_MAX__ 3.4F",
        ]
    )
    assert ide.gcc_facts(text) == [
        "__INT_MAX__=0x7fffffff",
        "__SIZE_TYPE__=long unsigned int",
        "__SIZEOF_POINTER__=8",
        "__CHAR_BIT__=8",
        "__ORDER_LITTLE_ENDIAN__=1234",
        "__x86_64__=1",
    ]


def test_install_writes_only_under_vscode_and_is_repeatable(tmp_path: Path) -> None:
    """書くのは .vscode の中だけ。2度流しても同じ結果になり、もとからあるほかの設定は残る。"""
    (tmp_path / ".vscode").mkdir()
    (tmp_path / ".vscode/settings.json").write_text("{}", encoding="utf-8")
    meta = {
        "commands": [
            {"directory": "/", "file": "/work/bsw/a.c", "command": "cc -I/work/bsw/include -c /work/bsw/a.c"}
        ],
        "defines": "#define __CHAR_BIT__ 8\n",
        "system": ["/usr/include"],
    }
    data = exported(**{"meta.json": json.dumps(meta), "usr/include/stdio.h": "int puts(const char *s);\n"})
    results = []
    for _ in range(2):
        ide.install(data, tmp_path)
        files = {p.relative_to(tmp_path).as_posix(): p for p in tmp_path.rglob("*") if p.is_file()}
        results.append({name: path.read_bytes() for name, path in files.items()})
    assert results[0] == results[1]
    assert set(results[0]) == {
        ".vscode/settings.json",
        ".vscode/c_cpp_properties.json",
        ".vscode/ide/compile_commands.json",
        ".vscode/ide/usr/include/stdio.h",
    }
    settings = json.loads(results[0][".vscode/c_cpp_properties.json"])["configurations"][0]
    assert settings["compilerPath"] == ""
    assert settings["compileCommands"] == ["${workspaceFolder}/.vscode/ide/compile_commands.json"]


def test_install_refuses_paths_outside(tmp_path: Path) -> None:
    """tar の中の名前で、置き場所の外に書かせない。"""
    meta = json.dumps({"commands": [], "defines": "", "system": []})
    with pytest.raises(tarfile.FilterError):
        ide.install(exported(**{"meta.json": meta, "../../evil.h": "x"}), tmp_path)
    assert not (tmp_path / "evil.h").exists()


def test_output_is_ignored_by_git() -> None:
    """GPLv3 の wolfSSL のヘッダーを、リポジトリに入れない。"""
    lines = (ROOT / ".gitignore").read_text(encoding="utf-8").splitlines()
    assert ".vscode/*" in lines
    allowed = [line for line in lines if line.startswith("!.vscode/")]
    assert allowed == ["!.vscode/extensions.json", "!.vscode/settings.json"]
    assert ide.OUTPUT.parts[0] == ".vscode"


@pytest.mark.only_in_image
def test_every_c_file_finds_its_headers_in_the_copy(tmp_path: Path) -> None:
    """写したヘッダーと書いた設定だけで（gcc がもとから持つ場所を使わずに）、全部の C ファイルを読める。"""
    script = [sys.executable, str(ROOT / "tools/ide_setup.py"), "--export"]
    ide.install(subprocess.run(script, check=True, stdout=subprocess.PIPE).stdout, tmp_path)
    folders = ("bsw", "ecu_a", "ecu_b", "tests")
    for name in folders:
        (tmp_path / name).symlink_to(ROOT / name)
    entries = json.loads((tmp_path / ide.OUTPUT / "compile_commands.json").read_text(encoding="utf-8"))
    problems = []
    for entry in entries:
        command = [*entry["arguments"], "-nostdinc", "-fsyntax-only", "-w"]
        result = subprocess.run(command, capture_output=True, text=True, env={**os.environ, "LC_ALL": "C"})
        if result.returncode != 0:
            problems.append(result.stderr)
    assert not problems, "\n".join(problems)
    listed = {Path(e["file"]).relative_to(tmp_path).as_posix() for e in entries}
    written = {
        path.relative_to(ROOT).as_posix()
        for name in ("bsw", "ecu_a", "ecu_b", "tests/unit", "tests/model")
        for path in (ROOT / name).rglob("*.c")
    }
    # slow_fsync.c は、CMake でなくテストが自分でビルドするので、一覧に載らない
    assert listed == written | {"tests/integration/keys_after_run.c"}


@pytest.mark.only_in_image
def test_failure_in_image_shows_the_cause(tmp_path: Path) -> None:
    """集める途中で失敗したら、そのコマンドの出力（本当の原因）を出す。"""
    # 例外の表示には、このコードの文字も出る。取り違えないように、出力の文字は2つに分けて書く
    code = "import ide_setup; ide_setup.run('sh', '-c', 'printf %s%s 設定の 誤り; exit 3')"
    env = {**os.environ, "PYTHONPATH": str(ROOT / "tools"), "PYTHONDONTWRITEBYTECODE": "1"}
    result = subprocess.run(
        [sys.executable, "-c", code], capture_output=True, text=True, env=env, cwd=tmp_path
    )
    assert result.returncode != 0
    assert "設定の誤り" in result.stderr
