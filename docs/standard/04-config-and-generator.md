# 設定の正本と生成器

[config/system.yaml](../../config/system.yaml) が、通信・型・鍵の番号・SWC の口・周期の**ただ1つの正本**。AUTOSAR の ARXML に当たる。C のコードと試験は、ここから値を取る。

```text
config/system.yaml ─┬→ 形の確かめ（JSON Schema）→ つじつまの確かめ（model.py）
                    └→ ECU ごとに抜き出す → Rte.h・Rte.c・Bsw_Cfg.c（build/ の下）
```

| 命令 | すること |
| --- | --- |
| `uv run vecugen check` | 確かめるだけ |
| `uv run vecugen generate` | `build/generated/` に C のコードを書く（読んで学ぶ用。ビルドは CMake が自分で呼ぶ） |

## 項目

| 節 | 書くこと | 生成されるもの |
| --- | --- | --- |
| `types` | 口を通る値の名前と数（0〜254。255 は「読めない値」の印） | 型と定数。RTE の値の範囲の確かめ |
| `keys` | 鍵の番号と名前。**値は書けない**（スキーマが断る） | 鍵の番号 |
| `messages` | CAN ID、data_id、鍵、送り手、受け手、信号の位置。**鍵は必須**（守りのないメッセージは書けない）。信号は1つのメッセージに1つ、メッセージは1つの ECU に 8 個まで | `Bsw_Messages` |
| `ecus.*.swcs.runnables` | 関数の名前と周期 | `Os_Tasks` |
| `ecus.*.swcs.params` | 調整する値（10秒など）。名前が `_MS` で終わる時間は、Runnable の周期の倍数にする | `SMARTUNLOCK_RELOCK_TIMEOUT_MS`・`SMARTUNLOCK_STEP_PERIOD_MS` のような定数 |
| `ecus.*.swcs.ports` | 口。`io`（模擬の入出力）か `signal`（CAN）のどちらかにつなぐ | `Rte_Receive_*` などの関数 |

口の種類は2つ。`event` は1回読むと消える（解錠の要求）。`state` は最後の値が残る（ドアの開閉）。

- `event` の値 `NONE` は「出来事なし」で、まだ読まれていない出来事を消さない。読む前に別の出来事が来たら、最後のものだけが残る
- `state` の型に `UNKNOWN` があれば、読めない値が届いたとき `UNKNOWN` になる（前の値を信じ続けない）

## SWC を1つ足す手順

1. [02-requirements.md](02-requirements.md) に要求を足す
2. `config/system.yaml` の `swcs` に、口と Runnable を足し、`uv run vecugen check` を通す
3. `uv run vecugen generate` で作られた `Rte.h` を見て、使う関数を知る
4. `tests/unit/` に、`Rte_*` を差し替えたテストを先に書き、落ちることを確かめる
5. `ecu_x/swc/` に書く（CMake が自動で取り込む）

## 鍵の扱い

鍵は `VECU_KEY_DIR` のフォルダの `key_<番号>.bin`（16 バイト）から読む。試験は、毎回新しい鍵を作って使い、終わると消える。リポジトリには、試験用でも鍵を入れない（見本の鍵がそのまま使われる事故を防ぐため）。

## ARXML

今は使わない。体験したくなったら、Python の OSS（`cantools`・`autosar-data` など）で読み書きする道具を `tools/` に足し、正本は YAML のままにする。
