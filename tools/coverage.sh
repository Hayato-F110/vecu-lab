#!/bin/sh
# テストが通った行と分岐の割合を測る。コンテナの中で流す：docker compose run --rm dev sh tools/coverage.sh
# 普段の検査（tools/check.sh）とは別のフォルダに、数える仕組みを入れてビルドする。割合が低くても落とさない。
set -eu
cd "$(dirname "$0")/.."
export PYTHONPATH=tools PYTHONDONTWRITEBYTECODE=1
CMAKE_DIR=build/coverage
export VECU_BUILD_DIR="$PWD/$CMAKE_DIR"

# 毎回、空から作る。前の計測の数や、名前を変えたファイルの記録が残ると、割合がずれる
rm -rf "$CMAKE_DIR"
cmake -S . -B "$CMAKE_DIR" -G Ninja -DPython3_EXECUTABLE=/opt/venv/bin/python \
  -DVECU_COVERAGE=ON -DVECU_SANITIZE=OFF
cmake --build "$CMAKE_DIR"

ctest --test-dir "$CMAKE_DIR" --output-on-failure
python -m pytest tests/integration -p no:cacheprovider

# 対象は、手で書いた C と生成した C。テスト自体は数えない
gcovr --root . \
  --filter 'bsw/' --filter 'ecu_[ab]/' --filter "$CMAKE_DIR/generated/" \
  --txt-metric line --txt-metric branch --txt - --markdown "$CMAKE_DIR/coverage.md" --print-summary \
  "$CMAKE_DIR"
