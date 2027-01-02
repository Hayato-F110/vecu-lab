# ネットワーク構成図

2つの仮想 ECU（`ecu_a`・`ecu_b`）と、その周りにつながるものを、3つの図で示す。

| 知りたいこと | 図 |
| --- | --- |
| 何が、どこにつながっているか | [1. 全体の構成](#1-全体の構成) |
| CAN のバスに、どのメッセージが流れるか | [2. CAN のメッセージ](#2-can-のメッセージ) |
| PC の中で、どう動いているか | [3. PC の中での動かし方](#3-pc-の中での動かし方) |

ECU の責務と中の部品は[構成](standard/01-architecture.md)、入出力の取り得る値は[入出力の一覧表](io-list.md)にある。

## 1. 全体の構成

```mermaid
flowchart LR
    subgraph in["入力（標準入力）"]
        i1["キーの操作<br/>key_input"]:::base
        i2["車速のセンサー<br/>vehicle_speed"]:::base
        i3["ドアのセンサー<br/>door_state"]:::base
        i4["錠の位置のセンサー<br/>lock_state"]:::base
    end
    ecu_a["ecu_a<br/>キー受付"]:::main
    ecu_b["ecu_b<br/>ドア制御"]:::main
    bus{{"CAN FD のバス<br/>信頼の境界"}}:::warn
    tool["鍵を更新する道具<br/>key_tool"]:::base
    atk["攻撃者<br/>読む・止める・流す"]:::ng
    subgraph out["出力（標準出力）"]
        o1["車速の入力の故障<br/>speed_input_fault"]:::ok
        o2["錠への指示<br/>lock_command"]:::ok
        o3["断った・やめた理由<br/>unlock_denied"]:::ok
        o4["故障の知らせ<br/>door_fault<br/>lock_fault<br/>speed_lost_fault"]:::ok
        o5["ecu_a の出来事の記録<br/>event"]:::ok
        o6["ecu_b の出来事の記録<br/>event"]:::ok
    end
    i1 --> ecu_a
    i2 --> ecu_a
    i3 --> ecu_b
    i4 --> ecu_b
    ecu_a <==> bus
    bus <==> ecu_b
    tool <==> bus
    atk <-.-> bus
    ecu_a --> o1
    ecu_b --> o2
    ecu_b --> o3
    ecu_b --> o4
    ecu_a --> o5
    ecu_b --> o6
    classDef main fill:#d9e8f7,stroke:#1a1a1a,color:#1a1a1a
    classDef warn fill:#fde8d7,stroke:#1a1a1a,color:#1a1a1a
    classDef ok fill:#dcefe0,stroke:#1a1a1a,color:#1a1a1a
    classDef base fill:#efefed,stroke:#1a1a1a,color:#1a1a1a
    classDef ng fill:#fbdada,stroke:#c81414,color:#1a1a1a
```

青：ECU。灰：外の機器の代わりをする模擬。緑：ECU が外へ出すもの。橙：CAN のバス。赤：攻撃者。太い線は CAN、細い線は配線に当たるもの、点線は攻撃。

- **2つの ECU をつなぐのは、1本の CAN FD のバスだけ。** 車速も、CAN で `ecu_a` から `ecu_b` へ届く
- **信頼の境界は CAN のバス。** 攻撃者はバスのフレームを読む・止める・流すことができると考え、全部のメッセージを暗号化・認証する
- **センサーとキーから届いた値は、正しいものと仮定する**（[残るリスク](standard/06-safety-and-security.md#残るリスク)）。センサーの値が届かない・範囲外のときは「分からない」とし、故障を知らせる
- `unlock_denied` が知らせるのは、走行中・車速が分からない・錠が動かない、の3つ。**認証の失敗や再送など、ECU が受け取る CAN ID のフレームで攻撃を断ったことは、`event` に出る**。ほかの種類のフレーム（従来の CAN、拡張 ID、知らない CAN ID）は、記録を残さずに無視する
- 鍵を更新する道具（`key_tool`）は、工場の設備や診断機に当たる。使うのは、鍵を替えるときだけ。鍵は、停車中と分かるときだけ替わる。`ecu_b` は `ecu_a` から届く車速で停車中かを決めるので、**`ecu_a` が動いていないと、`ecu_b` の鍵は替えられない**

**この構成にないもの**：ゲートウェイ（バスとバスの間をつなぐ ECU）、ほかの ECU、2本目のバス、車の外との無線の通信。エンジンスイッチと衝突の入力も、まだない。

## 2. CAN のメッセージ

```mermaid
flowchart LR
    subgraph unlock_flow["アンロック"]
        direction LR
        u1["ecu_a"]:::main
        m121["0x121 UnlockStart"]:::unlock
        u2["ecu_b"]:::main
        m122["0x122 UnlockChallenge"]:::unlock
        u3["ecu_a"]:::main
        m120["0x120 UnlockCmd"]:::unlock
        u4["ecu_b"]:::main
        u1 --> m121 --> u2
        u2 --> m122 --> u3
        u3 --> m120 --> u4
    end
    subgraph speed_flow["車速"]
        direction LR
        s1["ecu_a"]:::main
        m141["0x141 SpeedStart"]:::speed
        s2["ecu_b"]:::main
        m142["0x142 SpeedChallenge"]:::speed
        s3["ecu_a"]:::main
        m140["0x140 VehicleSpeed"]:::speed
        s4["ecu_b"]:::main
        s1 --> m141 --> s2
        s2 --> m142 --> s3
        s3 --> m140 --> s4
    end
    subgraph update_flow["鍵の更新"]
        direction LR
        k1["key_tool"]:::base
        m130["0x130 KeyUpdateA"]:::keya
        k2["ecu_a"]:::main
        m132["0x132 KeyStatusA"]:::unlock
        m131["0x131 KeyUpdateB"]:::keyb
        k3["ecu_b"]:::main
        m133["0x133 KeyStatusB"]:::unlock
        k4["key_tool"]:::base
        k1 --> m130 --> k2
        k2 --> m132 --> k4
        k1 --> m131 --> k3
        k3 --> m133 --> k4
    end
    classDef main fill:#d9e8f7,stroke:#1a1a1a,color:#1a1a1a
    classDef base fill:#efefed,stroke:#1a1a1a,color:#1a1a1a
    classDef unlock fill:#dcefe0,stroke:#1a1a1a,color:#1a1a1a
    classDef speed fill:#fff6cc,stroke:#1a1a1a,color:#1a1a1a
    classDef keya fill:#fde8d7,stroke:#1a1a1a,color:#1a1a1a
    classDef keyb fill:#e8defa,stroke:#1a1a1a,color:#1a1a1a
```

目的ごとに、左から右へ、流れる順に並べた。どれも、同じ1本のバスを流れる。矢印の元が送り手、先が受け手で、同じ ECU をくり返し描いた。色は、使う鍵の違い：緑は `UNLOCK_CMD`、黄は `SPEED`、橙は `KEY_UPDATE_A`、紫は `KEY_UPDATE_B`。

「問い」は、`ecu_b` が毎回変えて出す値。`ecu_a` の答えに含めさせて、録っておいたフレームの流し直しを断る。

| CAN ID | メッセージ | 送り手 | 受け手 | 鍵 | 中身の暗号化 | MAC | フレームの長さ | 送るとき |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 0x120 | UnlockCmd | ecu_a | ecu_b | UNLOCK_CMD | する | 付ける | 32 バイト | 問い（UnlockChallenge）に答えるとき |
| 0x121 | UnlockStart | ecu_a | ecu_b | UNLOCK_CMD | する | 付ける | 32 バイト | キーの操作があったとき |
| 0x122 | UnlockChallenge | ecu_b | ecu_a | UNLOCK_CMD | する | 付ける | 32 バイト | UnlockStart が確かめに通ったとき |
| 0x130 | KeyUpdateA | key_tool | ecu_a | KEY_UPDATE_A | する | 付ける | 48 バイト | 鍵を替えるとき |
| 0x131 | KeyUpdateB | key_tool | ecu_b | KEY_UPDATE_B | する | 付ける | 48 バイト | 鍵を替えるとき |
| 0x132 | KeyStatusA | ecu_a | key_tool | UNLOCK_CMD | する | 付ける | 32 バイト | 鍵を替えたあと |
| 0x133 | KeyStatusB | ecu_b | key_tool | UNLOCK_CMD | する | 付ける | 32 バイト | 鍵を替えたあと |
| 0x140 | VehicleSpeed | ecu_a | ecu_b | SPEED | する | 付ける | 32 バイト | 問い（SpeedChallenge）に答えるとき |
| 0x141 | SpeedStart | ecu_a | ecu_b | SPEED | する | 付ける | 32 バイト | 200 ms ごと |
| 0x142 | SpeedChallenge | ecu_b | ecu_a | SPEED | する | 付ける | 32 バイト | SpeedStart が確かめに通ったとき |

- **どのフレームを暗号化し、どのフレームに MAC を付けるかは、この表だけにまとめる。** MAC は、鍵で作る、改ざんを見つけるための値。今は、AES-128-GCM が、暗号化と一緒に作る（認証タグ）
- **全部を暗号化するのは、一般的な車の形ではない。** AUTOSAR の SecOC が中身に足すのは、番号と MAC だけ（[SecOC のプロトコル R24-11](https://www.autosar.org/fileadmin/standards/R24-11/FO/AUTOSAR_FO_PRS_SecOcProtocol.pdf) の 4.2 節「Authentication Information」）。DTE-130 で、ふだんのメッセージは MAC だけにし、暗号化は鍵の更新だけにする
- **ふだん流れ続けるのは、車速の3つだけ。** 1秒に15フレーム。フレームの長さの合計は 480 バイト（CAN ID などの、CAN が付ける分は入れない）
- 時間の流れの図は[1回の解錠の流れ](standard/01-architecture.md#1回の解錠の流れ)
- フレームの中の並びは[フレームの形](standard/02-requirements.md#フレームの形)
- 正本は [config/system.yaml](../config/system.yaml)。図1の信号と CAN のつながり、図2、この表の列が正本と食い違うと、[テスト](../tests/docs/test_network.py)が落ちる。ただし「中身の暗号化」と「MAC」の列は、正本に欄がないので、テストに書いた決まった値と比べるだけ。守り方を変えるとき（DTE-130）は、この表とテストの値を、一緒に直す

## 3. PC の中での動かし方

```mermaid
flowchart TB
    subgraph pc["PC"]
        repo["リポジトリのフォルダ"]:::base
        subgraph box["コンテナ dev"]
            test["試験のプログラム（pytest）<br/>センサー・錠・鍵の道具・攻撃者の役"]:::base
            a["ecu_a のプロセス"]:::main
            b["ecu_b のプロセス"]:::main
            vcan{{"仮想 CAN（vcan）"}}:::warn
            sa["ecu_a の保存先<br/>鍵とカウンター"]:::ok
            sb["ecu_b の保存先<br/>鍵とカウンター"]:::ok
        end
    end
    repo -->|"/work に見せる"| test
    test <-->|"標準入力・標準出力"| a
    test <-->|"標準入力・標準出力"| b
    a <==>|SocketCAN| vcan
    b <==>|SocketCAN| vcan
    test <==>|SocketCAN| vcan
    a <--> sa
    b <--> sb
    classDef main fill:#d9e8f7,stroke:#1a1a1a,color:#1a1a1a
    classDef warn fill:#fde8d7,stroke:#1a1a1a,color:#1a1a1a
    classDef ok fill:#dcefe0,stroke:#1a1a1a,color:#1a1a1a
    classDef base fill:#efefed,stroke:#1a1a1a,color:#1a1a1a
    classDef ng fill:#fbdada,stroke:#c81414,color:#1a1a1a
```

青：ECU。橙：仮想 CAN。緑：保存先。灰：ECU の外のもの。太い線は CAN、細い線はそのほか。PC は、Windows と Docker Desktop。CI では、GitHub Actions の Ubuntu。SocketCAN は、Linux で CAN を使うための窓口。

| 実際の車 | この環境 | 決めている所 |
| --- | --- | --- |
| ECU | 1つのコンテナの中の、別々のプロセス（動いているプログラム）。カウンターの保存は、ECU がさらに分けたプロセスに任せる（SWR-024） | [conftest.py](../tests/integration/conftest.py)・[NvM_Process.c](../bsw/platform/NvM_Process.c) |
| CAN の線 | Linux の仮想 CAN。試験が、テストごとに新しく作り、終わると消す。つなぐ先は、環境変数 `VECU_CAN_IF` で渡す。なければ `vcan0` を使うので、手で動かすときは、先に自分で作る | [conftest.py](../tests/integration/conftest.py)・[EcuM_Prepare.c](../bsw/platform/EcuM_Prepare.c) |
| センサー・キー・錠の配線 | ECU の標準入力と標準出力。値は1行に1つ。出力には、起動の合図と出来事の記録も出る | [conftest.py](../tests/integration/conftest.py) |
| 鍵の置き場所 | 環境変数 `VECU_KEY_DIR` のフォルダ。試験では2つの ECU で同じフォルダを使い、ファイルを ECU ごとに分ける | [鍵の扱い](standard/04-config-and-generator.md#鍵の扱い) |
| 不揮発メモリー（カウンター） | 環境変数 `VECU_NVM_DIR` のフォルダ。ECU ごとに分ける | [NvM_Folder.h](../bsw/platform/NvM_Folder.h)・[conftest.py](../tests/integration/conftest.py) |
| 診断機・攻撃者 | 試験のプログラムが、同じ仮想 CAN につなぐ | [key_tool.py](../tests/integration/key_tool.py) |

- 仮想 CAN はコンテナの中だけにあり、PC の外の CAN とはつながない。[docker-compose.yml](../docker-compose.yml) は、外から入る口（`ports`）を開けていない
- コンテナに足した権限は `NET_ADMIN`（ネットワークの口を作る権限）だけ

**この環境では確かめられないこと**：通信の速度とバスの混み具合、電気のノイズ、線が切れたときの電圧。仮想 CAN には電気の線がなく、通信の速度も設定していないため。また、攻撃者が「止める」ことは、流れているフレームを抜き取るのではなく、試験がフレームを流さずに持つ・CAN の口を止めることで代わりにしている。

仮想 CAN が作れないときは、[README の手順](../README.md#仮想-can-が使えないとき)を見る。
