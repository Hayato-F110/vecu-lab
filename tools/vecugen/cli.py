"""コマンド：vecugen check（確かめるだけ）・vecugen generate（C のコードを作る）。"""

import argparse
import sys
from pathlib import Path

from vecugen.generate import write_all
from vecugen.model import ConfigError, load


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(prog="vecugen", description="YAML の設定から C のコードを作る")
    parser.add_argument("command", choices=["check", "generate"])
    parser.add_argument("--config", type=Path, default=Path("config/system.yaml"))
    parser.add_argument("--schema", type=Path, default=Path("config/schema/system.schema.json"))
    parser.add_argument("--out", type=Path, default=Path("build/generated"))
    args = parser.parse_args(argv)
    try:
        config = load(args.config, args.schema)
    except (ConfigError, OSError) as error:
        print(f"設定の誤り：{args.config}\n{error}", file=sys.stderr)
        return 1
    if args.command == "generate":
        written = write_all(config, args.out)
        print(f"{args.out}：{len(written)} 個のファイルを書いた")
    else:
        print(f"{args.config}：誤りなし")
    return 0
