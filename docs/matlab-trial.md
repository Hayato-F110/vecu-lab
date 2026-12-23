# MATLAB・Simulink の体験版の申し込み（DTE-21）

状態遷移を Simulink・Stateflow で書き、手書きの C と突き合わせる課題（DTE-21）で使う、30日の無料体験版の申し込み方。

- 調べた日：2026-12-23。画面や条件は変わることがある
- 申し込みは、オーナーが行う（外部サービスへの登録のため）
- **サインインしたあとの画面は、確かめていない**。この文書と違うときは、画面の表示に従い、違ったところを Claude に伝える

## 始める前の決まり

| 決まり | 理由 |
| --- | --- |
| **クレジットカードを求められたら、そこで止める** | 費用は0円と決めている。カードの要否と、自動で有料になるかは、公式ページに書かれていなかった |
| 会社のメール・会社名・会社の PC を使わない | 会社の情報を、このプロジェクトに入れない |
| 申し込んだ日を書き留める | 体験版は30日。30日を申し込みの日から数えるのか、使い始めた日から数えるのかは、書かれていなかった |

## 選ぶ製品

体験版の画面で、次をまとめて選ぶ。

| 優先 | 製品 | 要る理由 | 体験版の一覧 |
| --- | --- | --- | --- |
| 必須 | MATLAB、Simulink | すべての土台 | ある |
| 必須 | Stateflow | 状態遷移を設計する | ある |
| 必須 | MATLAB Coder、Simulink Coder | Embedded Coder で、モデルから C を作るのに要る | ある |
| 必須 | Simulink Copilot | AI にモデルの説明や提案をさせる | ある |
| 必須 | MATLAB Copilot | Simulink Copilot を使うのに要る | 確かめていない |
| 別に申し込む | Embedded Coder | 量産向けの C を作る | **見当たらない**（下の手順2） |
| あると良い | Simulink Test | モデルと C に同じ入力を入れて比べる | ある |
| あると良い | Simulink Coverage | 試験が、モデルのどこを通ったかを見る | 確かめていない |

AUTOSAR 向けの製品（AUTOSAR Blockset など）は選ばなくてよい。DTE-21 の完了条件に要らない。

## 手順

### 1. 体験版を申し込む

1. [体験版のページ](https://www.mathworks.com/campaigns/products/trials.html)を開き、「Get MATLAB」を押す
2. MathWorks アカウントでサインインする。なければ、個人のメールで作る
3. 連絡先を入れる。立場を選ぶ欄があれば、個人の学習に合うもの（Hobbyist など）を選ぶ
4. 製品を選ぶ画面が出たら、上の表の製品を選ぶ。選べない製品があれば、名前を書き留める

### 2. Embedded Coder を申し込む

1. [Embedded Coder の申し込みページ](https://www.mathworks.com/campaigns/products/trials.html?prodcode=EC)を開く
2. 欄を埋めて「Submit」を押す。立場は「Hobbyist」、目的は「個人の学習」とする
3. 担当者から連絡が来る（通常1営業日以内）

注意：

- 「Work or university email」（仕事か大学のメール）が必須の欄になっている。個人のメールで断られたら、**申し込まずに進める**。会社のメールは使わない
- 会社名の欄もある。空にできないときは「個人」と書き、会社名は書かない
- 調べたとき、ページに「今は受け付けられない」という意味の文が見えた。同じ表示が出たら、時間をおいて試す

### 3. 使う場所を決める

| 場所 | 良い点 | 注意 |
| --- | --- | --- |
| **個人の PC に入れる（おすすめ）** | Simulink Test が使える。リポジトリの C とつなぎやすい | 空き容量と時間が要る。必要な容量は、入れる画面で確かめる |
| MATLAB Online | 入れなくてよい。Stateflow と Simulink Copilot は、制限なしと書かれている | **Simulink Test は使えない** |

容量が足りなければ、MATLAB Online で始める。モデルと C の比較は、入力と出力のファイルを突き合わせて行う。

### 4. 使えることを確かめる

- [ ] MATLAB で `ver` と打つと、選んだ製品の名前が一覧に出る
- [ ] Simulink で、新しいモデルを作って保存できる
- [ ] Stateflow の Chart（状態遷移を描くブロック）を置ける
- [ ] Simulink Copilot を開ける
- [ ] Embedded Coder が使えるか（使えなくても進められる）

結果を Claude に伝える。例：「Copilot だけ使えない。ほかは OK。PC に入れた」

## Simulink Copilot を使うとき

- 質問と回答は、クラウドの AI で処理される。**架空のデータだけ**を入れる。公式の説明では、入れたデータを AI の学習には使わない
- 使える地域に制限がある。**日本で使えるかは書かれていなかった**
- 版で違いがある。R2026a は、モデルの説明や提案はするが、モデルを作る・直すことはしない。R2026b 以降は、別に入れてから使う

## 使えない製品があったとき

| 使えないもの | DTE-21 の進め方 |
| --- | --- |
| Embedded Coder | Stateflow のモデルと、今の手書きの C を比べる。完了条件は満たせる |
| Simulink Copilot | 使わずにモデルを作る。使えなかった理由を記録する |
| Simulink Test | 入力と出力をファイルに書き出し、突き合わせる |
| Stateflow | 作業を止め、進め方をオーナーと決め直す |

## 終わるとき

- 30日が過ぎる前に、モデルの図・入力と出力・測った結果を、画像とテキストで残す（期限のあとは、モデルを開けなくなるおそれがある）
- 有料版への切り替えの案内が来ても、契約しない

## 出典

- [体験版](https://www.mathworks.com/campaigns/products/trials.html)
- [Embedded Coder に必要な製品](https://www.mathworks.com/support/requirements/embedded-coder.html)、[Simulink から C を作るのに必要な製品](https://www.mathworks.com/help/ecoder/gs/code-generation-workflows-with-embedded-coder.html)
- [Simulink Copilot に必要な製品](https://au.mathworks.com/support/requirements/simulink-copilot.html)、[Simulink Copilot の FAQ](https://www.mathworks.com/products/simulink-copilot/faq.html)
- [MATLAB Online で使える製品と制限](https://www.mathworks.com/products/matlab-online/limitations.html)
- [モデルと C を比べるテスト（back-to-back）](https://www.mathworks.com/help/sltest/ug/back-to-back-equivalence-testing.html)
