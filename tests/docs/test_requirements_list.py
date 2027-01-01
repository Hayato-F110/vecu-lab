"""規格の要求の一覧（Excel）が、正本の CSV と同じ中身で、版と出典とフィルターを持つことを確かめる。"""

import csv
import re
import xml.etree.ElementTree as ET
import zipfile
from pathlib import Path

import pytest

FOLDER = Path(__file__).resolve().parents[2] / "docs" / "reference" / "requirements"
BOOK = FOLDER / "requirements.xlsx"
NS = {"m": "http://schemas.openxmlformats.org/spreadsheetml/2006/main"}
# シートの名前と、正本の CSV と、要求の件数（件数は、出典の一覧と突き合わせた数）
SHEETS = {
    "IATF_16949": ("iatf-16949.csv", 159),
    "ISO_26262": ("iso-26262.csv", 385),
    "MISRA_C": ("misra-c.csv", 223),
    "CERT_C": ("cert-c.csv", 305),
    "ISO_SAE_21434": ("iso-sae-21434.csv", 118),
    "Automotive_SPICE": ("automotive-spice.csv", 109),
}
# IATF 16949 の土台の ISO 9001:2015 の番号。公開の目次にある4〜10章の番号のうち、いちばん下のもの
ISO_9001 = """
4.1 4.2 4.3 4.4 5.1.1 5.1.2 5.2.1 5.2.2 5.3 6.1 6.2 6.3
7.1.1 7.1.2 7.1.3 7.1.4 7.1.5 7.1.6 7.2 7.3 7.4 7.5.1 7.5.2 7.5.3
8.1 8.2.1 8.2.2 8.2.3 8.2.4 8.3.1 8.3.2 8.3.3 8.3.4 8.3.5 8.3.6 8.4.1 8.4.2 8.4.3
8.5.1 8.5.2 8.5.3 8.5.4 8.5.5 8.5.6 8.6 8.7 9.1.1 9.1.2 9.1.3 9.2 9.3.1 9.3.2 9.3.3 10.1 10.2 10.3
""".split()
ADDED_BY_IATF = 103
OWN_WORDS = 55  # CERT C で、自分の要約を載せた番号
DIFFERS_FROM_OFFICIAL = 14  # そのうち、公式の訳はあるが、英語版の今の内容と違うもの


def read_csv(name: str) -> list[dict[str, str]]:
    with (FOLDER / name).open(encoding="utf-8", newline="") as f:
        return list(csv.DictReader(f))


def links_of(sheet: int) -> dict[str, str]:
    """シートのセルごとの、リンクの先。"""
    ident = "{http://schemas.openxmlformats.org/officeDocument/2006/relationships}id"
    with zipfile.ZipFile(BOOK) as z:
        rels = ET.fromstring(z.read(f"xl/worksheets/_rels/sheet{sheet}.xml.rels"))  # noqa: S314
        targets = {r.attrib["Id"]: r.attrib["Target"] for r in rels}
        root = ET.fromstring(z.read(f"xl/worksheets/sheet{sheet}.xml"))  # noqa: S314
        return {h.attrib["ref"]: targets[h.attrib[ident]] for h in root.iterfind(".//m:hyperlink", NS)}


def read_book() -> dict[str, tuple[list[list[str]], str]]:
    """シートごとに、行の文字と、フィルターの範囲を読む（Excel の部品を使わず、中の XML を読む）。"""
    with zipfile.ZipFile(BOOK) as z:
        top = ET.fromstring(z.read("xl/workbook.xml"))  # noqa: S314
        names = [s.attrib["name"] for s in top.iterfind(".//m:sheet", NS)]
        out = {}
        for i, name in enumerate(names, 1):
            root = ET.fromstring(z.read(f"xl/worksheets/sheet{i}.xml"))  # noqa: S314
            found = root.find("m:autoFilter", NS)
            rows = [
                ["".join(x.text or "" for x in c.iterfind(".//m:t", NS)) for c in row.iterfind("m:c", NS)]
                for row in root.iterfind(".//m:row", NS)
            ]
            out[name] = (rows, "" if found is None else found.attrib["ref"])
    return out


@pytest.fixture(scope="module")
def book() -> dict[str, tuple[list[list[str]], str]]:
    return read_book()


def test_book_has_a_sheet_for_each_standard(book):
    assert list(book) == ["はじめに", "版と出典", *SHEETS]


@pytest.mark.parametrize("sheet", SHEETS)
def test_sheet_equals_the_csv(book, sheet):
    name, count = SHEETS[sheet]
    source = read_csv(name)
    assert len(source) == count
    header, *rows = book[sheet][0]
    keys = list(source[0])
    assert header == [*keys, "出典", "規格と版", "並び順"]
    assert [r[: len(keys)] for r in rows] == [list(s.values()) for s in source]


@pytest.mark.parametrize("sheet", SHEETS)
def test_each_row_has_edition_and_source(book, sheet):
    """番号の始まりが、いちばん長く合う出典の、版・題名と、開けるリンクが載っている。"""
    sources = [r for r in read_csv("sources.csv") if r["シート"] == sheet]
    links = links_of(list(book).index(sheet) + 1)
    column = chr(ord("A") + book[sheet][0][0].index("出典"))
    for i, row in enumerate(book[sheet][0][1:], 2):
        origin = dict(zip(book[sheet][0][0], row, strict=True)).get("出どころ", "")
        mine = [s for s in sources if s["規格と版"].startswith(origin)]
        starts = [(start, s) for s in mine for start in s["番号の始まり"].split() or [""]]
        matched = [(len(start), s) for start, s in starts if row[0].startswith(start)]
        longest = max(length for length, _ in matched)
        (best,) = [s for length, s in matched if length == longest]  # 同じ長さで2つあれば、決められない
        assert row[-3:-1] == [best["出典"], best["規格と版"]]
        assert links[f"{column}{i}"] == best["URL"]
        assert best["URL"].startswith("https://")


def test_source_fits_how_sure_the_text_is(book):
    """学習ノートから推し量った番号だけが、学習ノートを出典にする。番号を確かめただけの資料は、出典にしない。"""
    header, *found = book["ISO_26262"][0]
    sure, source = header.index("確かさ"), header.index("出典")
    for row in found:
        assert (row[sure] == "学習ノートから推定") == ("学習ノート" in row[source]), row[0]
        assert "番号が実在することの確かめ" not in row[source], row[0]


def test_first_sheet_equals_the_sources(book):
    source = read_csv("sources.csv")
    assert book["版と出典"][0] == [list(source[0]), *(list(s.values()) for s in source)]


def test_numbers_are_attributed_to_the_document_that_was_read(book):
    """同じ部でも、読んだ資料が違う番号は、違う出典になる。"""
    found = {row[0]: row[-3] for row in book["ISO_26262"][0]}
    assert "NVIDIA" in found["8-9.4.1.1"]
    assert "SCADE" in found["8-表4-1a"]
    assert "試し読み" in found["8-7.4"]
    assert "S-CORE" in found["2-6.4.9.1"]
    assert "Synopsys" in found["2-6.4.9"]


def test_all_sheets_have_a_filter_over_all_rows(book):
    for name, (rows, ref) in book.items():
        assert re.fullmatch(rf"A1:[A-Z]+{len(rows)}", ref), name


@pytest.mark.parametrize("sheet", SHEETS)
def test_numbers_are_unique_and_every_row_has_text(sheet):
    rows = read_csv(SHEETS[sheet][0])
    numbers = [r["番号"] for r in rows]
    assert len(numbers) == len(set(numbers))
    assert all(r["番号"] and r["内容"] for r in rows)


def test_iatf_has_the_requirements_of_iso_9001_under_it():
    """IATF 16949 は ISO 9001 に足す形の規格なので、足した分だけでは使えない。"""
    rows = read_csv("iatf-16949.csv")
    assert [r["番号"] for r in rows if r.get("出どころ") == "ISO 9001"] == ISO_9001
    assert sum(r["出どころ"] == "IATF 16949" for r in rows) == ADDED_BY_IATF
    places = [tuple(map(int, r["番号"].split("."))) for r in rows]
    assert places == sorted(places)


def test_own_words_in_cert_c_say_why():
    """公式の訳を載せていない番号は、理由が備考で分かる。"""
    own = [r for r in read_csv("cert-c.csv") if r["文の出どころ"] != "公式の訳"]
    assert len(own) == OWN_WORDS
    assert all(r["備考"] for r in own)
    assert sum(r["備考"].startswith("公式訳とは異なる") for r in own) == DIFFERS_FROM_OFFICIAL


@pytest.mark.parametrize("sheet", SHEETS)
def test_every_row_has_clause_and_subclause(sheet):
    rows = read_csv(SHEETS[sheet][0])
    assert list(rows[0])[:4] == ["番号", "条項", "サブクローズ", "内容"]
    assert all(r["条項"] and r["サブクローズ"] for r in rows)


def number_of(row: dict[str, str]) -> str:
    """サブクローズの先頭の番号。"""
    return re.match(r"[0-9.]+", row["サブクローズ"])[0]


@pytest.mark.parametrize("sheet", SHEETS)
def test_every_subclause_has_japanese_words(sheet):
    """番号だけで終わらず、日本語の題名か、題名がない・確かめられない印が付く。同じ番号には同じ題名。"""
    rows = read_csv(SHEETS[sheet][0])
    assert [r["番号"] for r in rows if not re.search(r"[ぁ-んァ-ヶ一-龠]", r["サブクローズ"])] == []
    names = {(r["条項"], r["サブクローズ"]) for r in rows}
    assert len(names) == len({(c, re.split(r"[ （]", s)[0]) for c, s in names if s[0].isdigit()}) + sum(
        not s[0].isdigit() for _, s in names
    )


def test_subclause_agrees_with_the_number():
    """番号から分かる規格では、条項とサブクローズが番号と食い違わない。"""
    for r in read_csv("iso-26262.csv"):
        part, number = r["番号"].split("-", 1)
        chapter = number_of(r).split(".")[0]
        assert r["条項"].startswith(f"第{part}部 {chapter} "), r["番号"]
        if not number.startswith("表"):
            assert f"{number}.".startswith(f"{number_of(r)}."), r["番号"]
    for r in read_csv("iatf-16949.csv"):
        assert f"{r['番号']}.".startswith(f"{number_of(r)}."), r["番号"]
        assert r["条項"].split()[0] == r["番号"].split(".")[0]
    for r in read_csv("iso-sae-21434.csv"):
        assert int(r["条項"].split()[0]) == int(r["番号"].split("-")[1]), r["番号"]
    for r in read_csv("automotive-spice.csv"):
        assert r["番号"].rsplit(".", 1)[0] in r["サブクローズ"].split()
    for r in read_csv("cert-c.csv"):
        assert f"（{r['番号'][:3]}）" in r["サブクローズ"]
        assert r["サブクローズ"].startswith(r["条項"][:3])
    for r in read_csv("misra-c.csv"):
        assert r["サブクローズ"] == f"{r['番号']}（題名なし）"


def test_clause_titles_of_iso_26262_are_the_japanese_ones_of_jari():
    """条項の題名は、JARI の概要図の日本語。同じ章には、同じ題名が付く。"""
    found = {r["番号"]: r["条項"] for r in read_csv("iso-26262.csv")}
    assert found["2-6.4.6"] == "第2部 6 プロジェクト依存の安全管理"
    assert found["6-表6-1a"] == "第6部 8 ソフトウェアユニット設計及び実装"
    assert found["9-7.4.1"] == "第9部 7 従属故障の分析"
    titles = set(found.values())
    assert len(titles) == len({" ".join(t.split()[:2]) for t in titles})
    assert any("JARI" in r["出典"] for r in read_csv("sources.csv"))


def test_first_sheet_explains_the_book(book):
    """Excel だけを開いた人に、目的・使ってよい範囲・件数・確かさの意味が分かる。"""
    rows = book["はじめに"][0]
    assert rows == [
        list(read_csv("introduction.csv")[0]),
        *(list(r.values()) for r in read_csv("introduction.csv")),
    ]
    text = "\n".join("".join(r) for r in rows)
    assert "準拠していることを意味しない" in text
    items = {r[1]: r[2] for r in rows}
    for sheet, (name, count) in SHEETS.items():
        assert f"{count}件" in items[sheet]
        for value in {r.get("確かさ", "") for r in read_csv(name)} - {""}:
            assert value in items, value
            if sheet == "ISO_26262":
                assert f"{value}{sum(r['確かさ'] == value for r in read_csv(name))}" in items[sheet]


def test_layout_keeps_the_number_in_sight(book):
    """横へ動かしても番号が見え、印刷では見出しが毎ページに出る。"""
    with zipfile.ZipFile(BOOK) as z:
        top = z.read("xl/workbook.xml").decode()
        for i, name in enumerate(book, 1):
            text = z.read(f"xl/worksheets/sheet{i}.xml").decode()
            assert 'paperSize="9"' in text, name
            if name in SHEETS:
                assert 'topLeftCell="B2"' in text, name
    assert top.count("_xlnm.Print_Titles") == len(book)


def test_the_same_word_does_not_mean_two_things():
    """「構成」は構成管理だけ、「未確認」は中身が分からないものだけに使う。"""
    for name, _ in SHEETS.values():
        for r in read_csv(name):
            assert "ポインター" not in r["内容"], r["番号"]
            assert not re.search("動かない面|動く面|の線", r["内容"]), r["番号"]
            if r.get("確かさ") == "未確認":
                assert r["内容"].startswith("番号だけが分かる"), r["番号"]
    for r in read_csv("automotive-spice.csv"):
        assert "構成" not in r["サブクローズ"] + r["内容"] or r["番号"].startswith("SUP.8"), r["番号"]
    for r in read_csv("iso-26262.csv"):
        assert "構成" not in r["内容"] or r["番号"].startswith("8-"), r["番号"]


def test_sentences_tell_the_rows_apart():
    """内容の列だけで、行を区別できる（中身が分からないものを除く）。"""
    for name, _ in SHEETS.values():
        texts = [r["内容"] for r in read_csv(name) if not r["内容"].startswith("番号だけが分かる")]
        assert sorted({t for t in texts if texts.count(t) > 1}) == [], name


def test_tables_come_right_after_the_clause_that_cites_them():
    numbers = [r["番号"] for r in read_csv("iso-26262.csv")]
    place = {n: i for i, n in enumerate(numbers)}
    assert place["6-10.4.3"] < place["6-表11-1a"] < place["6-10.4.4"]
    assert place["8-11.4.5"] < place["8-表3"] < place["8-11.4.7"] if "8-表3" in place else True
    chapters = [r["サブクローズ"] for r in read_csv("cert-c.csv")]
    assert chapters == sorted(chapters, key=lambda s: (s.startswith("Rec"), s.split()[1]))
