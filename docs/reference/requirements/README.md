# 規格の要求の一覧

車載の6つの規格の、要求の番号と日本語の内容を、規格ごとに一覧にしたもの。見るときは [requirements.xlsx](requirements.xlsx)（規格ごとのシート、全シートにフィルター、行ごとに版と出典）。
**この一覧は、規格に準拠していることを意味しない。規格の本文の代わりにもならない**。

| シート | 規格と版 | 件数 | 内容の確かさ |
| --- | --- | --- | --- |
| IATF_16949 | IATF 16949:2016 | 103 | IATF が足した要求だけ。**土台の ISO 9001:2015 の要求（是正処置の 10.2.1 など）は入れていない**。番号と題名は、公開の比較表で確かめた。内容は自分の要約。2025年11月までに出た公式の解釈（SI 27〜30）は入れていない |
| ISO_26262 | ISO 26262:2018（第2版） | 385 | 列「確かさ」で4つに分けた（下の表）。中身まで186、対応表から推定61、題名だけ87、未確認51。第7部は、中身を読める公開資料が見つからず、題名だけ。第1・10・11・12部、各部の4章まで、題名が「一般」だけの節は入れていない |
| MISRA_C | MISRA C:2025 | 223 | 番号・分類・道具だけで判定できるかは、検査の道具の説明書と一致。内容は自分の要約 |
| CERT_C | SEI CERT C Coding Standard | 305 | 250件は JPCERT/CC の公式の訳。55件は自分の要約（訳がない41件と、訳が今の英語版と違う14件。列「備考」） |
| ISO_SAE_21434 | ISO/SAE 21434:2021 | 118 | 番号は公開の一覧と一致。32件は、中身を公開資料で確かめられなかった（列「確かさ」が「未確認」） |
| Automotive_SPICE | Automotive SPICE PAM 4.1 | 109 | SYS.1〜5・SWE.1〜6・SUP.1/8/9/10・MAN.3/5・REU.2 の実施項目（BP）だけ。PAM 4.1 にある ACQ.4・SPL.2・VAL.1・HWE.1〜4・MLE.1〜4・SUP.11・PIM.3・MAN.6 と、能力の段階の項目（GP）は入れていない。番号は公式の PDF と一致。内容は自分の要約 |

列「条項」と「サブクローズ」の決め方（**サブクローズの日本語の題名は、公開の目次の英語の題名を自分で訳したもので、公式の訳ではない**。目次に題名がない番号は「（題名なし）」）：

| シート | 条項 | サブクローズ |
| --- | --- | --- |
| ISO_26262 | 部と章。日本語の題名は、[JARI の「ISO 26262の概要図」](https://www.jari.or.jp/research-content/mobility/training-consulting/functional-safety/)のもの（第8部16章の「ISO 262626」は書き誤りと見て直した）。公式の訳（JIS など）と同じかは確かめていない | 章の下の番号（3つ目の数字まで）。表の項目は、その表を引く条項。第6部の表15は、引く条項を確かめられず 11.4 まで |
| IATF_16949 | 章 | 章の下の番号（3つ目の数字まで） |
| ISO_SAE_21434 | 章 | 章の下の番号と題名。11章と12章の5件は「番号を確かめられなかった」 |
| Automotive_SPICE | PAM 4.1 の節（工程群） | 工程ごとの節の番号 |
| CERT_C | Rules と Recommendations。規格に条項の番号はない | 公式のページの章（例：Rule 06） |
| MISRA_C | Directives と Rules のまとまり。本文の章の番号は確かめていない | Directive・Rule の番号（列「番号」と同じ）。短い題名は、読んだ公開資料になかった |

ISO 26262 の列「確かさ」の意味：

| 確かさ | 意味 |
| --- | --- |
| 中身まで | 条項の中身を説明する公開資料（ISO の試し読み、道具の会社の解説など）を読んで要約した |
| 対応表から推定 | 条項の番号と対応する工程の文書（Eclipse S-CORE。第4部 6.4.2 だけは第5部の本文）から、中身を推し量った。**規格の本文の説明は読んでいないので、判断の根拠に使わない** |
| 題名だけ | 公開されている目次の題名だけを読んだ |
| 未確認 | 番号があることだけが分かる |

## 直すとき

正本は、このフォルダの CSV。Excel は手で直さず、CSV を直して `uv run --script tools/requirements_xlsx.py` で作り直す。
CSV と Excel が同じこと（版と出典を含む）は、[test_requirements_list.py](../../../tests/docs/test_requirements_list.py) が確かめる。

## 出典と使用許諾

- 出典の URL と利用の条件は、[sources.csv](sources.csv)（Excel では、シート「版と出典」）。2026-12-28 に取得した
- CERT C 以外は、規格の原文も公式の訳も写していない。番号と、自分の言葉の要約だけを載せた
- ISO 26262 の「対応表から推定」：[Eclipse S-CORE の工程の文書](https://github.com/eclipse-score/process_description)（コミット `2d56850b67e9`、[Apache License 2.0](https://www.apache.org/licenses/LICENSE-2.0)）の対応づけを読んだ。文は写していない
- CERT C の訳：[JPCERT/CC の日本語版](https://jpcertcc.github.io/secure-coding-standards-ja/)（[GitHub](https://github.com/JPCERTCC/secure-coding-standards-ja) のコミット `ba9c9343c2fc`）から、題名だけを写した。© 2026 Carnegie Mellon University。使用許諾は [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)。SEI の監訳を受けた訳ではない
