# 構成

## 全体

```mermaid
flowchart LR
    key["キーの模擬"] -->|標準入力| a["ecu_a"]:::main
    speed["車速の模擬"] -->|標準入力| a
    a <==>|暗号化した CAN FD| bus{{"CAN バス<br/>信頼の境界"}}:::warn
    bus <==> b["ecu_b"]:::main
    b -->|標準出力| lock["錠の模擬"]
    door["ドアの模擬"] -->|標準入力| b
    pos["錠の位置の模擬"] -->|標準入力| b
    atk["攻撃者の口<br/>Python"]:::ng <-.-> bus
    classDef main fill:#d9e8f7,stroke:#1a1a1a,color:#1a1a1a
    classDef warn fill:#fde8d7,stroke:#1a1a1a,color:#1a1a1a
    classDef ng fill:#fbdada,stroke:#c81414,color:#1a1a1a
```

| ECU | 役割 | 入力 | 出力 | 持たないもの |
| --- | --- | --- | --- | --- |
| `ecu_a` キー受付 | 車速を 200 ms ごとに `ecu_b` へ送る。キーの操作を受けて `ecu_b` に問いを頼み、返ってきた問いを含めて、解錠の要求を暗号化して送る | 外から：キーの操作 `key_input`、車速 `vehicle_speed`<br/>CAN から：`UnlockChallenge`、`SpeedChallenge`、`KeyUpdateA` | 外へ：車速の入力の故障 `speed_input_fault`<br/>CAN へ：`UnlockStart`、`UnlockCmd`、`SpeedStart`、`VehicleSpeed`、`KeyStatusA` | 錠の状態、10秒のタイマー |
| `ecu_b` ドア制御 | 頼まれるたびに問いを作って送る。フレームを確かめ、停車中だけ解錠し、10秒で自動再ロックする。錠が動いたかを確かめ、動かなければ指示を出し直す | 外から：ドアの開閉 `door_state`、錠の位置 `lock_state`<br/>CAN から：`UnlockStart`、`UnlockCmd`、`SpeedStart`、`VehicleSpeed`、`KeyUpdateB` | 外へ：錠への指示 `lock_command`、断った・やめた理由 `unlock_denied`、故障 `door_fault`・`lock_fault`・`speed_lost_fault`<br/>CAN へ：`UnlockChallenge`、`SpeedChallenge`、`KeyStatusB` | キーの操作と車速のセンサーの読み取り |

つながりの図と、メッセージごとの送り手・受け手・鍵は[ネットワーク構成図](../network.md)、取り得る値は[入出力の一覧表](../io-list.md)。

信頼の境界は **CAN バス**。バスには攻撃者が自由に読み書きできると考える。`ecu_a` のキーと車速の入力（標準入力）は、正しいものと仮定する（この仮定は [06](06-safety-and-security.md) に残るリスクとして書く）。

## 対象の定義

[危険の分析](06-safety-and-security.md#危険の分析iso-26262-の考え方)の対象（ISO 26262 の「アイテム」）。

| 項目 | 内容 |
| --- | --- |
| 機能 | キーの操作でドアを解錠する。10秒以内にドアが開かなければ施錠する。走行中と、車速が分からないときは解錠しない（[SYS-001〜007](02-requirements.md#システムの要求sys)） |
| 境界の中 | `ecu_a`・`ecu_b` のソフトウェアと、その間の CAN の通信 |
| 境界の外 | キー、車速とドアのセンサー、錠を動かす部品、内側の取っ手、電源、更新の道具 |
| 動作の状態 | 施錠・待ち（10秒を数える）・解錠のまま（[状態の図](02-requirements.md#状態の図と表smartunlock)）。起動の直後は「解錠のまま」と同じで、分析では「起動」と分けて書く。鍵の更新は停車中だけ |
| 使い方の場面 | 乗用車。停車中の乗り降り、停車からの走り出し、走行中、事故・火災の直後。予想できる誤った使い方：半ドアのまま走り出す、子どもを車に残して離れる、走行中にキーや取っ手を操作する |
| 前提 | 車速とドアのセンサーの値は正しい。ただし、届かない・範囲外なら「分からない」とする。機械の鍵がある。内側の取っ手は錠と別に働く（確かめていない）。錠は、ドアが開いていても施錠の指示を受け付け、閉めても施錠のまま残るとみなす。閉じ込み防止のしくみ（開いたドアの施錠を受け付けない、または閉めると外れる錠）があれば避けられるが、対象の外で、確かめていない |
| 起こりうる悪い結果 | [危険な出来事](06-safety-and-security.md#危険な出来事) |
| 法規・規格 | サイバーセキュリティは UN R155 と ISO/SAE 21434、機能安全は ISO 26262 の考え方を学ぶために使う。ドアの錠そのものの法規は調べておらず、適合も確かめない |

## 層

```mermaid
flowchart TB
    subgraph L1["SWC：機能だけ。CAN も暗号も OS も知らない"]
        kr["KeyReceiver<br/>ecu_a"]:::main
        ss["SpeedSender<br/>ecu_a"]:::main
        su["SmartUnlock<br/>ecu_b"]:::main
    end
    rte["RTE：生成したつなぎ<br/>口と、値の範囲<br/>の確かめ"]:::ok
    subgraph L3["BSW：基本ソフト"]
        sec["SecPdu<br/>再送の検知<br/>組み立て"]:::warn --> csm["Csm<br/>鍵と乱数の窓口"] --> cry["Crypto<br/>wolfSSL を呼ぶ"]:::warn
        sec <--> cha["Challenge<br/>問いの管理"]:::warn
        sec <--> km["KeyM<br/>鍵の更新"]:::warn --> csm
        bswm["BswM<br/>車の状態"] --> km
        sec <--> can["CanIf<br/>SocketCAN を呼ぶ"]:::warn
        sec --> nvm["NvM<br/>カウンターと<br/>鍵の保存"]
        csm --> nvm
        other["Os・EcuM<br/>IoHwAb・Dem<br/>周期・入出力ほか"]
    end
    linux["土台<br/>Linux・vcan"]:::base
    kr & ss & su <-->|"Rte.h だけ"| rte
    rte <--> sec
    rte <--> other
    rte --> bswm
    can <--> linux
    classDef main fill:#d9e8f7,stroke:#1a1a1a,color:#1a1a1a
    classDef warn fill:#fde8d7,stroke:#1a1a1a,color:#1a1a1a
    classDef ok fill:#dcefe0,stroke:#1a1a1a,color:#1a1a1a
    classDef base fill:#efefed,stroke:#1a1a1a,color:#1a1a1a
```

- **SWC が呼んでよいのは `Rte_*` だけ。** `#include` は `Rte.h` だけにする。ほかの部品も、使ってよいヘッダーを [config/c_includes.yaml](../../config/c_includes.yaml) に書き、`tools/c_includes.py` が確かめる
- **確かめに通った要求だけが、`Rte_OnMessage` から上へ届く。** 復号・認証・再送の検知は `SecPdu` で終わらせる
- 処理の動かし方（OS）が違うのは `bsw/os/OsOwn.c` と `bsw/os_freertos/OsFreeRtos.c` だけ。SWC も、ほかの BSW も、版で変わらない
- wolfSSL を呼ぶのは `bsw/crypto/`、SocketCAN を呼ぶのは `bsw/platform/CanIf.c` だけ。替えるときは、そこだけを直す

### 1回の解錠の流れ

止めておいたフレームをあとで流す攻撃を断るため、`ecu_b` が毎回ちがう値（**問い**）を出し、`ecu_a` がそれを含めて答える。診断の SecurityAccess（0x27）の「シード → キー」と同じ考え方。SWC は、問いのことを知らない。

```mermaid
sequenceDiagram
    participant K as キー
    participant A as ecu_a
    participant C as CAN FD
    participant B as ecu_b
    participant L as 錠
    K->>A: 解錠の操作
    Note over A: どのフレームも、カウンターを進め<br/>（使う範囲は先に保存ずみ）、暗号化し、認証タグを付ける
    A->>C: 開始の合図（UnlockStart）
    C->>B: 同じフレーム
    Note over B: 確かめて、乱数で問いを作る（200 ms だけ有効）
    B->>C: 問い（UnlockChallenge）
    C->>A: 同じフレーム
    Note over A: 200 ms 未満で、自分の操作が<br/>待っているときだけ、1回答える
    A->>C: 解錠の要求（UnlockCmd。問いを含めて認証）
    C->>B: 同じフレーム
    Note over B: 長さ → 新しさ（カウンターと問い）<br/>→ 認証 → 保存（周期は止めない）<br/>→ 値の範囲
    alt 全部通った
        B->>L: 解錠
        Note over B: 10秒を数える
        B->>L: 10秒、ドアが閉のままなら施錠
    else どれかで断った
        Note over B: 錠もタイマーも変えず、理由を記録
    end
```

### 車速の流れ

`ecu_b` は、新しい車速が 5 km/h 未満だと分かるときだけ解錠する。車速にも解錠と同じ「問いと答え」を使う。「停車中」のフレームを録って、または止めておき、走行中に流す攻撃を断るため。

```mermaid
sequenceDiagram
    participant S as 車速の入力
    participant A as ecu_a（SpeedSender）
    participant B as ecu_b（SmartUnlock）
    S->>A: 0 km/h（50 ms ごと）
    loop 200 ms ごと
        A->>B: SpeedStart（問いを頼む）
        B->>A: SpeedChallenge（問い）
        A->>B: VehicleSpeed（問いへの答え。0 km/h）
        Note over B: 届いた時刻を覚える
    end
    A->>B: 解錠の要求（上の図の3フレーム）
    alt 500 ms より新しく、5 km/h 未満
        Note over B: 解錠
    else 5 km/h 以上
        Note over B: 断る。理由は「走行中」
    else 古い・届かない・範囲外
        Note over B: 断る。理由は「分からない」
    end
    alt 車速の入力が 200 ms 届かない
        Note over A: speed_input_fault を出し、「分からない」を送り続ける
    else 車速が 500 ms 届かない
        Note over B: speed_lost_fault を出す
    end
```

「古い」の判断は RTE がする（設定の `max_age_ms`）。ドアの開閉と、`ecu_a` の車速の入力も同じで、200 ms 届かなければ「分からない」になる（SWR-007・SWR-040）。SWC は、値が「分からない」かどうかだけを見る。

車速は、鍵の更新を断るためにも使う（SWR-036）。**SWC が車の状態（停車中・走行中・分からない）だけを知らせ、断ると決めるのは BSW**。SWC は鍵のことを知らず、BSW は車速の値もしきい値も知らない。

### 本物の AUTOSAR との対応

![本物の AUTOSAR Classic の積み重ね（SWC、RTE、Com、PduR、SecOC、CanIf、Can）と、この教材（SWC、RTE、SecPdu、CanIf）を並べた図。Com と PduR は省き、RTE が値の詰め替えまで行う。暗号は、本物が Csm・CryIf・Crypto（HSM）、教材が Csm・Crypto（wolfSSL）](../images/autosar-stack.png)

| AUTOSAR Classic の部品 | ここでの部品 | 本物との違い |
| --- | --- | --- |
| SecOC（新しさの値の管理 FVM を含む） | `bsw/secpdu`・`bsw/challenge` | SecOC は認証だけ。ここは暗号化もする（AES-128-GCM）。値を切り詰めない |
| Csm / CryIf / Crypto | `bsw/csm`・`bsw/crypto` | CryIf を省いた。同期の呼び出しだけ。乱数は、HSM の真性乱数の代わりに、OS の乱数を種にして wolfSSL で作る |
| KeyM | `bsw/keym` | 本物は、診断のサービスから呼ばれ、証明書も扱う。ここは CAN の1フレームで鍵を1つ替えることと、起動のときに同じ値の鍵がないかを確かめることだけ。形は SHE（鍵を安全に持つ部品の仕様）の M1〜M5 の考え方に合わせたが、同じ形ではない |
| BswM | `bsw/bswm` | 本物は、SWC の知らせを決まりで裁き、動作を起こす。ここは最後の車の状態を持ち、KeyM が聞くだけ |
| PduR / Com | なし | メッセージが少ないので、RTE が値の詰め替えまで行う。増えたら分ける |
| RTE の `aliveTimeout`（古くなった値を知らせる） | 生成した RTE（`max_age_ms`） | 本物は「古い」という印を付けて渡し、値は SWC に任せる。ここは値そのものを「分からない」に替え、SWC が見落とせないようにする |
| NvM / Dem / EcuM / IoHwAb | `bsw/platform` | PC のファイルと標準入出力で真似る。カウンターの保存は、本物の NvM と同じく、頼んで、終わったかをあとで見る形。進めるのは、メッセージごとに1つの、別のプロセス（鍵を持たない） |
| Os | `bsw/os`（自作）か `bsw/os_freertos`（FreeRTOS） | 周期の表を順に動かすだけ。FreeRTOS の版でも、1つずつ終わりを待つので、処理どうしの割り込みはない |

## OS と言語の位置づけ

| もの | 今 | あとで試すこと |
| --- | --- | --- |
| OS | 自作の周期スケジューラ（10 ms）。`--manual` で時間を手で進められる。ビルドのときに `-DVECU_OS=freertos` を付けると、FreeRTOS の Linux 版に替わる（[違いの実測](../os-comparison.md)） | — |
| Automotive Linux | ECU の中身ではなく、動かす土台（Docker・SocketCAN）の学習の文脈 | 上位の機器として、CAN の記録や更新を受け持つノードを足す |
| C（C11） | ECU のすべて | — |
| C++ | 使わない | AUTOSAR Adaptive を学ぶときに検討する |
| Python | 生成器・試験・攻撃の道具 | — |
| Rust | ECU では使わない。受信フレームの解析だけを試験用に書き、C と比べた（[結果](../c-and-rust.md)） | — |

## 設計の判断

| ID | 決めたこと | 理由 | 採らなかったら |
| --- | --- | --- | --- |
| DD-001 | CAN FD と AES-128-GCM。タグ 16 バイト、カウンター 8 バイトを全部送る | 1フレーム（32 バイト）に収まり、切り詰めた値の復元が要らない | 従来の CAN では認証の値を 3 バイトほどに削り、カウンターの復元の処理と、その誤りが増える |
| DD-002 | 暗号化した要求は、CAN ID と data_id も認証の対象に入れる | 別のメッセージ向けのフレームの付け替えを断る | 同じ鍵を使うメッセージが増えたとき、別の命令のフレームで解錠できる |
| DD-003 | 送り手はカウンターを 1024 個先まで保存してから送る | 急に電源が切れても、同じ nonce（1回しか使ってはいけない値）を使わない。保存の回数も減る。起動のときと、残りが半分になったときに保存するので、送るときに保存を待たない | GCM で nonce を使い回すと、暗号も認証も破れる |
| DD-004 | 受け手は、カウンターを保存できてから SWC へ渡す | 再起動のあとの再送を断る | 電源を入れ直すだけで、録っておいた解錠のフレームが通る |
| DD-005 | 時計を OS の外（EcuM）に置く | 10秒を待たずにテストでき、結果が毎回同じになる | テストが遅く、たまに落ちる |
| DD-006 | 生成したコードはリポジトリに入れない | 正本（YAML）とのずれが起きない | 片方だけ直した変更を見逃す |
| DD-007 | 解錠は、`ecu_b` が毎回出す問いに答えさせる。問いはフレームに入れず、認証の計算にだけ含める | カウンターだけでは、止めておいたフレームが「新しい」ので見分けられない。問いを送らないので 32 バイトのまま | 攻撃者が止めておいた解錠のフレームで、いつでも解錠できる |
| DD-008 | 鍵の更新は、ECU ごとの更新専用の鍵で守る。保存し終えたらすぐ替え、新しい鍵で返事をする | 1つの鍵は1つの用途にだけ使う（NIST SP 800-57 Part 1 の 5.2）。前の鍵が使える時間を作らない | 解錠用の鍵で守ると、その鍵が漏れたとき、攻撃者が鍵を自分のものに替えられる |
| DD-009 | 車速も、問いに答えさせて受け取る。500 ms 以上たった・届かない・範囲外なら「分からない」とし、解錠を断る | カウンターだけでは、全部のフレームを少しずつ遅らせて流されると、古い「停車中」を信じ続ける | 攻撃者は車速のフレームを止めるか遅らせるだけで、走行中に解錠できる |
| DD-010 | 鍵の更新は、停車中だけ受ける。SWC が車の状態を BswM に知らせ、KeyM が断ると決める | 走行中の決め方は SWC に、鍵の守りは BSW に残る。本物の診断の部品 Dcm も、SWC が出した値を条件と比べて、要求を受けるかを決める | SWC が「替えてよいか」を答えると、鍵の決まりが SWC に入り、SWC の誤り1つで鍵の守りが外れる |
| DD-011 | 車速の3つのメッセージは、車速専用の鍵で守る | 片方の ECU だけ解錠用の鍵を替えた間も、車速が届く | `ecu_a` だけ鍵を替えた時点で `ecu_b` に車速が届かなくなり、`ecu_b` の更新が「分からない」で断られ続ける |
| DD-012 | FreeRTOS の版でも、時計は `EcuM` が進め、Runnable を1つずつ、終わるまで待って動かす | 動く順番と結果が、自作の版と同じになる。同じテストを、両方の版にそのまま使える | 受信と SWC が同時に動き、カウンター・問い・RTE の値を守る排他（同時に触らせない仕組み）が全部に要る。FreeRTOS の Linux 版の時計は遅れがたまるので、10秒の再ロックも遅れる（[違いの実測](../os-comparison.md)） |
| DD-013 | 受け手のカウンターは、別のプロセスに頼んで保存する。認証に通ったフレームは持っておき、保存できてから、届いた順に渡す | 保存（fsync）が遅くても、10 ms の周期と10秒のタイマーが止まらない | fsync 1回に 80 ms かかると、再ロックが最大 0.72 秒遅れ、その間は解錠のまま。22 ms 以上かかると、解錠の手順が 200 ms に間に合わない（2026-12-24 に測った） |
| DD-014 | 部品ごとに使ってよいヘッダーを表にし、検査で確かめる | 層の境界を破った変更が、ビルドの検査で止まる | SWC が鍵や CAN を直接使い始めても、ビルドもテストも通り、気づけない |
