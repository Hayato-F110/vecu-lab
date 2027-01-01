# イメージに入った道具の版

`apt` で入れる道具は、版を固定していない（[理由](standard/07-code-origin.md#外の部品の一覧)）。検査の結果が変わったときに、道具の版が変わったせいかを見分けるため、使った版を残す。

- **出典を読んだ日**：2026-12-29。イメージは `vecu-lab-dev`（Debian 13.8）
- **書き直すとき**：イメージを作り直したとき。下のコマンドで読む（CI のイメージは毎回作り直すので、これより新しいことがある）

```sh
docker compose run --rm dev dpkg-query -W gcc-14 libc6-dev cmake cppcheck clang-19 clang-tidy-19
```

| 道具 | 版 | 使う所 |
| --- | --- | --- |
| gcc-14 | 14.2.0-19 | ECU のビルド |
| libc6-dev | 2.41-12+deb13u6 | ECU とつなぐ C の標準の関数 |
| cmake | 3.31.6-2 | ビルドの手順 |
| ninja-build | 1.12.1-1 | ビルド |
| make | 4.4.1-2 | wolfSSL のビルド |
| autoconf | 2.72-3.1 | wolfSSL のビルド |
| automake | 1:1.17-4 | wolfSSL のビルド |
| libtool | 2.5.4-4 | wolfSSL のビルド |
| cppcheck | 2.17.1-2 | 静的解析・MISRA C |
| clang-19 | 1:19.1.7-3+b1 | ファジング・書き方の検査 |
| clang-tidy-19 | 1:19.1.7-3+b1 | 静的解析 |
| libclang-rt-19-dev | 1:19.1.7-3+b1 | ファジング |
| rustc | 1.85.1+dfsg1-1+deb13u1 | C との比較だけ |
| python3 | 3.13.5-1 | 生成器・試験 |
| iproute2 | 6.15.0-1 | 仮想の CAN を作る |
| git | 1:2.47.3-0+deb13u1 | 外の部品を取る |
| ca-certificates | 20250419+deb13u1 | 外の部品を取る |
