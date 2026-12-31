# 通信の守りの設計判断

コードは、断りがなければ [SecPdu.c](../../bsw/secpdu/SecPdu.c)（窓口と受ける側）。送る側は [SecPdu_Tx.c](../../bsw/secpdu/SecPdu_Tx.c)、保存を待つ分は [SecPdu_Held.c](../../bsw/secpdu/SecPdu_Held.c)、長さの確かめは [SecPdu_Parse.c](../../bsw/secpdu/SecPdu_Parse.c)、認証へ渡す値（AAD など）は [SecPdu_Bind.c](../../bsw/secpdu/SecPdu_Bind.c)。目次は [design-decisions.md](../design-decisions.md)。

## DD-001 認証の値を削らず、1フレームに全部入れる

**判断**：CAN FD の 32 バイトに、カウンター 8・暗号文 8・認証タグ（改ざんを見つけるための値）16 を、削らずに入れる。

```c
expected = (uint32_t)table.entries[index].payloadLength + SECPDU_OVERHEAD;
if (frame.length != expected)
{
    result->status = SECPDU_PARSE_BAD_LENGTH;
}
```

`SECPDU_OVERHEAD` は、カウンターの 8 と認証タグの 16 を足した長さ。1バイトでも違えば断る。

**採らなかったら**：従来の CAN は1フレーム 8 バイトなので、タグを 3 バイトほどに削ることになる。当てずっぽうで通る確率は、1回あたり 2の128乗分の1から、約1700万（2の24乗）分の1に上がる。カウンターも下の桁だけを送るので、受け手が上の桁を推測する処理が要り、桁上がりの前後で正規のフレームを断る不具合が入りやすい。

**落ちるテスト**：`test_tampering`（カウンター・暗号文・タグのどこを変えても断る）。C の側だけタグの長さを変えると、試験側の Python が作る 32 バイトのフレームと合わなくなり、解錠のテストも落ちる。

**車載でいうと**：SecOC の、切り詰めた認証値と切り詰めた新しさの値をやめて、全部を送る設定。

**ISO/SAE 21434 との対応**：なりすまし・改ざんの脅威への対策。タグの長さは、攻撃の実現しやすさの評価に効く。

## DD-002 宛先（CAN ID）も認証の対象に入れる

**判断**：CAN ID と data_id（メッセージの番号）を、AAD（暗号にはしないが、変えられたら分かる値）に入れる。

```c
SecPdu_PutBigEndian(&out->aad[0], message->canId, SECPDU_CAN_ID_LENGTH);
SecPdu_PutBigEndian(&out->aad[SECPDU_CAN_ID_LENGTH], message->dataId, SECPDU_DATA_ID_LENGTH);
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

**判断**：カウンターを 1024 個先まで保存してから送る。起動したら、保存した値の次から使う。保存するのは起動のときと、残りが半分になったとき（別のプロセスに頼む）。保存した範囲を使い切ったら、送らない。

```c
KeepReserved(messageIndex);
/* 保存が先、送信があと。逆だと、保存の前に止まったとき同じ nonce を使う */
ready = (current < ReservedTo[messageIndex]);
if (ready == false)
{
    Dem_Report("NVM_WRITE_FAILED", name);
}
```

**採らなかったら**：送ったあとに保存すると、その間に電源が切れたとき、次の起動で同じカウンターを使う。カウンターは nonce（1回しか使ってはいけない値）の一部なので、同じ nonce で2つのフレームが作られる。AES-GCM では、2つを録った攻撃者が中身の差を知り、偽のタグを作る手がかりも得る。

逆に、1回ごとに保存すると安全だが、送るたびに書き込みが起きる。1024 個ずつの予約は、再起動で最大 1024 個を捨てる代わりに、書き込みを約1000分の1にする。

ファイルの2つの欄の片方にだけ書くと、その欄があとから壊れたとき、前の予約の値に戻って同じ nonce を使う。だから、予約は両方の欄に書く。

**落ちるテスト**：`test_sender_restart_does_not_reuse_counter`。

**車載でいうと**：フラッシュの書き換え回数を考えて、NvM への保存をまとめるのと同じ。

## DD-004 受け手は、カウンターを保存できてから渡す

**判断**：認証 → 保存 → RAM のカウンターを進める → SWC に渡す、の順にする。保存できなければ断る。

```c
if (stored == false)
{
    Reject(messageIndex);
}
else
{
    /* カウンターを進めるのは、認証に通ったあとだけ（偽の大きな値で正規の要求を締め出させない） */
    AcceptedCounters[messageIndex] = held->counter;
    Release(messageIndex);
}
```

**採らなかったら**：

- 保存しないと：`ecu_b` の電源を入れ直すとカウンターが昔の値に戻り、録っておいたフレームが「新しい」とみなされる。今は、解錠の要求は問い（DD-007）でも断るので、二重の守りになっている。問いを使わないメッセージと、開始の合図（UnlockStart）を守るのは、この保存だけ
- 認証の前に進めると：鍵を持たない攻撃者が、とても大きなカウンターの偽フレームを1つ流すだけで、正規のキーがずっと「古い」と断られる

**落ちるテスト**：前者は `test_replay_after_ecu_restart`、後者は `test_fake_large_counter_does_not_lock_out`。

**車載でいうと**：SecOC の新しさの値を、認証に通ったあとだけ更新し、電源を切っても残すこと。

**ISO/SAE 21434 との対応**：前者は再送、後者はサービス妨害の脅威への対策。

## DD-007 解錠は、受け手が毎回出す問いに答えさせる

**判断**：キーを操作すると、`ecu_a` はまず開始の合図だけを送る。`ecu_b` は乱数の問い（毎回ちがう 8 バイトの値）を返し、その問いを含めて認証した解錠の要求だけを、200 ms 未満に1回だけ通す。流れの図は [01-architecture.md](../standard/01-architecture.md)。

コードは [Challenge.c](../../bsw/challenge/Challenge.c) と [SecPdu_Bind.c](../../bsw/secpdu/SecPdu_Bind.c)。問いは解錠のフレームに入れず、認証の計算（AAD）にだけ含めるので、フレームは 32 バイトのまま。

```c
if (fresh.challenge != NULL)
{
    (void)memcpy(&out->aad[SECPDU_AAD_BASE_LENGTH], fresh.challenge, CHALLENGE_LENGTH);
    out->aadLength = SECPDU_AAD_MAX_LENGTH;
}
```

**採らなかったら**：DD-004 のカウンターは「前に使ったか」しか見分けられない。

1. 攻撃者が、キーの操作で出た解錠のフレームを録り、同時に妨害して `ecu_b` に届かないようにする
2. 持ち主は「反応しなかった」と思って立ち去る
3. 攻撃者があとでそのフレームを流す。`ecu_b` は初めて見るカウンターなので「新しい」と判断し、解錠する

問いがあると、3 の時点では問いの期限が切れているか、別の問いに替わっているので断る。

`ecu_a` の側にも守りが要る。頼んでいない問いにも答える作りだと、攻撃者は止めておいた開始の合図を流して `ecu_b` に新しい問いを出させ、`ecu_a` に答えを作らせることができる。だから、自分が操作を受けて待っている間に、1回だけ答える。

**代わりに受け入れたこと**：解錠に3つのフレームの往復が要る。1つでも届かないと解錠できず、もう一度の操作が要る。また、開始の合図と答えをそれぞれ期限の直前まで止めれば、解錠を約 0.4 秒（保存も遅ければ 0.6 秒）までは遅らせられる（[06-safety-and-security.md](../standard/06-safety-and-security.md) の「残るリスク」）。

**落ちるテスト**：`test_held_frame_is_rejected_later`（止めておいた解錠のフレーム）、`test_held_start_does_not_make_ecu_a_answer`（止めておいた開始の合図）、`test_challenge_window_is_200ms`（期限の境目）。

**車載でいうと**：診断の SecurityAccess（サービス 0x27）で、ECU が出したシードに、鍵を知る側だけが答えられるのと同じ形。

**ISO/SAE 21434 との対応**：妨害してから流す攻撃（TS-006）への対策。

## DD-008 鍵の更新は更新専用の鍵で守り、保存し終えたらすぐ替える

**判断**：解錠用の鍵を替えるフレームは、ECU ごとに別の「更新専用の鍵」で暗号化・認証する。新しい鍵を保存できたら、その場で使い始め、新しい鍵で作った返事を送る。

コードは [Csm.c](../../bsw/csm/Csm.c) と [KeyM.c](../../bsw/keym/KeyM.c)。

```c
/* 保存が先、使い始めるのがあと。逆だと、電源を入れ直したときに前の鍵へ戻る */
result = NvM_WriteKey(keyId, value);
if (result == E_OK)
{
    (void)memcpy(Slots[i].value, value, CSM_KEY_LENGTH);
}
```

**採らなかったら**：

- 解錠用の鍵で更新も守ると：解錠用の鍵が漏れたとき、本来は鍵を替えれば止められる。ところが攻撃者も同じ鍵で「正しい」更新を作れるので、先に自分の鍵へ替えられ、持ち主のほうが締め出される
- 保存の前に使い始めると：保存に失敗したまま新しい鍵で動く。電源を入れ直すと前の鍵に戻り、もう片方の ECU と鍵が合わず解錠できない。漏れたはずの前の鍵も、また使えるようになる
- 前の鍵をしばらく残すと：両方の ECU を順に替える間も解錠できて便利だが、その間は、漏れた鍵を持つ攻撃者も解錠できる
- 前の鍵で出した問いを残すと：更新の前に始めたやり取りが、更新のあとまで続く。だから、替えた時点で問いと待ちをすべて取り消す

**代わりに受け入れたこと**：片方の ECU だけ替わった間は解錠できない。更新の道具が、返事が来るまで送り直して直す。更新専用の鍵そのものを替える手順は、まだない。

**落ちるテスト**：`test_update_attacks` の「解錠用の鍵で作った更新」、`test_store_failure_then_retry`（保存の失敗）、`test_old_key_frames_are_rejected`（前の鍵）、`test_challenge_before_update_is_dead`（前の問い）。

**車載でいうと**：AUTOSAR の KeyM・Csm の役割。通信に使う鍵と、それを書き換えるための鍵を分けるのは、SHE（車載マイコンの鍵の保管部品）の MASTER_ECU_KEY と同じ考え方。

**ISO/SAE 21434 との対応**：鍵の漏れが見つかったあとの対応（鍵を替えて被害を止める）を可能にする。

## DD-013 カウンターは別のプロセスに保存させ、周期を止めない

```mermaid
flowchart LR
    subgraph 今の形
        a["認証"]:::main --> b["持っておき、<br/>保存を頼む"]:::main --> c["次の周期へ"]:::ok
        c --> d["保存できたら、<br/>届いた順に渡す"]:::ok
    end
    subgraph 前の形
        e["認証"]:::main --> f["保存が終わるまで<br/>待つ（周期も<br/>10秒も止まる）"]:::ng --> g["渡す"]:::main
    end
    classDef ok fill:#dcefe0,stroke:#1a1a1a,color:#1a1a1a
    classDef ng fill:#fbdada,stroke:#c81414,color:#1a1a1a
    classDef main fill:#d9e8f7,stroke:#1a1a1a,color:#1a1a1a
```

**判断**：「保存できてから渡す」（DD-004）は変えずに、待つ場所だけを周期の外に出す。

コードは [SecPdu_Held.c](../../bsw/secpdu/SecPdu_Held.c) と [NvM.c](../../bsw/platform/NvM.c)。

```c
sameTick = DataDelivered && (DeliveredTick == now);
mustWait = sameTick && (Bsw_Messages[messageIndex].role == BSW_ROLE_KEY_UPDATE);
ready = (status != NVM_BUSY) && (!mustWait);
```

保存を進めるのは、メッセージごとに1つの、別のプロセス（[NvM_Worker.c](../../bsw/platform/NvM_Worker.c)）。ECU とはメモリーを分け合わず、頼みごとと返事だけをやり取りする。返事は、頼んだとおりかを確かめてから信じる。

```c
isMine = (reply.blockId == job->request.blockId) && (reply.value == job->request.value) &&
         (reply.written <= job->request.count);
```

**採らなかったら**：

- 周期の中で待つと：保存（fsync）1回に 80 ms かかるとき、再ロックが最大 0.72 秒遅れた。その間は解錠のまま。22 ms 以上では、解錠の手順が 200 ms に間に合わない（2026-12-24 に測った）
- 同じメモリーを使うスレッドに任せると（前の形）：使えるかが環境で変わる。同じ変数を同時に触らない順番を、人が守り続ける必要があり、破ってもテストで落ちるとは限らない
- プロセスを、鍵を読んだあとに作ると：鍵の写しが、保存のプロセスの全部に残る（ecu_b なら8つ）。だから、鍵より先に作り、途中で異常終了しても作り直さない
- 起動し直したときに、前の保存の終わりを待たないと：残っていたプロセスが、新しい番号 12 を古い 11 で上書きする。次の起動で 11 に戻り、録っておいた 12 の更新が、もう一度通る。だから、最長5秒待つ（SWR-048）
- 保存できた順に渡すと：先に届いた車速（走行中）を、あとから届いた解錠の要求が追い越す。1つ前の「停車中」で、走り出した車を解錠しうる
- 持つ時間に上限がないと：何秒も前の「停車中」を、いま届いた値として使う。だから 200 ms 以上かかったら渡さない
- 古さを、保存が終わって渡すときにだけ見ると：32ビットの時計は約497日で一周するので、保存がそこまで止まると、古い解錠の要求や鍵の更新が、時間内に届いたように見えて渡る。保存を待つ間は、古い車速と新しい鍵もメモリーに残る。だから、毎周期見て、200 ms たった周期に捨て、番号だけを残す
- 遅れた車速を、ただ捨てると：「走行中」が届いたと分かっているのに、前の「停車中」で解錠する。だから車速を「分からない」にする
- 「停車中か」を、渡すときだけ見ると：走行中に届いた鍵の更新が、保存を待つ間に停車して通る
- 待つ間に捨てたフレームの番号を忘れると：走行中に送り直された鍵の更新を録っておき、停車してから流すと通る。だから、捨てた番号も覚えて保存する
- 前の周期に届いた車速を渡した周期に、鍵の更新も渡すと：SWC が新しい車速で「走行中」と知らせる前に、鍵が替わる。だから更新は次の周期まで待たせる（`sameTick`）

**代わりに受け入れたこと**：動きが「頼む」と「終わったあと」に分かれ、間に起きること（鍵が替わる、次のフレームが届く、操作し直す）を1つずつ決める必要が出た。鍵そのものの保存は、停車中だけなので、今も終わるまで待つ。

**落ちるテスト**：`test_slow_save.py` の全部（保存だけを遅くする）、`test_save_process.py`（本物のプロセス）、[test_nvm_reply.c](../../tests/unit/test_nvm_reply.c)（壊れた返事）、[test_held.c](../../tests/unit/test_held.c)（保存の終わりをテストが決める）。

**車載でいうと**：NvM の `NvM_WriteBlock` で頼み、`NvM_GetErrorStatus` が `NVM_REQ_PENDING` でなくなるのを周期の処理で待つのと同じ形。

## DD-009 車速も問いに答えさせ、古くなったら「分からない」にする

**判断**：車速は、解錠と同じく、問いに答えたものだけを使う。最後に受け取ってから 500 ms たったら、前の値を捨てて「分からない」にする。走行中と「分からない」の間は、解錠の要求を断る。

古い値を捨てるコードは、生成器が作る。元は [Rte.c.j2](../../tools/vecugen/templates/Rte.c.j2)、500 ms は [system.yaml](../../config/system.yaml) の `max_age_ms`。

```jinja
    now = Os_GetTick();
    age = now - ReceivedTick_{{ p.id }};
    if (age >= {{ p.max_age_macro }})
    {
        /* 古い値を信じ続けない。書き換えておくので、時計が一周しても生き返らない */
        Buffer_{{ p.id }} = {{ p.type | upper }}_{{ p.initial }};
    }
```

断る側は [SmartUnlock.c](../../ecu_b/swc/SmartUnlock.c)。「走行中でなければ通す」ではなく、停車中と分かったときだけ通す。

**採らなかったら**：

- 問いがないと：攻撃者が、停車中の車速のフレームを少しずつ遅らせて流し続ける。カウンターは増えているので「新しい」と見分けがつかず、車が走り出しても `ecu_b` は「停車中」を信じ、走行中に解錠する
- 期限がないと：攻撃者は、車速のフレームを止めるだけでよい。最後の「停車中」が残り、走行中に解錠できる
- 「分からない」を停車中とみなすと：車速のセンサーが壊れた車が、走行中に解錠する

**代わりに受け入れたこと**：車速が届かない間は、停車中でも解錠できない。車速のたびに問いの往復があるので、CAN のフレームが3倍になる。

**落ちるテスト**：`test_held_speed_is_rejected_later`（止めておいた車速）、`test_speed_age_window_is_500ms`（期限）、`SWR042_expired_value_never_revives`（時計の一周）、`SWR043_unknown_speed_is_denied`（分からないとき）。

**車載でいうと**：受信の期限の監視（AUTOSAR の COM の Deadline Monitoring）で、期限を過ぎた信号を初期値に置き換えるのと同じ。

**ISO/SAE 21434 との対応**：脅威は、なりすましだけでなく「止める・遅らせる」も含めて分析する。

## DD-010 鍵の更新は停車中だけ受ける

**判断**：走行中か車速が分からない間は、正しい鍵の更新でも断る。走行中かどうかは SWC が決めて BswM（車の状態を持つ部品）に知らせ、鍵を替えてよいかは BSW の KeyM（鍵の更新の部品）が決める。

コードは [BswM.c](../../bsw/bswm/BswM.c) と [KeyM.c](../../bsw/keym/KeyM.c)。

```c
if (known == true)
{
    CurrentMotion = motion;
}
else
{
    CurrentMotion = BSWM_MOTION_UNKNOWN; /* 決まりにない値で、前の「停車中」を残さない */
}
```

**採らなかったら**：

- いつでも替えると：走行中に片方の ECU だけ鍵が替わり、走っている間に通信が切れる
- 「替えてよいか」を SWC に答えさせると：鍵の決まりが SWC に入る。SWC の誤り1つで、鍵の守りが外れる
- 決まりにない値を無視すると：SWC が壊れた値を知らせても、前の「停車中」が残り、走行中の更新を通す

**代わりに受け入れたこと**：知らせは前の周期のものなので、更新の判断は解錠より1周期（10 ms）遅れる。

**落ちるテスト**：`test_denied_when_moving`、`test_unknown_speed_does_not_keep_stopped`、`SWR036_undefined_value_is_unknown`。

**車載でいうと**：診断で、車速が 0 でないと書き込みのセッションに入れない条件と同じ。条件の値はアプリケーションが出し、受けるかは Dcm・BswM が決める。

## DD-011 車速は、車速専用の鍵で守る

**判断**：車速の3つのメッセージは、解錠用とは別の鍵を使う。設定は [system.yaml](../../config/system.yaml) の `key`。

```yaml
  - name: VehicleSpeed
    can_id: 0x140
    data_id: 0x0140
    key: SPEED
```

**採らなかったら**：解錠用の鍵で車速も守ると、鍵の更新が途中で止まる。`ecu_a` の鍵だけを替えた時点で、`ecu_b` は車速の認証に失敗し、車速が「分からない」になる。すると `ecu_b` の鍵の更新は「停車中と分からない」ので断られ続け、2つの ECU の鍵がずれたまま直せなくなる。

**代わりに受け入れたこと**：配る鍵が1つ増える。車速の鍵を替える手段は、まだない。

**落ちるテスト**：`test_speed_flows_between_updates`（片方だけ替えた間も車速が届く）、`test_unlock_key_cannot_make_speed`（解錠用の鍵で作った車速を断る）。

**車載でいうと**：SecOC で、鍵をメッセージの用途ごとに分けるのと同じ。1つの鍵の更新が、ほかの機能を止めない。

## SWR-037 同じ値の鍵が2つあれば起動しない

**判断**：ECU が持つ鍵のどれか2つが同じ値なら、CAN に何も送らずに止まる。

コードは [KeyM.c](../../bsw/keym/KeyM.c)。

```c
same = false;
if (firstKeyId != secondKeyId)
{
    same = Csm_AreKeysEqual(firstKeyId, secondKeyId);
}
```

**採らなかったら**：用途ごとに鍵を分けても（DD-008・DD-011）、書き込む工程で同じ値を2つ入れると、分けた意味がなくなる。更新専用の鍵が解錠用の鍵と同じなら、解錠用の鍵が漏れたとき、攻撃者は鍵を自分のものに替えられる。動きはふつうに見えるので、試験でも市場でも気づけない。

**代わりに受け入れたこと**：書き込みの誤り1つで ECU が動かない。黙って動くより、工程で見つかるほうを選んだ。

**落ちるテスト**：`test_same_keys_stop_start`、`SWR037_any_same_pair_stops_start`。

**車載でいうと**：出荷の検査で、全部の ECU に同じ試験用の鍵が残っていないかを確かめるのに当たる。

## SWR-010 復号に失敗した出力を消す

**判断**：認証に失敗したら、エラーを返すだけでなく、復号の出力の置き場を 0 で消す。

コードは [Crypto.c](../../bsw/crypto/Crypto.c)。

```c
if (error == 0)
{
    result = E_OK;
}
else
{
    /* 認証に通っていない平文を残さない。wolfSSL は、失敗した出力の中身を決めていない */
    Crypto_Wipe(output, in.inputLength);
}
```

**採らなかったら**：攻撃者が作ったフレームでも、出力の置き場には、復号の途中の値が残りうる。今のコードは戻り値を見て捨てるので、すぐに解錠はされない。しかし、あとから戻り値の確かめを1つ忘れると、認証に通っていない値がそのまま「解錠の要求」になる。消しておけば、忘れても中身は 0 になる。

**代わりに受け入れたこと**：断るたびに、消す処理が1回増える。

**落ちるテスト**：`SWR010_failed_decrypt_clears_output`。正しいフレームの中身を消さないことは `SWR010_valid_decrypt_keeps_plaintext` が見る。

**車載でいうと**：SecOC の確かめに落ちた PDU を、上の層の置き場に残さないのと同じ。

**ISO/SAE 21434 との対応**：守りを重ねる設計（1つの誤りで破れないようにする）。

## SWR-045 閉じた標準入力を、先に埋める

**判断**：標準入力・標準出力・標準エラー（0〜2番）が閉じたまま起動したら、ほかのファイルを開く前に、その番号を `/dev/null`（何も出てこないファイル）で埋める。できなければ起動しない。

コードは [EcuM_Standard.c](../../bsw/platform/EcuM_Standard.c)。

```c
state = fcntl(number, F_GETFD);
isClosed = ok && (state < 0);
if (isClosed == true)
{
    opened = open("/dev/null", O_RDWR);
    ok = (opened == number);
}
```

**採らなかったら**：Linux は、ファイルや通信の口を開くと、空いているいちばん小さい番号を付ける。標準入力が閉じていると、CAN の口が0番、つまり標準入力の番号になる。攻撃者が、暗号化していないフレームに `set key_input 1`（キーを押した、という入力の行）を入れて流すと、`ecu_a` はそれをキーの操作として読む。そして、正しい鍵で暗号化した解錠の要求を、自分で送ってしまう。暗号の守りは1つも破られていないのに、ドアが開く。

**代わりに受け入れたこと**：`/dev/null` が開けない環境では起動しない。その場合のテストはない。

**落ちるテスト**：`test_can_frame_is_not_read_as_input`、`SWR045_closed_numbers_become_dev_null`。

**車載でいうと**：試験用の入力の口が、設定の誤りで通信の線につながるのに当たる。量産では、試験用の口そのものを外す。

**ISO/SAE 21434 との対応**：攻撃の道筋の分析で、起動の条件や OS のふるまいも入口に数える例。

## SWR-046 保存のファイルは、ふつうのファイルだけを開く

**判断**：鍵とカウンターのファイルは、リンク・名前付きパイプ・フォルダなら開かない。書くときの仮のファイルは、残っていれば消し、必ず新しく作る。

コードは [NvM_File.c](../../bsw/platform/NvM_File.c)。

```c
/* リンクをたどらない。名前付きパイプの相手を待たない（ふつうのファイルの読み書きは、変わらない） */
flags = access | (uint32_t)O_NOFOLLOW | (uint32_t)O_NONBLOCK | (uint32_t)O_CLOEXEC;
```

仮のファイルは、すでにあれば失敗にする（`O_EXCL`）。先に置かれたリンクの先へ書かず、ゆるい権限も引き継がない。

```c
flags = (uint32_t)O_WRONLY | (uint32_t)O_CREAT | (uint32_t)O_EXCL | (uint32_t)O_CLOEXEC;
```

**採らなかったら**：

- 仮のファイルの名前で、先にリンクを置かれると：ECU はリンクの先のファイルを、鍵やカウンターの中身で上書きして壊す
- 仮のファイルを、だれでも読める権限で先に置かれると：その権限のまま、新しい鍵が書かれる
- 名前付きパイプを置かれると：相手が来るまで開く処理が戻らず、起動が止まる

**代わりに受け入れたこと**：置き場所のフォルダに書ける人が、ファイルそのものを替えるのは防げない。持ち主と権限も確かめない（[06-safety-and-security.md](../standard/06-safety-and-security.md) の「残るリスク」）。

**落ちるテスト**：`test_leftover_new_file_is_replaced`、`test_odd_stored_file_stops_start`、`SWR046_does_not_write_through_link`、`SWR046_pipe_is_not_factory_state`。

**車載でいうと**：NvM のブロックを読む前に、そこが本当に決めた領域かを確かめるのに当たる。Linux を積んだ ECU では、このまま当てはまる。

**規格との対応**：CERT C の、ファイルの扱い（FIO）の決まり。

## SWR-047 終わるときに、メモリーの鍵を消す

**判断**：正常に終わるときと起動に失敗したときに、鍵の表と、保存を待っている新しい鍵を 0 で消す。消すのは、頼んだ保存が終わり、保存先の錠を手放したあと。保存が約2秒で終わらなければ、待つのを諦めて、鍵を消してから終わる。鍵を持っている間は、異常終了の記録（メモリーの中身の写し）を取らせない。

コードは [EcuM.c](../../bsw/platform/EcuM.c) と [EcuM_Memory.c](../../bsw/platform/EcuM_Memory.c)。

```c
static Std_ReturnType Stop(Std_ReturnType result)
{
    Std_ReturnType saved;
    Std_ReturnType last;

    last = result;
    saved = NvM_Stop();
    if (saved != E_OK)
    {
        /* 記憶装置が答えないなど。待ち続けず、異常を示す終了コードで終わる。書けなくても、それで分かる */
        (void)fprintf(stderr, "%s: 保存の処理が終わらない\n", Bsw_Ecu.name);
        last = E_NOT_OK;
    }
    else
    {
        /* 頼まれた保存は、全部終わった */
    }
    NvM_Unlock();
    SecPdu_DeInit();
    Csm_DeInit();
    EcuMMemory_Show();
    return last;
}
```

消す関数には、ふつうの `memset` でなく `explicit_bzero` を使う。「このあと使わない値を消す処理」は、コンパイラーが要らないとみなして省くことがあるため。

**採らなかったら**：ECU を異常終了させると、メモリーの写しがファイルに残り、鍵がそのまま入る。攻撃者は、暗号を破らずに、残ったファイルを読むだけで鍵を手に入れる。鍵の表だけを消す設計にすると、更新の途中で終わったときに、保存を待っている新しい鍵が残る。

**代わりに受け入れたこと**：ECU が落ちたとき、メモリーの写しを使った調べ方ができない。強制終了のときは、消す処理が動かない。

**落ちるテスト**：`test_keys_are_gone_after_run`、`test_memory_is_not_dumped`、`SWR047_keys_are_wiped_and_unusable`。

**車載でいうと**：鍵を HSM の外に出さず、デバッグの口を閉じるのと同じねらい。HSM のない PC では、鍵が見える時間と場所を減らす。

**ISO/SAE 21434 との対応**：資産（鍵）の機密性。使い終わった鍵を消すことも、守る範囲に入る。
