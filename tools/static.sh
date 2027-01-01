#!/bin/sh
# 手書きの製品の C に、2つの道具を当てる。tools/check.sh から流す。引数を渡すと、そのファイルだけを見る（tests/checks/）。
# 使う決まりと、外した理由は docs/standard/03-coding.md「確かめる道具」
set -u
cd "$(dirname "$0")/.." || exit 1
MODE=$1
shift
case "$MODE" in
  # clang-tidy：誤りやすい書き方（bugprone）、CERT C、通り道をたどる検査（clang-analyzer）、
  # 宣言と本体で引数の名前が違うこと。1件でもあれば落とす。
  # 外した決まり：
  #   DeprecatedOrUnsafeBufferHandling：memcpy などを memcpy_s などに替えよ、というもの。_s の付く関数は glibc にない
  #   easily-swappable-parameters：同じ型の引数が並ぶ所。取り違えは、呼ぶ側の単体テストで見る
  # --header-filter：自分のヘッダーの中も見る。ないと、ヘッダーの誤りを知らせずに合格する。
  # 外の部品のヘッダーは、ビルドの指定（-isystem）で、道具が自分で外す
  # ビルドの指定（compile_commands.json）には gcc だけの警告の名前が入るので、知らない名前は読み飛ばす
  tidy)
    DATABASE=$1
    shift
    [ $# -gt 0 ] || set -- $(find bsw ecu_a ecu_b -name '*.c' ! -path 'bsw/os_freertos/*' | sort)
    clang-tidy-19 --quiet -p "$DATABASE" --extra-arg=-Wno-unknown-warning-option --header-filter='.*' --warnings-as-errors='*' \
      --checks='-*,bugprone-*,cert-*,clang-analyzer-*,readability-inconsistent-declaration-parameter-name,-clang-analyzer-security.insecureAPI.DeprecatedOrUnsafeBufferHandling,-bugprone-easily-swappable-parameters' \
      "$@" ;;
  # cppcheck の style：読みやすさと、むだな計算・使わない値。ほかの種類の検査は tools/check.sh の cppcheck が見る。
  # variableScope（使う所の近くで宣言せよ）は外す
  style)
    [ $# -gt 0 ] || set -- bsw/platform bsw/crypto
    cppcheck --std=c11 -q --check-level=exhaustive --error-exitcode=1 --inline-suppr --enable=style --suppress=missingIncludeSystem \
      --suppress=variableScope --suppress=unmatchedSuppression -I bsw/include -D_GNU_SOURCE "$@" ;;
  *)
    echo "使い方：tools/static.sh tidy <compile_commands.json の場所> [ファイル…] / style [ファイル…]"; exit 2 ;;
esac
