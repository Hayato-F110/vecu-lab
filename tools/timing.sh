#!/bin/sh
# ECU の処理ごとの時間を測り、10 ms の周期に対する割合の表と CSV を作る（docs/timing.md）。コンテナの中で流す：
#   docker compose run --rm dev sh tools/timing.sh [秒数。なければ 60]
# 自作の OS の版と、FreeRTOS の版を順に測る。ほかの重い処理と同時に流さない。
# 環境変数で変えられるもの：TIMING_BUILD（ビルドの置き場所）・TIMING_OUT（結果のフォルダ）・TIMING_SAVES（鍵とカウンターの置き場所）
set -u
cd "$(dirname "$0")/.." || exit 1
export PYTHONPATH=tools PYTHONDONTWRITEBYTECODE=1
BUILD=${TIMING_BUILD:-build/timing}
OUT=${TIMING_OUT:-$BUILD/result}
SAVES=${TIMING_SAVES:-$BUILD}
mkdir -p "$BUILD" "$OUT" || exit 1
BUILD=$(cd "$BUILD" && pwd) || exit 1 # / で始まる場所を渡しても、同じ所を指すようにする

failed=0
for os in own freertos; do
  # 実機に近い条件：最適化あり・メモリーの検査なし。違う条件では、CMakeLists.txt が止める
  cmake -S . -B "$BUILD/$os" -G Ninja -DVECU_TIMING=ON -DVECU_SANITIZE=OFF -DCMAKE_C_FLAGS=-O2 -DVECU_OS=$os \
    -DPython3_EXECUTABLE=/opt/venv/bin/python > "$BUILD/$os.txt" 2>&1 \
    && cmake --build "$BUILD/$os" --target ecu_a ecu_b ecu_a_timing ecu_b_timing >> "$BUILD/$os.txt" 2>&1 \
    || { cat "$BUILD/$os.txt"; echo "NG timing-build $os"; exit 1; }
  echo "## OS の版：$os"
  python tests/timing/measure.py "$BUILD/$os" "${1:-60}" "$OUT/$os" "$SAVES" || failed=1
done
exit $failed
