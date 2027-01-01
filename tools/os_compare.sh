#!/bin/sh
# 自作の OS の版と FreeRTOS の版の違い（周期・優先度・排他）を測る。合否は付けない。結果は docs/os-comparison.md
#   docker compose run --rm dev sh tools/os_compare.sh [10 ms の処理の回数。既定 1000（10秒）]
set -eu
cd "$(dirname "$0")/.."
OUT=build/os_compare
RTOS=/opt/freertos
PORT=$RTOS/portable/ThirdParty/GCC/Posix
RUNS=${1:-1000}
mkdir -p "$OUT"
# 速さを測るので、メモリーの検査（ASan）は付けない
gcc -std=c11 -D_GNU_SOURCE -O2 -Wall -Wextra -I bsw/include tests/os_compare/compare.c tests/os_compare/compare_own.c -o "$OUT/own"
gcc -std=gnu11 -O2 -Ibsw/os_freertos -I bsw/include -isystem $RTOS/include -isystem $PORT \
  tests/os_compare/compare.c tests/os_compare/compare_freertos.c $RTOS/tasks.c $RTOS/list.c $RTOS/queue.c $PORT/port.c \
  $PORT/utils/wait_for_event.c -lpthread -o "$OUT/freertos"

for load in なし あり; do
  busy=""
  if [ "$load" = あり ]; then
    # CPU の数だけ、計算を続けるものを同時に動かす
    for _ in $(seq "$(nproc)"); do
      sh -c 'while :; do :; done' &
      busy="$busy $!"
    done
  fi
  for version in own freertos; do
    echo "== $version ・ 負荷$load（CPU $(nproc) 個）"
    "$OUT/$version" "$RUNS"
  done
  # shellcheck disable=SC2086
  [ -z "$busy" ] || kill $busy
done
