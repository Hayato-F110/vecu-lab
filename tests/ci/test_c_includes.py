"""C のインクルードの検査（tools/c_includes.py）が、違反を見つけ、守ったコードを通すことを確かめる。

小さな部品3つ（Std_Types・Low・Up）の見本を作り、1か所だけ破って、どの理由で落ちるかを見る。
"""

from pathlib import Path

import c_includes
import pytest
import yaml

TABLE = """
base: [Std_Types.h]
modules:
  - {name: 型, files: [bsw/include/Std_Types.h], base: []}
  - {name: 下, files: [bsw/low/*, bsw/include/Low.h], may_use: [Low.h], outside: [unistd.h]}
  - {name: 上, files: [bsw/up/*, bsw/include/Up.h], may_use: [Up.h, Low.h]}
own: {}
exports: {Std_Types.h: [stdbool.h]}
standard: {stdbool.h: [bool], string.h: [memcpy], stdio.h: [printf]}
outside: {unistd.h: [read()]}
"""
LOW = """#include "Low.h"

#include <string.h>

#include <unistd.h>

Std_ReturnType Low_Do(bool isOn)
{
    memcpy(a, b, 1);
    return read(isOn);
}
"""
UP = """#include "Up.h"

#include "Low.h"

void Up_Do(bool isOn)
{
    (void)Low_Do(isOn);
}
"""
FILES = {
    "bsw/include/Std_Types.h": "#include <stdbool.h>\ntypedef int Std_ReturnType;\n",
    "bsw/include/Low.h": '#include "Std_Types.h"\nStd_ReturnType Low_Do(bool isOn);\n',
    "bsw/include/Up.h": '#include "Std_Types.h"\nvoid Up_Do(bool isOn);\n',
    "bsw/low/Low.c": LOW,
    "bsw/up/Up.c": UP,
}
LOW_C, UP_C = "bsw/low/Low.c", "bsw/up/Up.c"
MY_UP, USE_LOW, CALL_LOW = '#include "Up.h"\n', '#include "Low.h"\n', "(void)Low_Do(isOn);"


def run(
    folder: Path,
    capsys: pytest.CaptureFixture[str],
    table: str = TABLE,
    changed: dict[str, str] | None = None,
) -> tuple[int, str]:
    """見本を書いて検査を流す。changed は、中身を置き換えるファイル"""
    for name, text in {**FILES, **(changed or {})}.items():
        path = folder / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8")
    config = folder / "table.yaml"
    config.write_text(table, encoding="utf-8")
    code = c_includes.main(["--root", str(folder), "--config", str(config)])
    return code, capsys.readouterr().out


def test_code_that_follows_the_rules_passes(tmp_path: Path, capsys: pytest.CaptureFixture[str]) -> None:
    assert run(tmp_path, capsys) == (0, "ファイル 5個、問題 0件\n")


# 何を破るか：（ファイル、置き換える前、後、出るはずの理由）
BROKEN = {
    "自分のヘッダーが2番目": (UP_C, MY_UP + "\n" + USE_LOW, USE_LOW + MY_UP, c_includes.FIRST),
    "自分のヘッダーがない": (UP_C, MY_UP, "", c_includes.FIRST),
    "外の部品が C の標準より前": (
        LOW_C,
        "#include <string.h>\n\n#include <unistd.h>",
        "#include <unistd.h>\n#include <string.h>",
        c_includes.ORDER,
    ),
    "使っていない標準ヘッダー": (
        UP_C,
        MY_UP,
        MY_UP + "#include <stdio.h>\n",
        c_includes.UNUSED + "：stdio.h",
    ),
    "使っていないプロジェクトのヘッダー": (UP_C, CALL_LOW, "", c_includes.UNUSED + "：Low.h"),
    "コメントにだけ名前がある": (UP_C, CALL_LOW, "/* Low_Do */", c_includes.UNUSED + "：Low.h"),
    "変数の read を関数と取り違えない": (LOW_C, "read(isOn)", "read", c_includes.UNUSED + "：unistd.h"),
    "ほかのヘッダー越しに使う関数": (UP_C, USE_LOW, "", c_includes.INDIRECT + "：Low_Do（Low.h）"),
    "ほかのヘッダー越しに使う標準の関数": (
        LOW_C,
        "#include <string.h>\n",
        "",
        c_includes.INDIRECT + "：memcpy（string.h）",
    ),
    "下の層が上の層を使う": (
        LOW_C,
        "#include <unistd.h>\n",
        '#include <unistd.h>\n#include "Up.h"\n',
        c_includes.LAYER + "：Up.h（下）",
    ),
    "上の層が OS を直に使う": (
        UP_C,
        MY_UP,
        MY_UP + "#include <unistd.h>\n",
        c_includes.LAYER + "：unistd.h（上）",
    ),
    "表にないヘッダー": (UP_C, MY_UP, MY_UP + "#include <math.h>\n", c_includes.UNKNOWN + "：math.h"),
    "2回取り込む": (UP_C, USE_LOW, USE_LOW + USE_LOW, c_includes.TWICE + "：Low.h"),
}


@pytest.mark.parametrize("name", BROKEN)
def test_broken_code_is_found(name: str, tmp_path: Path, capsys: pytest.CaptureFixture[str]) -> None:
    file, before, after, expected = BROKEN[name]
    assert before in FILES[file]
    code, out = run(tmp_path, capsys, changed={file: FILES[file].replace(before, after)})
    assert code == 1
    assert expected in out


# 層の検査をすり抜ける書き方：（足すファイル、出るはずの理由）
HIDDEN = {
    "下の部品に、上の部品と同じ名前の C": (
        {"bsw/low/Up.c": '#include "Up.h"\n\nvoid F(void)\n{\n    Up_Do(true);\n}\n'},
        "1 行 " + c_includes.LAYER + "：Up.h（下）",
    ),
    "ほかの部品と同じ名前のヘッダー": (
        {
            "bsw/up/Low.h": '#include "Std_Types.h"\nStd_ReturnType Low_Do(bool isOn);\n',
            "bsw/up/Low.c": '#include "Low.h"\n\nvoid F(void)\n{\n    (void)Low_Do(true);\n}\n',
        },
        c_includes.SAME + "：Low.h（bsw/include/Low.h・bsw/up/Low.h）",
    ),
    "下の部品の関数を、上のヘッダーで宣言し直す": (
        {"bsw/up/Copy.h": '#include "Std_Types.h"\nStd_ReturnType Low_Do(bool isOn);\n'},
        c_includes.COPIED + "：Low_Do（Low.h）",
    ),
    "ヘッダーの名前を define で書く": (
        {LOW_C: LOW + '#define H "Up.h"\n#include H\n'},
        c_includes.UNREADABLE,
    ),
    "include_next": ({LOW_C: LOW + "#include_next <stdio.h>\n"}, c_includes.UNREADABLE),
    "# の別の書き方": ({LOW_C: LOW + '%:include "Up.h"\n'}, c_includes.UNREADABLE),
    "行をつないだ include": ({LOW_C: LOW + '#inc\\\nlude "Up.h"\n'}, c_includes.UNREADABLE),
    "場所の中に // がある": ({LOW_C: LOW + '#include ".//Up.h"\n'}, c_includes.UNKNOWN + "：.//Up.h"),
    "文字列の中の /* のあと": (
        {LOW_C: LOW + 'char *c = "/*";\n#include "Up.h"\nchar *d = "*/";\n'},
        c_includes.LAYER + "：Up.h（下）",
    ),
    "関数の中だけの static と同じ名前の、上の部品の関数": (
        {
            LOW_C: LOW + "void F(void)\n{\n    extern void Up_Do(bool isOn);\n    Up_Do(true);\n}\n"
            "void G(void)\n{\n    static int Up_Do;\n}\n"
        },
        c_includes.INDIRECT + "：Up_Do（Up.h）",
    ),
}

# 下のヘッダーでの宣言の形：（宣言、名前）。どれも、上の部品が取り込まずに使えば見つかる
DECLARED = {
    "戻り値の型と名前が別の行": ("Std_ReturnType\nLow_New(bool isOn);", "Low_New"),
    "ポインターを返し、名前が別の行": ("const Std_ReturnType *\nLow_New(bool isOn);", "Low_New"),
    "関数ポインターの型": ("typedef void (*Low_Entry)(void);", "Low_Entry"),
    "関数の型": ("typedef void Low_Body(void);", "Low_Body"),
    "配列の型": ("typedef int Low_Key[16];", "Low_Key"),
    "関数ポインターの変数": ("extern void (*Low_Hook)(void);", "Low_Hook"),
}


@pytest.mark.parametrize("name", HIDDEN)
def test_hidden_include_is_found(name: str, tmp_path: Path, capsys: pytest.CaptureFixture[str]) -> None:
    changed, expected = HIDDEN[name]
    code, out = run(tmp_path, capsys, changed=changed)
    assert code == 1
    assert expected in out


@pytest.mark.parametrize("name", DECLARED)
def test_every_form_of_declaration_is_read(
    name: str, tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    declaration, given = DECLARED[name]
    header = "bsw/include/Low.h"
    changed = {
        header: FILES[header] + declaration + "\n",
        "bsw/up/New.c": f"void F(void)\n{{\n    {given};\n}}\n",
    }
    code, out = run(tmp_path, capsys, changed=changed)
    assert code == 1
    assert f"{c_includes.INDIRECT}：{given}（Low.h）" in out


@pytest.mark.parametrize(
    "own",
    [
        "static void Up_Do(void);\nstatic void Up_Do(void)\n{\n}\n",
        "static bool Up_Do;\n",
        "static const bool Up_Do[2] = {true, false};\n",
        "typedef struct\n{\n    bool isOn;\n} Up_Do;\n",
    ],
)
def test_name_private_to_a_file_is_not_from_a_header(
    own: str, tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    """同じ名前のものがほかのヘッダーにあっても、この C の中だけの名前なら、取り込みは要らない"""
    code, out = run(tmp_path, capsys, changed={LOW_C: LOW + own})
    assert code == 0, out


@pytest.mark.parametrize(
    ("before", "after", "expected"),
    [
        ("may_use: [Up.h, Low.h]", "may_use: [Up.h, Low.h, Old.h]", "表：上 は Old.h を使っていない"),
        ("own: {}", "own: {bsw/up/Old.c: Up.h}", "表：own の bsw/up/Old.c がない"),
        (
            "files: [bsw/up/*, bsw/include/Up.h]",
            "files: [bsw/include/Up.h]",
            "表の modules の 0 個に当てはまる",
        ),
        ("files: [bsw/up/*,", "files: [bsw/up/*, bsw/low/*,", "表の modules の 2 個に当てはまる"),
    ],
)
def test_stale_table_is_found(
    before: str, after: str, expected: str, tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    assert before in TABLE
    code, out = run(tmp_path, capsys, table=TABLE.replace(before, after))
    assert code == 1
    assert expected in out


def exporting(low: str) -> str:
    """Low.h が渡してよいヘッダーを書いた表"""
    before = "exports: {Std_Types.h: [stdbool.h]}"
    assert before in TABLE
    return TABLE.replace(before, f"exports: {{Std_Types.h: [stdbool.h], Low.h: [{low}]}}")


# ほかの取り込みが同じものを渡す：（破るファイル、Low.h が渡すもの、渡しているヘッダー）
GIVEN_TWICE = {
    "渡してよいと表に書いたヘッダー": ("bsw/include/Low.h", "Std_Types.h, stdbool.h", "Std_Types.h"),
    "2段先で渡るヘッダー（Low.h → Std_Types.h → stdbool.h）": (UP_C, "Std_Types.h", "Low.h"),
}


@pytest.mark.parametrize("name", GIVEN_TWICE)
def test_header_given_twice_is_found(name: str, tmp_path: Path, capsys: pytest.CaptureFixture[str]) -> None:
    file, low, giver = GIVEN_TWICE[name]
    changed = {file: FILES[file] + "#include <stdbool.h>\n"}
    code, out = run(tmp_path, capsys, table=exporting(low), changed=changed)
    assert code == 1
    assert f"{c_includes.GIVEN}：stdbool.h（{giver}）" in out


def test_exported_header_is_not_unused(tmp_path: Path, capsys: pytest.CaptureFixture[str]) -> None:
    """渡すだけで自分では使わないヘッダーは、1回だけなら取り込んでよい"""
    changed = {
        "bsw/include/Low.h": '#include "Std_Types.h"\nvoid Low_Do(int isOn);\n',
        LOW_C: '#include "Low.h"\n\n#include <unistd.h>\n\nvoid Low_Do(int isOn)\n{\n    read(isOn);\n}\n',
    }
    code, out = run(tmp_path, capsys, table=exporting("Std_Types.h"), changed=changed)
    assert code == 0, out


# テストの C には、要らない取り込みの検査だけを当てる：（中身、出るはずの理由。空なら何も出ない）
BENCH = {"tests/unit/bench.h": '#include "Std_Types.h"\nvoid Bench_Reset(bool isOn);\n'}
IN_TESTS = {
    "使っていない標準ヘッダー": ("#include <stdio.h>\n", c_includes.UNUSED + "：stdio.h"),
    "使っていない製品のヘッダー": ('#include "Low.h"\n', c_includes.UNUSED + "：Low.h"),
    "使っていないテストのヘッダー": ('#include "bench.h"\n', c_includes.UNUSED + "：bench.h"),
    "ほかの取り込みが渡すヘッダー": (
        '#include "Std_Types.h"\n#include <stdbool.h>\nstatic Std_ReturnType Result;\nstatic bool IsOn;\n',
        c_includes.GIVEN + "：stdbool.h（Std_Types.h）",
    ),
    "層の境界と並び順は見ない": (
        '#include "Low.h"\n#include "bench.h"\n#include <stdio.h>\n'
        "void F(void)\n{\n    Bench_Reset(true);\n    (void)Low_Do(true);\n    printf(a);\n}\n",
        "",
    ),
    "表にないヘッダーと、直に取り込む C": ('#include "unity.h"\n#include "Low.c"\n', ""),
}


@pytest.mark.parametrize("name", IN_TESTS)
def test_needless_include_in_a_test_is_found(
    name: str, tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    text, expected = IN_TESTS[name]
    code, out = run(tmp_path, capsys, changed={**BENCH, "tests/unit/test_low.c": text})
    assert code == (1 if expected else 0), out
    assert expected in out


def test_code_made_by_others_is_not_read(tmp_path: Path, capsys: pytest.CaptureFixture[str]) -> None:
    table = TABLE + "made_by_others: [tests/model/generated/*]\n"
    changed = {"tests/model/generated/model.c": "#include <stdio.h>\n"}
    assert run(tmp_path, capsys, table=table, changed=changed)[0] == 0


def test_nothing_to_read_is_not_a_pass(tmp_path: Path) -> None:
    config = tmp_path / "table.yaml"
    config.write_text(
        "{modules: [], own: {}, exports: {}, base: [], standard: {}, outside: {}}", encoding="utf-8"
    )
    assert c_includes.main(["--root", str(tmp_path), "--config", str(config)]) == 1


def test_swc_may_use_only_the_rte() -> None:
    """守りの決まり1：SWC は Rte.h だけを使い、暗号・鍵・CAN を知らない。

    LockCheck.h は、同じ SWC を2つのファイルに分けた、その間の口。SWC の外のヘッダーは、Rte.h だけ
    """
    table = yaml.safe_load((c_includes.ROOT / "config/c_includes.yaml").read_text(encoding="utf-8"))
    (swc,) = [module for module in table["modules"] if module["name"] == "SWC"]
    inside = {path.name for path in c_includes.ROOT.glob("ecu_*/swc/*.h")}
    assert inside == {"LockCheck.h"}
    assert set(swc["may_use"]) - inside == {"Rte.h"}
    assert (swc["base"], swc["standard"], swc.get("outside")) == ([], False, None)
