# 規格の要求の一覧

車載の6つの規格の、要求の番号と日本語の内容を、規格ごとに一覧にしたもの。見るときは [requirements.xlsx](requirements.xlsx)（規格ごとのシート、全シートにフィルター、行ごとに版と出典）。先頭のシート「はじめに」に、使い方・確かさの意味・番号の読み方・言葉の対応がある（元は [introduction.csv](introduction.csv)）。
**この一覧は、規格に準拠していることを意味しない。規格の本文の代わりにもならない**。

| シート | 規格と版 | 件数 | 内容の確かさ |
| --- | --- | --- | --- |
| IATF_16949 | IATF 16949:2016 と、土台の ISO 9001:2015 | 159 | IATF が足した要求103件と、**土台の ISO 9001:2015 の4〜10章の要求56件**。列「出どころ」で分けられる。IATF は、番号・題名・要求の文を公開の比較表で読んだ。ISO 9001 は、番号と題名を公開の目次で、内容を公開の解説で読んだ。**規格の本文では確かめていない**。どちらも内容は自分の要約。2016年版のあとの公式の解釈（SI）での変更は入れていない |
| ISO_26262 | ISO 26262:2018（第2版） | 385 | 列「確かさ」で5つに分けた（下の表）。中身まで186、対応表から推定64、学習ノートから推定38、題名だけ87、未確認10。第7部は、中身を読める公開資料が見つからず、題名だけ。第1・10・11・12部、各部の4章まで、題名が「一般」だけの節は入れていない |
| MISRA_C | MISRA C:2025 | 223 | 番号・分類・道具だけで判定できるかは、検査の道具の説明書と一致。内容は、見出しの意味を自分の言葉で書いた。かっこの中の例は、自分の知識で足した |
| CERT_C | SEI CERT C Coding Standard | 305 | 250件は JPCERT/CC の公式の訳。55件は自分の要約（訳がない41件と、訳が今の英語版と違う14件。列「備考」） |
| ISO_SAE_21434 | ISO/SAE 21434:2021 | 118 | 番号は公開の一覧と一致。19件は短い題だけを確かめた（列「確かさ」が「題名だけ」）。7件は、公開資料で確かめられなかった（「要約は裏付けなし」） |
| Automotive_SPICE | Automotive SPICE PAM 4.1 | 109 | SYS.1〜5・SWE.1〜6・SUP.1/8/9/10・MAN.3/5・REU.2 の実施項目（BP）だけ。PAM 4.1 にある ACQ.4・SPL.2・VAL.1・HWE.1〜4・MLE.1〜4・SUP.11・PIM.3・MAN.6 と、能力の段階の項目（GP）は入れていない。番号は公式の PDF と一致。内容は自分の要約 |

列「条項」と「サブクローズ」の決め方（**サブクローズの日本語の題名は、公開の目次の英語の題名を自分で日本語にしたもの**。公式の訳とは確かめていない。IATF 16949 は JIS Q 9001 の目次の言葉に寄せたので、公式の題名と同じものもありうる。目次に題名がない番号は「（題名なし）」）：

| シート | 条項 | サブクローズ |
| --- | --- | --- |
| ISO_26262 | 部と章。日本語の題名は、[JARI の「ISO 26262の概要図」](https://www.jari.or.jp/research-content/mobility/training-consulting/functional-safety/)のもの（第8部16章の「ISO 262626」は書き誤りと見て直した）。公式の訳（JIS など）と同じかは確かめていない | 章の下の番号（3つ目の数字まで）。表の項目は、その表を引く条項。第6部の表15は、引く条項を確かめられず 11.4 まで |
| IATF_16949 | 章 | 章の下の番号（3つ目の数字まで）。ISO 9001 は、公開の目次に題名があるいちばん下の番号で1行にした。題名のない番号の要求は、上の番号の行に含む（例：是正処置の 10.2.1・10.2.2 は、10.2 の行） |
| ISO_SAE_21434 | 章 | 章の下の番号と題名。11章と12章の5件は、章の下の番号を確かめられず「（サブクローズは未確認）」（要求の番号は一致） |
| Automotive_SPICE | PAM 4.1 の節（工程群） | 工程ごとの節の番号 |
| CERT_C | Rules と Recommendations。規格に条項の番号はない | 公式のページの章（例：Rule 06） |
| MISRA_C | Directives と Rules のまとまり。本文の章の番号は確かめていない | Directive・Rule の番号（列「番号」と同じ）。短い題名は、読んだ公開資料になかった |

**ISO 9001:2015 は廃止され、今の版は ISO 9001:2026**（[ISO の公式ページ](https://www.iso.org/standard/62085.html)を2026-12-28 に確認）。IATF 16949:2016 の土台は2015年版なので、2015年版で作った。IATF 16949 の新しい版が出たら、両方を見直す。2015年版への追補（Amd 1:2024）と、2026年版での変更は入れていない。

列「確かさ」の意味（IATF 16949・MISRA C・CERT C・Automotive SPICE は、列がなく、上の表に書いた）：

| 確かさ | 意味 |
| --- | --- |
| 中身まで | 条項の中身を説明する公開資料（ISO の試し読み、道具の会社の解説など）を読んで要約した |
| 対応表から推定 | 条項の番号と対応する工程や成果物の文書（Eclipse S-CORE・Ferrocene・Slint。第4部 6.4.2 だけは第5部の本文）から、中身を推し量った。**規格の本文の説明は読んでいないので、判断の根拠に使わない** |
| 学習ノートから推定 | 条項の番号が付いた、個人の公開の学習ノート1つ（AutomotiveNotes）だけから、中身を推し量り、短い題だけを書いた。**ほかの資料で裏付けていないので、判断の根拠に使わない** |
| 題名だけ | 公開されている目次の題名（ISO/SAE 21434 は、公開の開発プロセス AVCDL の対応の文書にある短い題）だけを読んだ。ISO/SAE 21434 の要約は、題より詳しい所を裏付けていない |
| 未確認 | 番号があることだけが分かる。内容は書いていない。GitHub で番号を探すと、規格や、それを元にした中国の国家標準（GB/T 34590）の全文の写しに見えるファイルがあるが、読んでいない。規格を載せる許可の表示が見つからず、中国の[公式の公開の仕組み](https://openstd.samr.gov.cn/bzgk/gb/)も、国際規格を元にした標準（GB/T 34590 はこれに当たる）は題名などの情報だけを公開すると書いているため。ISO の著作権のページは読めず、確かめられていない |
| 要約は裏付けなし | 内容は書いてあるが、正しいことを公開資料で裏付けられていない（ISO/SAE 21434 だけ） |

## GitHub の公開資料での裏付け

2026-12-31 に、要求の番号で GitHub のコードを検索し、この一覧と比べた。規格の全文の写しに見えるファイルは、読んでいない。

比べた資料には、ライセンスの表示があるものを選んだ。**例外は2つ**：AutomotiveNotes（個人の公開の学習ノート）と Threat-Radar tmodel（TARA の調べの報告）には、利用の許可の表示がない。この2つだけを元にした44件（ISO 26262 の38件・ISO/SAE 21434 の6件）は、**何についての要求かが分かるだけの短い題**にした。元の文の訳に近い要約を載せないため（オーナーの決定、2026-12-31）。詳しい中身は、`sources.csv` の出典で読む。

確かめた根拠：著作物は「思想又は感情を創作的に表現したもの」で、訳す権利は元の著者が持つ（[著作権法](https://laws.e-gov.go.jp/law/345AC0000000048) 2条・27条）。アイデアや、誰が書いても同じになる文は、著作物から除かれる（[文化庁の著作権テキスト](https://www.bunka.go.jp/seisaku/chosakuken/seidokaisetsu/pdf/94383901_01.pdf)）。GitHub で公開されていても、ライセンスがなければ、自由には使えない（[GitHub の説明](https://docs.github.com/en/repositories/managing-your-repositorys-settings-and-features/customizing-your-repository/licensing-a-repository)）。法律の専門家には確かめていない。

| 規格 | 比べた資料 | 結果 | 一覧を変えた所 |
| --- | --- | --- | --- |
| ISO 26262 | Eclipse S-CORE・Ferrocene・Slint・standards-atlas・AutomotiveNotes | 番号だけだった要求の多くに、推定の内容を付けた。残りは「未確認」10件 | 列「確かさ」。「題名だけ」の87件は、新しい資料がなく、変えていない |
| ISO/SAE 21434 | Threat-Radar tmodel・AVCDL | 「裏付けなし」のうち、中身か短い題を確かめられたものを直した | 列「確かさ」。残りは下の7件 |
| MISRA C:2025 | [rumoca_lean](https://github.com/CogniPilot/rumoca_lean)（Apache-2.0、`7d05bd07fcdf`）・[threadx-loongarch64](https://github.com/zuwasi/threadx-loongarch64)（MIT、`a84105a5`） | 番号は、前の資料で223件全部、後の資料で219件が一致。後の資料にない4件（Dir 1.1・1.2・2.1・3.1）は、前の資料にある | なし |
| IATF 16949 | [review-council](https://github.com/BLB3DPrinting/review-council)（MIT、`1d11fd72dc1f`） | IATF が足した103件のうち、102件の番号が一致 | なし |
| ISO 9001:2015 | [omgbwa-yasse/skills](https://github.com/omgbwa-yasse/skills)（MIT、`a56bc190173d`）・[iso-skills](https://github.com/mhmtacikel/iso-skills)（Apache-2.0、`7d7865b161d8`） | 56件の番号が、2つを合わせると全部一致（前の資料で53件、後の資料で49件。残りは、上の番号にまとめて書いてあるとみられる） | なし |

番号の一致は、要約の中身が正しいことまでは示さない。どの資料も、規格を作った団体のものではない。

ISO/SAE 21434 で、要約の裏付けが見つからなかった7件：RC-05-10・RC-05-13・RC-05-15・RC-05-16・PM-06-13・RC-07-05・RC-10-06。7件とも「勧める」「してよい」の項目で、「しなければならない」（RQ）ではない。

## 直すとき

正本は、このフォルダの CSV。Excel は手で直さず、CSV を直して `uv run --script tools/requirements_xlsx.py` で作り直す。
CSV と Excel が同じこと（版と出典を含む）は、[test_requirements_list.py](../../../tests/docs/test_requirements_list.py) が確かめる。

## 出典と使用許諾

- 出典の URL と利用の条件は、[sources.csv](sources.csv)（Excel では、シート「版と出典」）。2026-12-28 に取得した
- CERT C 以外は、規格の本文は写していない。番号・日本語の題名と、自分の言葉の要約だけを載せた。MISRA C は見出しが1文と短いので、要約の意味は見出しに近い
- ISO 26262 の「対応表から推定」：[Eclipse S-CORE の工程の文書](https://github.com/eclipse-score/process_description)（コミット `2d56850b67e9`、[Apache License 2.0](https://www.apache.org/licenses/LICENSE-2.0)）の対応づけを読んだ。文は写していない
- CERT C の訳：[JPCERT/CC の日本語版](https://jpcertcc.github.io/secure-coding-standards-ja/)（[GitHub](https://github.com/JPCERTCC/secure-coding-standards-ja) のコミット `ba9c9343c2fc`）から、題名だけを写した。© 2026 Carnegie Mellon University。使用許諾は [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)。SEI の監訳を受けた訳ではない
