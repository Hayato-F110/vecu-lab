# /// script
# requires-python = ">=3.13"
# dependencies = ["openpyxl==3.1.5"]
# ///
"""規格の要求の一覧（CSV）から、規格ごとのシートを持つ Excel を作る。

使い方：uv run --script tools/requirements_xlsx.py
正本は docs/reference/requirements/ の CSV。Excel は手で直さず、CSV を直して作り直す。
"""

import csv
from pathlib import Path

from openpyxl import Workbook
from openpyxl.cell import Cell
from openpyxl.styles import Alignment, Border, Font, PatternFill, Side
from openpyxl.utils import get_column_letter
from openpyxl.worksheet.worksheet import Worksheet

FOLDER = Path(__file__).resolve().parents[1] / "docs" / "reference" / "requirements"
SHEETS = {
    "IATF_16949": "iatf-16949.csv",
    "ISO_26262": "iso-26262.csv",
    "MISRA_C": "misra-c.csv",
    "CERT_C": "cert-c.csv",
    "ISO_SAE_21434": "iso-sae-21434.csv",
    "Automotive_SPICE": "automotive-spice.csv",
}
WIDTHS = {
    "規格と版": 36,
    "番号": 15,
    "番号の始まり": 40,
    "条項": 38,
    "サブクローズ": 40,
    "内容": 70,
    "種類": 11,
    "備考": 60,
    "出典": 60,
    "並び順": 9,
    "URL": 60,
    "利用の条件": 60,
    "シート": 20,
    "区分": 14,
    "項目": 24,
    "説明": 100,
}
FONT = "Meiryo UI"
LINE = Border(bottom=Side(style="hair", color="A6A6A6"))
# 確かさが低い行に気づけるように、薄い色を付ける
COLORS = {
    "対応表から推定": "FFF2CC",
    "学習ノートから推定": "FFF2CC",
    "題名だけ": "FFF2CC",
    "未確認": "F8CBAD",
    "要約は裏付けなし": "F8CBAD",
    "自分の要約": "FFF2CC",
}


def read(name: str) -> list[dict[str, str]]:
    with (FOLDER / name).open(encoding="utf-8", newline="") as f:
        return list(csv.DictReader(f))


def source_of(row: dict[str, str], sources: list[dict[str, str]]) -> dict[str, str]:
    """番号の始まりが、いちばん長く合う出典を選ぶ。始まりは、空白で区切って複数書ける。空なら、どの番号にも合う。

    1つのシートに2つの規格があるとき（列「出どころ」）は、規格の名前が合う出典だけから選ぶ。
    """
    number, origin = row["番号"], row.get("出どころ", "")
    matched = [
        (len(start), i)
        for i, s in enumerate(sources)
        for start in s["番号の始まり"].split() or [""]
        if s["規格と版"].startswith(origin) and number.startswith(start)
    ]
    if not matched:
        raise SystemExit(f"NG 出典がない番号：{number}")
    longest = max(matched)[0]
    found = [i for length, i in matched if length == longest]
    if len(found) > 1:
        raise SystemExit(f"NG 出典が1つに決まらない番号：{number}")
    return sources[found[0]]


def link(cell: Cell, url: str) -> None:
    cell.hyperlink = url
    cell.font = Font(name=FONT, size=10, color="0563C1", underline="single")


def fill(ws: Worksheet, header: list[str], rows: list[list[str | int]], freeze: str, printed: int) -> None:
    """表を書く。freeze より上と左は動かさない。printed は、印刷する列の数。"""
    ws.append(header)
    for row in rows:
        ws.append(row)
    for cells in ws.iter_rows():
        for cell in cells:
            cell.font = Font(name=FONT, size=10)
            cell.border = LINE
            # 規格のシートの、右に置いた長い列は折り返さない（折り返すと、内容が1行でも行が高くなる）
            is_long = "並び順" in header and header[cell.column - 1] in ("出典", "規格と版")
            cell.alignment = Alignment(vertical="top", wrap_text=not is_long)
            if cell.value in COLORS and header[cell.column - 1] in ("確かさ", "文の出どころ"):
                cell.fill = PatternFill("solid", fgColor=COLORS[cell.value])
    for i, cell in enumerate(ws[1], 1):
        cell.font = Font(name=FONT, size=10, bold=True, color="FFFFFF")
        cell.fill = PatternFill("solid", fgColor="1F4E78")
        ws.column_dimensions[get_column_letter(i)].width = WIDTHS.get(header[i - 1], 18)
    ws.freeze_panes = freeze
    ws.auto_filter.ref = ws.dimensions
    ws.page_setup.orientation = "landscape"
    ws.page_setup.paperSize = ws.PAPERSIZE_A4
    ws.sheet_properties.pageSetUpPr.fitToPage = True
    ws.page_setup.fitToHeight = 0
    ws.print_title_rows = "1:1"
    ws.print_area = f"A1:{get_column_letter(printed)}{ws.max_row}"
    ws.oddFooter.center.text = "&A　&P / &N"


def main() -> None:
    sources = read("sources.csv")
    book = Workbook()
    first = book.active
    first.title = "はじめに"
    # Excel だけを開いた人が最初に読む、使い方と言葉の説明
    guide = read("introduction.csv")
    fill(first, list(guide[0]), [list(g.values()) for g in guide], "A2", len(guide[0]))
    second = book.create_sheet("版と出典")
    fill(second, list(sources[0]), [list(s.values()) for s in sources], "A2", len(sources[0]))
    for i, s in enumerate(sources, 2):
        link(second.cell(i, list(s).index("URL") + 1), s["URL"])
    for sheet, name in SHEETS.items():
        mine = [s for s in sources if s["シート"] == sheet]
        rows = read(name)
        found = [source_of(row, mine) for row in rows]
        # 規格と版は、ほとんどの行で同じなので右に置き、番号と内容を先に見せる
        header = [*rows[0], "出典", "規格と版", "並び順"]
        out = [
            [*row.values(), s["出典"], s["規格と版"], i]
            for i, (row, s) in enumerate(zip(rows, found, strict=True), 1)
        ]
        ws = book.create_sheet(sheet)
        fill(ws, header, out, "B2", len(rows[0]))
        for i, s in enumerate(found, 2):
            link(ws.cell(i, header.index("出典") + 1), s["URL"])
        print(f"OK {sheet} {len(rows)}件")
    book.save(FOLDER / "requirements.xlsx")


if __name__ == "__main__":
    main()
