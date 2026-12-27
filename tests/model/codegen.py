"""モデルから生成した C を、リポジトリに取り込む。

使い方（手元で流す。MATLAB と Simulink Coder が要る）：
  1. MATLAB で tests/model/ を開き、generate_smart_unlock_c('<フォルダ>')
  2. python tests/model/codegen.py <フォルダ>  生成した C を generated/ に写す
<フォルダ> は、毎回新しい名前にする。MATLAB に付くヘッダーは写さない（MathWorks のファイルのため）
"""

import hashlib
import shutil
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
WITH_FOLDER = 2  # 引数（プログラムの名前と、フォルダ）の数
GENERATED = HERE / "generated"
# 生成した C の中身を決めるスクリプト。generate_smart_unlock_c.m が、流したときのものを <フォルダ> に写す
SCRIPTS = ["build_smart_unlock_model.m", "generate_smart_unlock_c.m"]
# 比べるのに使うファイルだけを写す
FILES = [
    "rtwtypes.h",
    "smart_unlock_model.c",
    "smart_unlock_model.h",
    "smart_unlock_model_data.c",
    "smart_unlock_model_types.h",
]


def scripts_hash(folder: Path) -> str:
    """スクリプトの中身のハッシュ。改行の違い（Windows と Linux）は、変更とみなさない。"""
    text = "".join((folder / name).read_text(encoding="utf-8") for name in SCRIPTS)
    return hashlib.sha256(text.encode("utf-8")).hexdigest()


def collect(folder: Path) -> None:
    if scripts_hash(folder) != scripts_hash(HERE):
        raise SystemExit("生成したあとに、スクリプトが変わった。初めから生成し直す")
    GENERATED.mkdir(exist_ok=True)
    for name in FILES:
        text = (folder / "code" / name).read_text(encoding="utf-8")
        (GENERATED / name).write_text(text, encoding="utf-8", newline="\n")
    shutil.copy(folder / "tools.txt", GENERATED)
    (GENERATED / "scripts.sha256").write_text(scripts_hash(folder) + "\n", encoding="ascii", newline="\n")


if __name__ == "__main__":
    if len(sys.argv) != WITH_FOLDER:
        raise SystemExit(__doc__)
    collect(Path(sys.argv[1]))
