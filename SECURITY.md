# セキュリティの方針

vecu-lab は、個人の学習プロジェクトです。データはすべて架空で、実在の会社・ECU の情報は含みません。対象は `main` ブランチのコードです。

## 脆弱性の報告のしかた

脆弱性を見つけた場合は、**公開の Issue や Pull Request には書かず**、GitHub の「Security」タブの「Report a vulnerability」を使ってください（ボタンがない場合は、内容を書かずに、連絡がほしいことだけを Issue で知らせてください）。

再現の手順、影響、見つけたコミットを書いてください。個人の情報や、実在の会社・製品の情報は含めないでください。

- 受け取りの返事は、7日以内を目安にします
- 修正の期限は約束できません。影響が大きいものから対応します

## リスクを扱う方針

オーナーは、車のサイバーセキュリティのリスクがあることを認め、次の決まりで扱うことを約束します（オーナーの承認日：2026-12-30）。だれが・いつ・何をするかは、[08 サイバーセキュリティの計画](docs/standard/08-security-plan.md)にあります。

- **見つける**：新しい入口（CAN のメッセージ・入力）や、新しく守る情報を足すときは、設計の前に脅威を分析します
- **決める**：リスクごとに「避ける・減らす・分け合う・受け入れる」を選びます。受け入れるのは、理由と、減らす方法を書いたものだけです。決めるのはオーナーです
- **断る側に倒す**：確かめられない要求・壊れた鍵では、動かしません。人の安全とぶつかるときは、オーナーが1件ずつ決めて、表に残します
- **示す**：対策には、攻撃を断るテストと、正規の操作が通るテストを付けます
- **責任**：最後の責任はオーナーにあります。AI（Claude）は下書きと作業をし、リスクを受け入れる決定はしません
- **見直す**：スプリントの終わりと、弱点の報告を受けたときに、この方針と残るリスクを見直します

## サポートの終わり

直すのは `main` の最新だけです。前のコミットやフォークは直しません。

```mermaid
flowchart LR
    main["main の最新だけを直す"]:::ok --> w{"新しく分かった<br/>鍵なしで、解錠できる・<br/>鍵を替えられる<br/>鍵や個人の情報が出た<br/>部品が改ざんされた"}:::warn
    w -->|どれかに当たる| warn["直す前でも、README に<br/>「使わないでください」<br/>と書く"]:::ng
    main --> e{"学習が終わった・<br/>部品の検査を続けられない"}:::warn
    e -->|オーナーが決める| stop["README に、日付と<br/>「これからは直さない」<br/>を書く"]:::main
    stop --> read["リポジトリを<br/>読み取り専用にする"]:::base
    read --> after["そのあとの脆弱性は<br/>知らせない"]:::base
    classDef main fill:#d9e8f7,stroke:#1a1a1a,color:#1a1a1a
    classDef warn fill:#fde8d7,stroke:#1a1a1a,color:#1a1a1a
    classDef ok fill:#dcefe0,stroke:#1a1a1a,color:#1a1a1a
    classDef ng fill:#fbdada,stroke:#c81414,color:#1a1a1a
    classDef base fill:#efefed,stroke:#1a1a1a,color:#1a1a1a
```

- **終わりの決め方**：学習が終わったとき、または、部品の脆弱性の検査を続けられなくなったときに、オーナーが決めます
- **知らせ方**：README の最初に、日付と「これからは脆弱性を直さない」ことを書き、リポジトリを読み取り専用にします
- **終わったあとに残ること**：鍵を消す手順は [10](docs/standard/10-key-procedures.md#鍵を消す手順) にあります。使っている部品に新しい脆弱性が出ても、知らせません

**警告を出す条件**：次のどれかが新しく分かったら、直す前でも、README の最初に「使わないでください」と書きます（攻撃のしかたは書きません）。すでに分かっていて、[残るリスク](docs/standard/06-safety-and-security.md#残るリスク)に書いてあるものでは、書きません。警告を出すかはオーナーが決め、Claude が文を書いて PR にします。自動では書きません。

- 鍵がなくても、解錠できる・鍵を替えられる
- 鍵や個人の情報が、リポジトリか CI の記録に出ていた
- 使っている部品の改ざんが見つかった

## 設計上の方針

要点だけを書きます。正本は [02 要求](docs/standard/02-requirements.md) と [06 安全とセキュリティ](docs/standard/06-safety-and-security.md) です。

```mermaid
flowchart LR
    bus{{"CAN バス<br/>だれでも書ける"}}:::ng --> gate["復号・認証・再送の検知"]:::main -->|通ったものだけ| app["機能の部品<br/>SWC"]:::ok
    gate -->|断る| log["理由を記録"]:::base
    classDef main fill:#d9e8f7,stroke:#1a1a1a,color:#1a1a1a
    classDef ok fill:#dcefe0,stroke:#1a1a1a,color:#1a1a1a
    classDef ng fill:#fbdada,stroke:#c81414,color:#1a1a1a
    classDef base fill:#efefed,stroke:#1a1a1a,color:#1a1a1a
```

- 復号・認証・再送の検知を通った要求だけを、機能の部品（SWC）に渡します
- 鍵は、試験用も含めてリポジトリに入れません（この決まりの正本は [CLAUDE.md](CLAUDE.md)）
- 攻撃のテスト（再送・改ざん・なりすまし・大量のフレーム）を GitHub Actions で流します

すでに分かっている残るリスクは [docs/standard/06-safety-and-security.md](docs/standard/06-safety-and-security.md) にあります。
