# 危険の分析に値と理由を付け、安全の目標を要求につなぐ：設計とテストの一覧

Jira の課題：DTE-63

## 1. 直すもの

危険の分析は、見立てを文で書いただけで、けがの重さ（S）・場面の起こりやすさ（E）・避けにくさ（C）の値がない。安全の目標から要求・テストへの抜けも、見つけられない。

## 2. 設計

| 場所 | 変えること |
| --- | --- |
| `docs/standard/01-architecture.md` | 「対象の定義」の節：機能・境界・動作の状態・場面・前提・法規 |
| `docs/standard/02-requirements.md` | ソフトウェアの要求の表に「安全の目標」「ASIL」の列。割り当てた部品は、今ある「部品と要求とテストの対応」の表を使う（同じことを2か所に書かないため） |
| `docs/standard/06-safety-and-security.md` | 「危険な出来事」「値の理由」「安全の目標」「目標から要求とテストまで」の4つの表 |
| `docs/standard-mapping/` | 満たすようになった番号の判定を直す |
| `tests/docs/test_safety_goals.py`（新しい） | 値と、つながりを確かめる |

- 値と、SG-003 が高いほうの ASIL を引き継ぐこと、許される時間は、オーナーが確かめた（2026-12-29）
- 子どもを車に残して離れる場面（HE-006）を足した（オーナーの決定、2026-12-29）。予想できる誤った使い方で、暑さなどで命に関わる。安全の目標は SG-002 で、ASIL は A から B に上がる。このシステムには守りがないので、残るリスクに書く
- 開いたドアを施錠する場面（HE-001）は、けがのない締め出し（S0）とする（オーナーの決定、2026-12-29）。「閉めたドアが錠に当たって体を打つ」は、車で起こると確かめられなかったため。S0 の行は E・C・ASIL を付けず、テストもそれを確かめる
- レビューの指摘で、HE-006 に「開いたドアを施錠して、そのまま閉まる」を足し、SG-001 を ASIL A から B に上げた。キーも中に残した場合が最悪であることと、錠が開いたドアの施錠を受け付けるとみなす前提も書いた（オーナーの承認、2026-12-29）
- SG-004 の文は「走行中に、解錠しない」とする。キーの操作だけでなく、ソフトウェアの誤りによる解錠も含めるため
- S・E・C から ASIL を決める表は、3つの公開資料の36マスが一致した。規格の本文では確かめていない

## 3. 完了条件とテストの対応

| 完了条件の文（課題から） | 確かめるテスト |
| --- | --- |
| 全部の安全の目標に、S・E・C と理由がある | `test_every_event_has_values_and_reasons`・`test_goals_and_events_are_linked` |
| SG-002・SG-004 を見直した結果を書いた | `06` の「前の見立てからの見直し」を読む |
| 安全の目標から要求・テストへの抜けを、テストで見つけられる | `test_goals_and_requirements_are_linked_both_ways`・`test_lost_link_is_found`・`test_safety_requirement_has_a_test` |
| 値はオーナーが確かめた | 課題のコメントに、確かめた日と値を書く |

## 4. テストの一覧

置き場所は `tests/docs/test_safety_goals.py`。

| 確かめること | テスト |
| --- | --- |
| 危険な出来事のどれにも、場面・誤った動き・けが・S・E・C・ASIL・目標と、3つの値の理由がある | `test_every_event_has_values_and_reasons` |
| ASIL が、S・E・C の表と同じ。S0 の行には E・C・ASIL がない | `test_asil_follows_severity_exposure_controllability` |
| 目標のどれにも危険な出来事があり、その逆もある | `test_goals_and_events_are_linked` |
| 目標の ASIL は、危険な出来事と、引き継ぐ元の目標のうち、いちばん高いもの。安全な状態がある | `test_goal_has_the_highest_asil_of_its_events` |
| 目標の側と要求の側の、つながりが同じ | `test_goals_and_requirements_are_linked_both_ways` |
| つながりを片方だけ消すと、見つかる | `test_lost_link_is_found` |
| 要求のない目標には、範囲の外とする理由がある | `test_goal_without_requirement_says_why` |
| 要求の ASIL は、つながる目標のうち、いちばん高いもの | `test_requirement_has_the_highest_asil_of_its_goals` |
| 安全の要求には、テストの名前がある | `test_safety_requirement_has_a_test` |
| 今の作りの時間が、許される時間を超えない | `test_reaction_is_within_the_allowed_time` |

確かめないこと：S・E・C の値が場面に合うか（人が決める）。文書に書いた「今の作りの時間」が実測と合うか（ドアの期限は `test_rte.c`、車速は `06` の「残るリスク」の計算による）。
