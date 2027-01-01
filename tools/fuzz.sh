#!/bin/sh
# 受信フレームの解析と、入力の行の処理のファジング（でたらめな入力を大量に入れる試験）。コンテナの中で流す。
#   短い版（CI。種と件数が固定）：docker compose run --rm dev sh tools/fuzz.sh short [ecu_a|ecu_b]
#   C と Rust の解析の比較     ：docker compose run --rm dev sh tools/fuzz.sh parse（短い版でも流れる）
#   入力の行の処理           ：docker compose run --rm dev sh tools/fuzz.sh line（短い版でも流れる）
#   長い版（ECU ごとに30分）    ：docker compose run --rm dev sh tools/fuzz.sh long
#   止まった入力を流し直す      ：docker compose run --rm dev sh tools/fuzz.sh replay ecu_b ファイル…
#   Base64 の文字から流し直す   ：docker compose run --rm dev sh tools/fuzz.sh base64 ecu_b 文字
# 環境変数で変えられるもの：FUZZ_SEED（種）・FUZZ_RUNS（短い版の件数）・FUZZ_SECONDS（長い版の秒数）・
#   FUZZ_PARSE_RUNS（C と Rust の比較の件数）・FUZZ_LINE_RUNS（入力の行の件数）・FUZZ_BUILD（ビルドの置き場所）・FUZZ_TRACE=1（1操作ごとの出来事を出す）・FUZZ_ONLY（見る決まりの番号）
set -u
cd "$(dirname "$0")/.." || exit 1
export PYTHONPATH=tools PYTHONDONTWRITEBYTECODE=1
BUILD=${FUZZ_BUILD:-build/fuzz}
SEED=${FUZZ_SEED:-20261223}
RUNS=${FUZZ_RUNS:-100000}
SECONDS_LONG=${FUZZ_SECONDS:-1800}
mode=${1:-short}
[ $# -gt 0 ] && shift

mkdir -p "$BUILD" || exit 1
rm -f "$BUILD"/*-same-*.txt
cmake -S . -B "$BUILD" -G Ninja -DCMAKE_C_COMPILER=clang-19 -DVECU_FUZZ=ON \
  -DPython3_EXECUTABLE=/opt/venv/bin/python > "$BUILD/build.txt" 2>&1 \
  && cmake --build "$BUILD" >> "$BUILD/build.txt" 2>&1 \
  || { cat "$BUILD/build.txt"; echo "NG fuzz-build"; exit 1; }

# 1件が10秒を超えたら「終わらない処理」とみなして止める。入力は256バイトまで（len_control=0：最初から長い入力も作る）
OPTIONS="-max_len=256 -len_control=0 -timeout=10 -print_final_stats=1"

# 短い版だけの指定。どちらも、入れたままだと同じ種でも結果が変わる（実測）
#   use_cmp：比べた値をまねる機能。毎回変わる
#   detect_leaks：メモリーの漏れを見る機能。たまに同じ入力をもう一度動かし、件数を1つ使う（600回中17回ずれた）
# 長い版では、どちらも使う
# スタックの深さの記録も同じ理由で外す。こちらはビルドのときに決まるので、CMakeLists.txt の FUZZ_COVERAGE で外し、長い版でも使わない
SAME="-use_cmp=0 -detect_leaks=0"

fuzz() { # fuzz ECU 結果のファイル 追加の指定…：流して、異常終了と、奥まで届いたかを見る
  ecu=$1; log=$2; shift 2
  # shellcheck disable=SC2086
  "$BUILD/fuzz_$ecu" $OPTIONS -seed="$SEED" -artifact_prefix="$BUILD/$ecu-" "$@" > "$log" 2>&1
  code=$?
  if [ $code -ne 0 ]; then
    grep -v '^#' "$log"
    echo "NG $ecu：止まった（種 $SEED）"
    return 1
  fi
  if ! grep -q "^SUMMARY $ecu " "$log" || grep -q '^MISSING ' "$log"; then
    grep -E '^(SEEN|MISSING|SUMMARY) ' "$log"
    echo "NG $ecu：必ず起きるはずの出来事が、1回も起きていない（奥まで届いていない）"
    return 1
  fi
  echo "OK $ecu 種=$SEED $(grep '^SUMMARY ' "$log" | cut -d' ' -f3-) 秒=$(sed -n 's/^Done [0-9]* runs in \([0-9]*\) second.*/\1/p' "$log") $(grep -E '^#[0-9]+.*DONE' "$log" | grep -oE '(cov|ft|corp): [^ ]+' | tr '\n' ' ')"
}

both() { # 2つの ECU を同時に流し、どちらかが落ちたら 1
  "$1" ecu_a & a=$!
  "$1" ecu_b & b=$!
  failed=0
  wait $a || failed=1
  wait $b || failed=1
  return $failed
}

short() {
  # 前に見つかった入力を、先に流す
  for file in tests/fuzz/regressions/"$1"-*; do
    [ -e "$file" ] || continue
    log="$BUILD/regression-$(basename "$file").txt"
    "$BUILD/fuzz_$1" -timeout=10 "$file" > "$log" 2>&1 \
      || { cat "$log"; echo "NG $1：前に見つかった入力 $file で止まった"; return 1; }
  done
  # 同じ種・同じ件数なら、必ず同じ結果になること。少ない件数で2回流し、結果の要約（digest）を比べる
  for n in 1 2; do
    # shellcheck disable=SC2086
    "$BUILD/fuzz_$1" $OPTIONS $SAME -seed="$SEED" -runs=5000 -artifact_prefix="$BUILD/$1-" > "$BUILD/$1-same-$n.txt" 2>&1 \
      && grep -q '^SUMMARY ' "$BUILD/$1-same-$n.txt" \
      || { grep -v '^#' "$BUILD/$1-same-$n.txt"; echo "NG $1：比べるための短い実行で止まった（種 $SEED）"; return 1; }
  done
  if [ "$(grep '^SUMMARY ' "$BUILD/$1-same-1.txt")" != "$(grep '^SUMMARY ' "$BUILD/$1-same-2.txt")" ]; then
    echo "NG $1：同じ種・同じ件数で2回流したら、結果が違った"
    return 1
  fi
  # 前に見つかった入力は、本番の入力の始まりにもする。まれにしか起きない場面にも、種やコードの形によらず届く
  seeds=$(mktemp -d) || return 1
  for file in tests/fuzz/regressions/"$1"-*; do
    [ ! -e "$file" ] || cp "$file" "$seeds/" || return 1
  done
  # shellcheck disable=SC2086
  fuzz "$1" "$BUILD/$1-short.txt" $SAME -runs="$RUNS" "$seeds" || return 1
  # 名前が場面の名前と同じ入力（ecu_b-stashed-unlock-rejected など）は、それ1つで、その場面に届くこと。
  # 本番のあとに見る。守りを外す確かめ（tests/mutation）が、本番で起きなかった出来事の名前を読むため
  for file in tests/fuzz/regressions/"$1"-*; do
    [ -e "$file" ] || continue
    sight=$(basename "$file" | sed "s/^$1-//" | tr 'a-z-' 'A-Z_')
    if grep -q "^MISSING $sight " "$BUILD/regression-$(basename "$file").txt"; then
      echo "NG $1：入力 $file が、名前の場面 $sight に届かない（コードか模型が変わったら、入力を作り直す）"
      return 1
    fi
  done
}

long() {
  # たまった入力の一式は、毎回新しいフォルダに残す（時間で区切るので、これで流し直して再現する）
  corpus="$BUILD/corpus-$1-$STAMP"
  mkdir -p "$corpus" || return 1
  fuzz "$1" "$BUILD/$1-long-$STAMP.txt" -max_total_time="$SECONDS_LONG" "$corpus" || return 1
  # 種と順番を固定する。要約（digest）は流した順番で変わるので、固定しないと、同じ入力でも毎回違う値になる
  "$BUILD/fuzz_$1" -runs=0 -shuffle=0 -seed="$SEED" "$corpus" > "$BUILD/$1-again-$STAMP.txt" 2>&1 \
    || { cat "$BUILD/$1-again-$STAMP.txt"; echo "NG $1：たまった入力の流し直しで止まった"; return 1; }
  echo "OK $1 流し直し：$(find "$corpus" -type f | wc -l) 件 $(grep '^SUMMARY ' "$BUILD/$1-again-$STAMP.txt" | cut -d' ' -f3-)"
}

# 受信の解析を C と Rust で比べる（docs/c-and-rust.md）。1つでも違えば止まる
parse() {
  # shellcheck disable=SC2086
  "$BUILD/fuzz_parse" -max_len=66 -len_control=0 -timeout=10 $SAME -seed="$SEED" -runs="${FUZZ_PARSE_RUNS:-1000000}" \
    -artifact_prefix="$BUILD/parse-" > "$BUILD/parse.txt" 2>&1
  code=$?
  if [ $code -ne 0 ] || ! grep -q '^SUMMARY parse ' "$BUILD/parse.txt" || grep -q '^MISSING ' "$BUILD/parse.txt"; then
    grep -v '^#' "$BUILD/parse.txt"
    echo "NG parse：C と Rust の結果が違うか、奥まで届いていない（種 $SEED）"
    return 1
  fi
  echo "OK parse 種=$SEED $(grep '^SUMMARY ' "$BUILD/parse.txt" | cut -d' ' -f3-)"
}

# 入力の行の処理。起きた出来事が、テストの側で決めた並びと1つでも違えば止まる
line() {
  # shellcheck disable=SC2086
  "$BUILD/fuzz_line" $OPTIONS $SAME -seed="$SEED" -runs="${FUZZ_LINE_RUNS:-300000}" \
    -artifact_prefix="$BUILD/line-" > "$BUILD/line.txt" 2>&1
  code=$?
  if [ $code -ne 0 ] || ! grep -q '^SUMMARY line ' "$BUILD/line.txt" || grep -q '^MISSING ' "$BUILD/line.txt"; then
    grep -v '^#' "$BUILD/line.txt"
    echo "NG line：起きた出来事が違うか、奥まで届いていない（種 $SEED）"
    return 1
  fi
  echo "OK line 種=$SEED $(grep '^SUMMARY ' "$BUILD/line.txt" | cut -d' ' -f3-) $(sed -n 's/^Done [0-9]* runs in \([0-9]*\) second.*/秒=\1/p' "$BUILD/line.txt")"
}

case "$mode" in
  parse)
    parse ;;
  line)
    line ;;
  short)
    if [ $# -gt 0 ]; then short "$1"; else parse && line && both short; fi ;;
  long)
    STAMP=$(date +%Y%m%d-%H%M%S)
    both long ;;
  replay)
    ecu=$1; shift
    "$BUILD/fuzz_$ecu" -timeout=10 "$@" ;;
  base64)
    file=$(mktemp) && printf '%s' "$2" | base64 -d > "$file" && "$BUILD/fuzz_$1" -timeout=10 "$file" ;;
  *)
    echo "使い方：このファイルの先頭を見る"; exit 2 ;;
esac
