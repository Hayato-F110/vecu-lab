# 規格の要求の一覧

車載の6つの規格の、要求の番号と日本語の内容を、規格ごとに一覧にしたもの。見るときは [requirements.xlsx](requirements.xlsx)（規格ごとのシート、全シートにフィルター、行ごとに版と出典）。
**この一覧は、規格に準拠していることを意味しない。規格の本文の代わりにもならない**。

| シート | 規格と版 | 件数 | 内容の確かさ |
| --- | --- | --- | --- |
| IATF_16949 | IATF 16949:2016 | 103 | 番号と題名は、公開の比較表で確かめた。内容は自分の要約。2025年11月までに出た公式の解釈（SI 27〜30）は入れていない |
| ISO_26262 | ISO 26262:2018（第2版） | 246 | 第6部と、第8部の6章・9章は、公開資料で中身まで確かめた。ほかの部は、公開されている目次の題名だけ（列「確かさ」）。第1・10・11・12部は入れていない |
| MISRA_C | MISRA C:2025 | 223 | 番号・分類・道具だけで判定できるかは、検査の道具の説明書と一致。内容は自分の要約 |
| CERT_C | SEI CERT C Coding Standard | 305 | 256件は JPCERT/CC の公式の訳。49件は自分の要約（理由は列「備考」） |
| ISO_SAE_21434 | ISO/SAE 21434:2021 | 118 | 番号は公開の一覧と一致。32件は、中身を公開資料で確かめられなかった（列「確かさ」が「未確認」） |
| Automotive_SPICE | Automotive SPICE PAM 4.1 | 109 | 番号は公式の PDF と一致。内容は自分の要約 |

## 直すとき

正本は、このフォルダの CSV。Excel は手で直さず、CSV を直して `uv run --script tools/requirements_xlsx.py` で作り直す。
CSV と Excel が同じことは、[test_requirements_list.py](../../../tests/docs/test_requirements_list.py) が確かめる。

## 出典と使用許諾

- 出典の URL と利用の条件は、[sources.csv](sources.csv)（Excel では、シート「版と出典」）。2026-12-28 に取得した
- CERT C 以外は、規格の原文も公式の訳も写していない。番号と、自分の言葉の要約だけを載せた
- CERT C の訳：[JPCERT/CC の日本語版](https://jpcertcc.github.io/secure-coding-standards-ja/)（[GitHub](https://github.com/JPCERTCC/secure-coding-standards-ja) のコミット `ba9c9343c2fc`）から、題名だけを写した。© 2026 Carnegie Mellon University。使用許諾は [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)。SEI の監訳を受けた訳ではない
