# 図の元（Mermaid）

文書に載せている図120個の元です。ほかの資料に使えるように、1つずつのファイルにしました。ライセンスはこのリポジトリと同じ [MIT](../../LICENSE) なので、著作権の表示を残せば、変えて使えます。

## 使い方

| 使いたい場所 | 方法 |
| --- | --- |
| GitHub・GitLab などの Markdown | ファイルの中身を、` ```mermaid ` と ` ``` ` の行ではさんで貼る |
| PowerPoint・Word | [Mermaid Live Editor](https://mermaid.live/) に中身を貼り、SVG か PNG で保存して入れる |
| 図を直したいとき | 上の Live Editor で、見ながら直す |

正本は文書の中の図です。文書の図を直したら、ここのファイルも同じ中身に直します。違っていると、検査（[tests/docs/test_diagrams.py](../../tests/docs/test_diagrams.py)）が落ちます。図を足したら、下の一覧にも足します。

形を PowerPoint で直接直したい図は、[学習マニュアル（PowerPoint）](../manual/vecu-lab-manual.pptx)にあります。

## 一覧

| ファイル | 図の中身 | 種類 | 載せている文書 |
| --- | --- | --- | --- |
| [system-overview.mmd](system-overview.mmd) | 全体：2つの ECU、CAN、攻撃者 | 流れ図 | [README.md](../../README.md) |
| [repository-structure.mmd](repository-structure.mmd) | 設定から実行ファイルとテストができるまで | 流れ図 | [README.md](../../README.md) |
| [architecture-context.mmd](architecture-context.mmd) | ECU の境界と、信頼できない範囲 | 流れ図 | [standard/01-architecture.md](../standard/01-architecture.md) |
| [architecture-layers.mmd](architecture-layers.mmd) | ソフトの層（SWC・RTE・BSW） | 流れ図 | [standard/01-architecture.md](../standard/01-architecture.md) |
| [unlock-sequence.mmd](unlock-sequence.mmd) | 1回の解錠の流れ | シーケンス図 | [standard/01-architecture.md](../standard/01-architecture.md) |
| [vehicle-speed.mmd](vehicle-speed.mmd) | 車速の流れと、解錠を断る条件 | シーケンス図 | [standard/01-architecture.md](../standard/01-architecture.md) |
| [requirement-links.mmd](requirement-links.mmd) | システムの要求とソフトの要求のつながり | 流れ図 | [standard/02-requirements.md](../standard/02-requirements.md) |
| [lock-states.mmd](lock-states.mmd) | 錠の状態の変わり方 | 状態遷移図 | [standard/02-requirements.md](../standard/02-requirements.md) |
| [five-gates.mmd](five-gates.mmd) | 届いたフレームを確かめる5つの関門 | 流れ図 | [standard/02-requirements.md](../standard/02-requirements.md) |
| [challenge-states.mmd](challenge-states.mmd) | 問いを出す側と答える側の、状態の変わり方 | 状態遷移図 | [standard/02-requirements.md](../standard/02-requirements.md) |
| [save-motion-states.mmd](save-motion-states.mmd) | 番号の保存と、車の状態の変わり方 | 状態遷移図 | [standard/02-requirements.md](../standard/02-requirements.md) |
| [key-update.mmd](key-update.mmd) | 鍵の更新の流れ | シーケンス図 | [standard/02-requirements.md](../standard/02-requirements.md) |
| [checks.mmd](checks.mmd) | 書いてから PR までの検査の順番 | 流れ図 | [standard/03-coding.md](../standard/03-coding.md) |
| [misra-scope.mmd](misra-scope.mmd) | MISRA C の検査をかける範囲 | 流れ図 | [standard/03-coding.md](../standard/03-coding.md) |
| [generator-pipeline.mmd](generator-pipeline.mmd) | YAML を確かめて C のコードを作る流れ | 流れ図 | [standard/04-config-and-generator.md](../standard/04-config-and-generator.md) |
| [one-value-flow.mmd](one-value-flow.mmd) | 1つの値が、設定からテストまで届く流れ | 流れ図 | [standard/04-config-and-generator.md](../standard/04-config-and-generator.md) |
| [event-and-state.mmd](event-and-state.mmd) | 1回読むと消える値と、残る値の違い | シーケンス図 | [standard/04-config-and-generator.md](../standard/04-config-and-generator.md) |
| [add-swc-steps.mmd](add-swc-steps.mmd) | SWC を1つ足す手順 | 流れ図 | [standard/04-config-and-generator.md](../standard/04-config-and-generator.md) |
| [traceability.mmd](traceability.mmd) | 脅威・要求・コード・テストのつなぎ方 | 流れ図 | [standard/05-process.md](../standard/05-process.md) |
| [issue-flow.mmd](issue-flow.mmd) | 1つの作業項目の流れ | 流れ図 | [standard/05-process.md](../standard/05-process.md) |
| [vulnerability-flow.mmd](vulnerability-flow.mmd) | 脆弱性の扱い | 流れ図 | [standard/05-process.md](../standard/05-process.md) |
| [defect-flow.mmd](defect-flow.mmd) | 不具合の扱い | 流れ図 | [standard/05-process.md](../standard/05-process.md) |
| [regulation-to-evidence.mmd](regulation-to-evidence.mmd) | 規制から証拠まで | 流れ図 | [standard/06-safety-and-security.md](../standard/06-safety-and-security.md) |
| [security-goals.mmd](security-goals.mmd) | 脅威・サイバーセキュリティの目標・要求のつながり | 流れ図 | [standard/06-safety-and-security.md](../standard/06-safety-and-security.md) |
| [remaining-risk.mmd](remaining-risk.mmd) | 対策のあとに残るリスクの決め方と、結果 | 流れ図 | [standard/06-safety-and-security.md](../standard/06-safety-and-security.md) |
| [risk-value.mmd](risk-value.mmd) | リスクの値の計算 | 流れ図 | [standard/06-safety-and-security.md](../standard/06-safety-and-security.md) |
| [replay-attack.mmd](replay-attack.mmd) | 再送を断る仕組みと、断れない場合 | シーケンス図 | [standard/06-safety-and-security.md](../standard/06-safety-and-security.md) |
| [safety-or-security.mmd](safety-or-security.mmd) | 安全とセキュリティがぶつかるときの決め方 | 流れ図 | [standard/06-safety-and-security.md](../standard/06-safety-and-security.md) |
| [safety-concept-reading.mmd](safety-concept-reading.mmd) | 安全の構想の、目標からテストまでのつながり | 流れ図 | [standard/11-safety-concept.md](../standard/11-safety-concept.md) |
| [safety-concept-goals.mmd](safety-concept-goals.mmd) | 安全の目標と、車の水準の要求 | 流れ図 | [standard/11-safety-concept.md](../standard/11-safety-concept.md) |
| [verification-stages.mmd](verification-stages.mmd) | 検証の段階と、落ちたときに調べる順番 | 流れ図 | [standard/12-verification.md](../standard/12-verification.md) |
| [key-first-write.mmd](key-first-write.mmd) | 最初に鍵を書く手順 | 流れ図 | [standard/10-key-procedures.md](../standard/10-key-procedures.md) |
| [key-erase.mmd](key-erase.mmd) | 鍵を消す手順 | 流れ図 | [standard/10-key-procedures.md](../standard/10-key-procedures.md) |
| [standard-reading-order.mmd](standard-reading-order.mmd) | 標準の文書を読む順番 | 流れ図 | [standard/README.md](../standard/README.md) |
| [first-hour.mmd](first-hour.mmd) | 最初の1時間でやること | 流れ図 | [standard/README.md](../standard/README.md) |
| [safety-plan-overview.mmd](safety-plan-overview.mmd) | 安全計画の節のつながり | 流れ図 | [standard/09-safety-plan.md](../standard/09-safety-plan.md) |
| [safety-origin.mmd](safety-origin.mmd) | 新しい開発か変更かの判断 | 流れ図 | [standard/09-safety-plan.md](../standard/09-safety-plan.md) |
| [safety-roles.mmd](safety-roles.mmd) | 安全の役割と、兼ねている所 | 流れ図 | [standard/09-safety-plan.md](../standard/09-safety-plan.md) |
| [safety-activities.mmd](safety-activities.mmd) | 安全の活動の順番と、まだないもの | 流れ図 | [standard/09-safety-plan.md](../standard/09-safety-plan.md) |
| [safety-gates.mmd](safety-gates.mmd) | 次の段階へ進む条件 | 状態遷移図 | [standard/09-safety-plan.md](../standard/09-safety-plan.md) |
| [safety-exception.mmd](safety-exception.mmd) | 構想がないときに、始めてよい作業項目の見分け方 | 流れ図 | [standard/09-safety-plan.md](../standard/09-safety-plan.md) |
| [safety-confirmation.mmd](safety-confirmation.mmd) | 証拠が足りるかの確かめと、残る穴 | 流れ図 | [standard/09-safety-plan.md](../standard/09-safety-plan.md) |
| [safety-history.mmd](safety-history.mmd) | 安全の活動を行った順番 | 年表 | [standard/09-safety-plan.md](../standard/09-safety-plan.md) |
| [safety-anomaly.mmd](safety-anomaly.mmd) | 安全の異常の扱い | 流れ図 | [standard/09-safety-plan.md](../standard/09-safety-plan.md) |
| [security-plan-overview.mmd](security-plan-overview.mmd) | サイバーセキュリティの計画の節のつながり | 流れ図 | [standard/08-security-plan.md](../standard/08-security-plan.md) |
| [security-roles.mmd](security-roles.mmd) | サイバーセキュリティの役割と、兼ねている所 | 流れ図 | [standard/08-security-plan.md](../standard/08-security-plan.md) |
| [security-activities.mmd](security-activities.mmd) | サイバーセキュリティの活動の順番と、まだないもの | 流れ図 | [standard/08-security-plan.md](../standard/08-security-plan.md) |
| [security-parts.mmd](security-parts.mmd) | 部品が、守りのどこに当たるか | 流れ図 | [standard/08-security-plan.md](../standard/08-security-plan.md) |
| [security-tailoring.mmd](security-tailoring.mmd) | 規格の活動を、行う・変える・省くの分け方 | 流れ図 | [standard/08-security-plan.md](../standard/08-security-plan.md) |
| [security-evaluation.mmd](security-evaluation.mmd) | 独立した評価を受けることに変える条件 | 流れ図 | [standard/08-security-plan.md](../standard/08-security-plan.md) |
| [security-disciplines.mmd](security-disciplines.mmd) | 関係する分野とのつなぎ方 | 流れ図 | [standard/08-security-plan.md](../standard/08-security-plan.md) |
| [security-information.mmd](security-information.mmd) | 情報を置いてよい所の見分け方 | 流れ図 | [standard/08-security-plan.md](../standard/08-security-plan.md) |
| [support-end.mmd](support-end.mmd) | サポートの終わりと、警告を出す条件 | 流れ図 | [SECURITY.md](../../SECURITY.md) |
| [security-policy.mmd](security-policy.mmd) | 設計上の方針 | 流れ図 | [SECURITY.md](../../SECURITY.md) |
| [sprint-schedule.mmd](sprint-schedule.mmd) | スプリントの日程 | ガントチャート | [backlog.md](../backlog.md) |
| [sprint-6.mmd](sprint-6.mmd) | スプリント6の作業項目の日程 | ガントチャート | [backlog.md](../backlog.md) |
| [hooks.mmd](hooks.mmd) | Claude Code の Hook が動く場面 | 流れ図 | [claude-setup.md](../claude-setup.md) |
| [counter-order.mmd](counter-order.mmd) | カウンターを保存する順番 | 流れ図 | [design/secure-communication.md](../design/secure-communication.md) |
| [background-save.mmd](background-save.mmd) | カウンターの保存を周期の外で進める | 流れ図 | [design/secure-communication.md](../design/secure-communication.md) |
| [safety-analysis-flow.mmd](safety-analysis-flow.mmd) | 安全分析の流れ：影響をたどる表と、原因をたどる木 | 流れ図 | [design/safety-analysis.md](../design/safety-analysis.md) |
| [safety-asil.mmd](safety-asil.mmd) | 危険から、部品の ASIL が決まるまで | 流れ図 | [design/safety-analysis.md](../design/safety-analysis.md) |
| [safety-structure.mmd](safety-structure.mmd) | 安全分析で調べた部品の構造 | 流れ図 | [design/safety-analysis.md](../design/safety-analysis.md) |
| [safety-common-causes.mmd](safety-common-causes.mmd) | 1つの原因で、一緒に失うもの | 流れ図 | [design/safety-analysis.md](../design/safety-analysis.md) |
| [fta-sg001.mmd](fta-sg001.mmd) | 原因の木：開いたドアを自動で施錠する | 流れ図 | [design/safety-analysis.md](../design/safety-analysis.md) |
| [stale-command.mmd](stale-command.mmd) | 古い施錠の指示が、開いたドアに出る流れ | シーケンス図 | [design/safety-analysis.md](../design/safety-analysis.md) |
| [fta-sg002.mmd](fta-sg002.mmd) | 原因の木：乗っている人が出られなくなる | 流れ図 | [design/safety-analysis.md](../design/safety-analysis.md) |
| [fta-sg003.mmd](fta-sg003.mmd) | 原因の木：決まった状態にならない | 流れ図 | [design/safety-analysis.md](../design/safety-analysis.md) |
| [fta-sg004.mmd](fta-sg004.mmd) | 原因の木：走行中に解錠する | 流れ図 | [design/safety-analysis.md](../design/safety-analysis.md) |
| [safety-lost-protections.mmd](safety-lost-protections.mmd) | 故障で外れる、攻撃への守り | 流れ図 | [design/safety-analysis.md](../design/safety-analysis.md) |
| [relock-guard.mmd](relock-guard.mmd) | 自動で施錠するときのドアの条件 | 流れ図 | [design/safety-and-faults.md](../design/safety-and-faults.md) |
| [manual-tick.mmd](manual-tick.mmd) | 周期を進める2つの方法 | 流れ図 | [design/build-and-test.md](../design/build-and-test.md) |
| [save-process.mmd](save-process.mmd) | カウンターの保存を別のプロセスに頼み、周期ごとに返事を見る順番 | 順番の図 | [test-plans/DTE-79.md](../test-plans/DTE-79.md) |
| [same-input.mmd](same-input.mmd) | 書き直しの前と後を、同じ入力で比べる | 流れ図 | [build-and-test.md](../design/build-and-test.md) |
| [same-key-check.mmd](same-key-check.mmd) | 起動のときに、同じ値の鍵がないかを確かめる順番 | 流れ図 | [test-plans/DTE-29.md](../test-plans/DTE-29.md) |
| [safety-concept-plan.mmd](safety-concept-plan.mmd) | 安全の構想で、足りなかったもの | 流れ図 | [test-plans/DTE-81.md](../test-plans/DTE-81.md) |
| [sg002-paths.mmd](sg002-paths.mmd) | 乗っている人が出られなくなる道筋 | 流れ図 | [test-plans/DTE-81.md](../test-plans/DTE-81.md) |
| [key-update-motion.mmd](key-update-motion.mmd) | 停車中だけ鍵を替えるための、SWC と BSW の分担 | 流れ図 | [test-plans/DTE-38.md](../test-plans/DTE-38.md) |
| [lock-retry.mmd](lock-retry.mmd) | 錠が動いたかの確かめと、出し直すかの決め方 | 流れ図 | [test-plans/DTE-84.md](../test-plans/DTE-84.md) |
| [unfinished-update.mmd](unfinished-update.mmd) | 更新の道具が覚える状態 | 状態遷移図 | [test-plans/DTE-91.md](../test-plans/DTE-91.md) |
| [speed-faults.mmd](speed-faults.mmd) | 車速が届かないときの、2つの ECU の故障の知らせ | 流れ図 | [test-plans/DTE-85.md](../test-plans/DTE-85.md) |
| [stopped-ecu.mmd](stopped-ecu.mmd) | ECU が止まったあと、遅れた周期を動かさずに番号だけを進める分かれ道 | 流れ図 | [test-plans/DTE-96.md](../test-plans/DTE-96.md) |
| [lost-while-stopped.mmd](lost-while-stopped.mmd) | ECU が止まったあとに、正しい相手を疑う理由 | シーケンス図 | [test-plans/DTE-102.md](../test-plans/DTE-102.md) |
| [skipped-ticks-use.mmd](skipped-ticks-use.mmd) | 止まった分の番号を、値の古さには数え、届かない時間には数えない分かれ道 | 流れ図 | [test-plans/DTE-102.md](../test-plans/DTE-102.md) |
| [start-without-lock.mmd](start-without-lock.mmd) | 起動で錠を動かさないときの状態の移り方 | 状態遷移図 | [test-plans/DTE-99.md](../test-plans/DTE-99.md) |
| [os-selection.mmd](os-selection.mmd) | OS を選ぶときの質問の順番 | 流れ図 | [os-selection.md](../os-selection.md) |
| [security-trace.mmd](security-trace.mmd) | 脅威ごとの突き合わせの結果 | 流れ図 | [reviews/security-trace.md](../reviews/security-trace.md) |
| [verification-review.mmd](verification-review.mmd) | 検証の計画の見直しの結果 | 流れ図 | [reviews/verification-plan.md](../reviews/verification-plan.md) |
| [timing-steps.mmd](timing-steps.mmd) | 計測の手順 | 流れ図 | [timing.md](../timing.md) |
| [timing-probe.mmd](timing-probe.mmd) | 処理の入口で時刻を取る仕組み | シーケンス図 | [timing.md](../timing.md) |
| [timing-max.mmd](timing-max.mmd) | 処理ごとの最大の時間と、10 ms の線 | 棒グラフ | [timing.md](../timing.md) |
| [timing-os.mmd](timing-os.mmd) | OS の違いによる、1周期の中央の時間 | 棒グラフ | [timing.md](../timing.md) |
| [timing-disk.mmd](timing-disk.mmd) | 鍵の置き場所による、書き込みの時間 | 棒グラフ | [timing.md](../timing.md) |
| [rule-review.mmd](rule-review.mmd) | 決まりの見直しの進め方 | 流れ図 | [rule-review-2027-01-02.md](../retro/rule-review-2027-01-02.md) |
| [driver-life.mmd](driver-life.mmd) | 製造から廃棄までの、車の一生 | アクティビティ図 | [driver-scenarios.md](../driver-scenarios.md) |
| [driver-use-cases.mmd](driver-use-cases.mmd) | だれが何をするか | ユースケース図（流れ図で代用） | [driver-scenarios.md](../driver-scenarios.md) |
| [driver-one-touch.mmd](driver-one-touch.mmd) | 1回触ると何が起きるか | アクティビティ図 | [driver-scenarios.md](../driver-scenarios.md) |
| [driver-states.mmd](driver-states.mmd) | ドライバーから見た車の状態 | 状態遷移図 | [driver-scenarios.md](../driver-scenarios.md) |
| [driver-factory.mmd](driver-factory.mmd) | 製造・出荷・納車 | シーケンス図 | [driver-scenarios.md](../driver-scenarios.md) |
| [driver-board.mmd](driver-board.mmd) | 乗る、乗らずに離れる | シーケンス図 | [driver-scenarios.md](../driver-scenarios.md) |
| [driver-exit.mmd](driver-exit.mmd) | 降りて施錠する、忘れ物に気づく | シーケンス図 | [driver-scenarios.md](../driver-scenarios.md) |
| [driver-second-touch.mmd](driver-second-touch.mmd) | 10秒の間にもう一度触る、2つの意味 | シーケンス図 | [driver-scenarios.md](../driver-scenarios.md) |
| [driver-rescue.mmd](driver-rescue.mmd) | 解錠されている車に、開けるつもりで触る | シーケンス図 | [driver-scenarios.md](../driver-scenarios.md) |
| [driver-drive.mmd](driver-drive.mmd) | 運転の開始から終了まで | シーケンス図 | [driver-scenarios.md](../driver-scenarios.md) |
| [driver-key-update.mmd](driver-key-update.mmd) | 鍵の交換と、片方だけ替わったとき | シーケンス図 | [driver-scenarios.md](../driver-scenarios.md) |
| [driver-fault-view.mmd](driver-fault-view.mmd) | 触ったあとに、ドライバーから見えること | アクティビティ図 | [driver-scenarios.md](../driver-scenarios.md) |
| [driver-stuck-sensor.mmd](driver-stuck-sensor.mmd) | 錠の入力が「解錠」に固まったとき | シーケンス図 | [driver-scenarios.md](../driver-scenarios.md) |
| [driver-restart.mmd](driver-restart.mmd) | 10秒を待つ間に ecu_b が再起動したとき | シーケンス図 | [driver-scenarios.md](../driver-scenarios.md) |
| [driver-attack-one-pass.mmd](driver-attack-one-pass.mmd) | 1回だけ通して、開いていた車を閉じさせる攻撃 | シーケンス図 | [driver-scenarios.md](../driver-scenarios.md) |
| [driver-attack.mmd](driver-attack.mmd) | 録った要求を流す攻撃 | シーケンス図 | [driver-scenarios.md](../driver-scenarios.md) |
| [driver-disposal.mmd](driver-disposal.mmd) | 車か ECU を手放すとき | アクティビティ図 | [driver-scenarios.md](../driver-scenarios.md) |
| [manual-key-conditions.mmd](manual-key-conditions.mmd) | エンジンスイッチと車速で、キーを受け付けるか、衝突のあとに開けるかの分かれ道 | 流れ図 | [manual-comparison.md](../manual-comparison.md) |
| [vehicle-functions.mmd](vehicle-functions.mmd) | 市販車にある入出力のうち、今あるもの・足す案があるもの | 構成図 | [vehicle-functions.md](../vehicle-functions.md) |
| [io-list.mmd](io-list.mmd) | ドアの錠とキーの入出力の全体 | 構成図 | [io-list.md](../io-list.md) |
| [behavior-table.mmd](behavior-table.mmd) | 決めた動きを入れたときの、錠の状態の移り変わり | 状態遷移図 | [behavior-table.md](../behavior-table.md) |
| [network-overview.mmd](network-overview.mmd) | 2つの ECU と、周りにつながるもの | 流れ図 | [network.md](../network.md) |
| [network-messages.mmd](network-messages.mmd) | CAN のメッセージの送り手・受け手・鍵 | 流れ図 | [network.md](../network.md) |
| [network-docker.mmd](network-docker.mmd) | PC とコンテナの中での動かし方 | 流れ図 | [network.md](../network.md) |
| [secoc-before-after.mmd](secoc-before-after.mmd) | CAN 通信の守りを直す前と、直したあとの流れ | 流れ図 | [test-plans/DTE-129.md](../test-plans/DTE-129.md) |
| [secoc-freshness-value.mmd](secoc-freshness-value.mmd) | 番号（新しさの値）の4つの部分 | 構成図 | [test-plans/DTE-129.md](../test-plans/DTE-129.md) |
| [secoc-modules.mmd](secoc-modules.mmd) | 通信の守りを直す部品 | 構成図 | [test-plans/DTE-129.md](../test-plans/DTE-129.md) |
