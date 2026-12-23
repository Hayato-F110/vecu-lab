# 通信の守りの設計判断

コードはどれも [SecPdu.c](../../bsw/secpdu/SecPdu.c)。目次は [design-decisions.md](../design-decisions.md)。

## DD-001 認証の値を削らず、1フレームに全部入れる

**判断**：CAN FD の 32 バイトに、カウンター 8・暗号文 8・認証タグ（改ざんを見つけるための値）16 を、削らずに入れる。

```c
/* フレーム：[カウンター 8（ビッグエンディアン）][暗号文 n][認証タグ 16] */
if (length != (SECPDU_OVERHEAD + Bsw_Messages[i].payloadLength))
```

**採らなかったら**：従来の CAN は1フレーム 8 バイトなので、タグを 3 バイトほどに削ることになる。当てずっぽうで通る確率は、1回あたり 2の128乗分の1から、約1700万（2の24乗）分の1に上がる。カウンターも下の桁だけを送るので、受け手が上の桁を推測する処理が要り、桁上がりの前後で正規のフレームを断る不具合が入りやすい。

**落ちるテスト**：`test_tampering`（カウンター・暗号文・タグのどこを変えても断る）。C の側だけタグの長さを変えると、試験側の Python が作る 32 バイトのフレームと合わなくなり、解錠のテストも落ちる。

**車載でいうと**：SecOC の、切り詰めた認証値と切り詰めた新しさの値をやめて、全部を送る設定。

**ISO/SAE 21434 との対応**：なりすまし・改ざんの脅威への対策。タグの長さは、攻撃の実現しやすさの評価に効く。

## DD-002 宛先（CAN ID）も認証の対象に入れる

**判断**：CAN ID と data_id（メッセージの番号）を、AAD（暗号にはしないが、変えられたら分かる値）に入れる。

```c
PutBigEndian(&aad[0], message->canId, 4U);
PutBigEndian(&aad[4], message->dataId, 2U);
```

**採らなかったら**：同じ鍵を使う「窓を開ける」メッセージができたとする。攻撃者がそのフレームを録り、CAN ID だけを解錠のものに書き換えて流しても、中身とタグは正しいので、認証だけでは付け替えに気づけない。

**落ちるテスト**：`test_frame_for_other_message`。

**車載でいうと**：SecOC が認証の計算に Data ID を含めるのと同じ。

**ISO/SAE 21434 との対応**：なりすましの脅威への対策。

## DD-003 送り手は、カウンターを先に予約して保存する

```mermaid
flowchart LR
    subgraph tx["送り手"]
        a["保存<br/>1024個先まで"]:::main --> b["送る"]:::ok
    end
    subgraph rx["受け手"]
        c["認証"]:::main --> d["保存"]:::main --> e["SWC へ渡す"]:::ok
    end
    b --> c
    classDef ok fill:#dcefe0,stroke:#1a1a1a,color:#1a1a1a
    classDef ng fill:#fbdada,stroke:#c81414,color:#1a1a1a
    classDef main fill:#d9e8f7,stroke:#1a1a1a,color:#1a1a1a
```

**判断**：カウンターを 1024 個先まで保存してから送る。起動したら、保存した値の次から使う。

```c
/* 保存が先、送信があと。逆だと、保存の前に止まったとき同じ nonce を使う */
result = NvM_WriteCounter(message->dataId, current + COUNTER_RESERVE);
```

**採らなかったら**：送ったあとに保存すると、その間に電源が切れたとき、次の起動で同じカウンターを使う。カウンターは nonce（1回しか使ってはいけない値）の一部なので、同じ nonce で2つのフレームが作られる。AES-GCM では、2つを録った攻撃者が中身の差を知り、偽のタグを作る手がかりも得る。

逆に、1回ごとに保存すると安全だが、送るたびに書き込みが起きる。1024 個ずつの予約は、再起動で最大 1024 個を捨てる代わりに、書き込みを約1000分の1にする。

**落ちるテスト**：`test_sender_restart_does_not_reuse_counter`。

**車載でいうと**：フラッシュの書き換え回数を考えて、NvM への保存をまとめるのと同じ。

## DD-004 受け手は、カウンターを保存できてから渡す

**判断**：認証 → 保存 → RAM のカウンターを進める → SWC に渡す、の順にする。保存できなければ断る。

```c
if (NvM_WriteCounter(message->dataId, counter) != E_OK)
{
    Dem_Report("NVM_WRITE_FAILED", message->name);
}
else
{
    Counter[messageIndex] = counter;
```

**採らなかったら**：

- 保存しないと：`ecu_b` の電源を入れ直すとカウンターが昔の値に戻り、録っておいたフレームが「新しい」とみなされる。今は、解錠の要求は問い（DD-007）でも断るので、二重の守りになっている。問いを使わないメッセージと、開始の合図（UnlockStart）を守るのは、この保存だけ
- 認証の前に進めると：鍵を持たない攻撃者が、とても大きなカウンターの偽フレームを1つ流すだけで、正規のキーがずっと「古い」と断られる

**落ちるテスト**：前者は `test_replay_after_ecu_restart`、後者は `test_fake_large_counter_does_not_lock_out`。

**車載でいうと**：SecOC の新しさの値を、認証に通ったあとだけ更新し、電源を切っても残すこと。

**ISO/SAE 21434 との対応**：前者は再送、後者はサービス妨害の脅威への対策。
