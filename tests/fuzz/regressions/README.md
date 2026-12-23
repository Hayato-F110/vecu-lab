# ファジングで見つけた入力

ファジング（でたらめな入力を大量に入れる試験）が止まったときの入力を、ここに置く。`tools/fuzz.sh short` が、本番の前に毎回流すので、同じ不具合が戻ると検査が落ちる。

2026-12-23 の時点で、見つけた入力は0件。

## 足し方

1. 止まると、`build/fuzz/` に `ecu_a-crash-…` のようなファイルが残る。CI ではファイルが残らないので、ログの `Base64:` の文字を使う
2. 流し直して、同じ番号（F-1〜F-7。意味は [テストの一覧](../../../docs/test-plans/DTE-15.md)）で止まることを確かめる

   ```sh
   docker compose run --rm dev sh tools/fuzz.sh replay ecu_b build/fuzz/ecu_b-crash-…
   docker compose run --rm dev sh tools/fuzz.sh base64 ecu_b 'ログの文字'
   ```

3. 原因を直す前に、`ecu_b-何が起きたか` の名前でここに置く（始まりは `ecu_a-` か `ecu_b-`。この名前で、どちらに流すかを決める）
4. 原因の単体テストも足す。直すと、どちらも通る
