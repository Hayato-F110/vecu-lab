# ファジングで見つけた入力

ファジング（でたらめな入力を大量に入れる試験）が止まったときの入力を、ここに置く。`tools/fuzz.sh short` が、本番の前に毎回流すので、同じ不具合が戻ると検査が落ちる。

| 入力 | 何を試すか |
| --- | --- |
| `ecu_b-key-update-in-the-cycle-of-speed` | 車速と鍵の更新が、同じ周期に渡せるようになる順番（SWR-036）。守りを外した版だけが F-8 で止まる。でたらめな入力だけに任せると、コードの形が変わったときに、この順番が出なくなることがある |
| `ecu_b-speed-dropped-while-saving` | 車速の保存を待つ間に、次の車速を捨てたとき、前の車速を信じないこと（SWR-024）。守りを外した版だけが F-7 で止まる。でたらめな入力だけでは、種によって1万〜14万件目まで見つからず、CI の10万件に届かないことがあった |

どれも、守りを外す確かめ（`tests/mutation/mutate.py`）で見つけた。正しいコードの不具合で見つけた入力は、まだない。

## 足し方

1. 止まると、`build/fuzz/` に `ecu_a-crash-…` のようなファイルが残る。CI ではファイルが残らないので、ログの `Base64:` の文字を使う
2. 流し直して、同じ番号（F-1〜F-8。意味は [テストの一覧](../../../docs/test-plans/DTE-15.md)）で止まることを確かめる

   ```sh
   docker compose run --rm dev sh tools/fuzz.sh replay ecu_b build/fuzz/ecu_b-crash-…
   docker compose run --rm dev sh tools/fuzz.sh base64 ecu_b 'ログの文字'
   ```

3. 原因を直す前に、`ecu_b-何が起きたか` の名前でここに置く（始まりは `ecu_a-` か `ecu_b-`。この名前で、どちらに流すかを決める）
4. 原因の単体テストも足す。直すと、どちらも通る
