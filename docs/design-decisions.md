# 設計判断の説明（目次）

主な設計判断ごとに、「採らなかったら何が起きるか」を実際のコードで説明する。判断の一覧と ID は [01-architecture.md](standard/01-architecture.md) の「設計の判断」。

| 判断 | 一言でいうと | 説明 |
| --- | --- | --- |
| DD-001 | 認証の値を削らず、1フレームに全部入れる | [通信の守り](design/secure-communication.md) |
| DD-002 | 宛先（CAN ID）も認証の対象に入れる | [通信の守り](design/secure-communication.md) |
| DD-003 | 送り手は、カウンターを先に予約して保存する | [通信の守り](design/secure-communication.md) |
| DD-004 | 受け手は、カウンターを保存できてから渡す | [通信の守り](design/secure-communication.md) |
| DD-007 | 解錠は、受け手が毎回出す問いに答えさせる | [通信の守り](design/secure-communication.md) |
| DD-008 | 鍵の更新は更新専用の鍵で守り、保存し終えたらすぐ替える | [通信の守り](design/secure-communication.md) |
| DD-009 | 車速も問いに答えさせ、古くなったら「分からない」にする | [通信の守り](design/secure-communication.md) |
| DD-010 | 鍵の更新は停車中だけ受ける | [通信の守り](design/secure-communication.md) |
| DD-011 | 車速は、車速専用の鍵で守る | [通信の守り](design/secure-communication.md) |
| SWR-037 | 同じ値の鍵が2つあれば起動しない | [通信の守り](design/secure-communication.md) |
| SWR-010 | 復号に失敗した出力を消す | [通信の守り](design/secure-communication.md) |
| SWR-045 | 閉じた標準入力を、先に埋める | [通信の守り](design/secure-communication.md) |
| SWR-046 | 保存のファイルは、ふつうのファイルだけを開く | [通信の守り](design/secure-communication.md) |
| SWR-047 | 終わるときに、メモリーの鍵を消す | [通信の守り](design/secure-communication.md) |
| SWR-002・SWR-006 | 閉と分かったドアだけを施錠する | [安全と故障](design/safety-and-faults.md) |
| SWR-013 | 壊れた値では起動しない | [安全と故障](design/safety-and-faults.md) |
| SWR-007 | ドアの入力が止まったら「分からない」とみなす | [安全と故障](design/safety-and-faults.md) |
| SWR-044 | 出力が読まれなくても、ECU を止めない | [安全と故障](design/safety-and-faults.md) |
| DD-005 | 時計を OS の外に置く | [作り方と試し方](design/build-and-test.md) |
| DD-006 | 生成したコードをリポジトリに入れない | [作り方と試し方](design/build-and-test.md) |
| DD-012 | FreeRTOS の版でも、処理を1つずつ動かす | [作り方と試し方](design/build-and-test.md) |
| DD-014 | 層の境界を、検査で守る | [作り方と試し方](design/build-and-test.md) |
| DD-013 | カウンターは別のプロセスに保存させ、周期を止めない | [通信の守り](design/secure-communication.md) |
| ファジング | 異常終了だけでなく、守りの決まりも毎回照らし合わせる | [作り方と試し方](design/build-and-test.md) |
| 守りを外す確かめ | 数を減らさず、分けて同時に流す | [作り方と試し方](design/build-and-test.md) |
| C の書き方の決まり | 文書に書くだけにせず、自作の検査で毎回確かめる | [作り方と試し方](design/build-and-test.md) |
| 大きな書き直し | 前の版と同じ入力を流し、起きたことの要約を比べる | [作り方と試し方](design/build-and-test.md) |
| 処理の呼び分け | 関数の番地の表をやめ、`switch` を生成する | [作り方と試し方](design/build-and-test.md) |
