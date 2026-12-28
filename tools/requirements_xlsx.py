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
from openpyxl.styles import Alignment, Font, PatternFill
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
    "規格と版": 30,
    "番号": 15,
    "条項": 34,
    "サブクローズ": 30,
    "節": 32,
    "内容": 70,
    "備考": 60,
    "出典": 45,
    "出典の URL": 50,
    "URL": 60,
}
WIDTHS |= {"URL": 60, "利用の条件": 60, "シート": 20}
FONT = "Meiryo UI"


def read(name: str) -> list[dict[str, str]]:
    with (FOLDER / name).open(encoding="utf-8", newline="") as f:
        return list(csv.DictReader(f))


def source_of(number: str, sources: list[dict[str, str]]) -> dict[str, str]:
    """番号の始まりが、いちばん長く合う出典を選ぶ。始まりは、空白で区切って複数書ける。空なら、どの番号にも合う。"""
    matched = [
        (len(start), i)
        for i, s in enumerate(sources)
        for start in s["番号の始まり"].split() or [""]
        if number.startswith(start)
    ]
    if not matched:
        raise SystemExit(f"NG 出典がない番号：{number}")
    return sources[max(matched)[1]]


def fill(ws: Worksheet, header: list[str], rows: list[list[str]]) -> None:
    ws.append(header)
    for row in rows:
        ws.append(row)
    for cells in ws.iter_rows():
        for cell in cells:
            cell.font = Font(name=FONT, size=10)
            cell.alignment = Alignment(vertical="top", wrap_text=True)
    for i, cell in enumerate(ws[1], 1):
        cell.font = Font(name=FONT, size=10, bold=True, color="FFFFFF")
        cell.fill = PatternFill("solid", fgColor="1F4E78")
        ws.column_dimensions[get_column_letter(i)].width = WIDTHS.get(header[i - 1], 18)
    ws.freeze_panes = "A2"  # 見出しの行を、下へ動かしても見えるようにする
    ws.auto_filter.ref = ws.dimensions
    ws.page_setup.orientation = "landscape"
    ws.sheet_properties.pageSetUpPr.fitToPage = True
    ws.page_setup.fitToHeight = 0


def main() -> None:
    sources = read("sources.csv")
    book = Workbook()
    first = book.active
    first.title = "版と出典"
    fill(first, list(sources[0]), [list(s.values()) for s in sources])
    for sheet, name in SHEETS.items():
        mine = [s for s in sources if s["シート"] == sheet]
        rows = read(name)
        out = []
        for row in rows:
            s = source_of(row["番号"], mine)
            out.append([s["規格と版"], *row.values(), s["出典"], s["URL"]])
        fill(book.create_sheet(sheet), ["規格と版", *rows[0], "出典", "出典の URL"], out)
        print(f"OK {sheet} {len(rows)}件")
    book.save(FOLDER / "requirements.xlsx")


if __name__ == "__main__":
    main()
