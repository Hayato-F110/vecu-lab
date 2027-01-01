#!/bin/sh
# 最適化を付けて ECU の2つを作り、警告だけを見る（動かさない）。tools/check.sh から流す。
# 最適化しないと出ない警告がある（配列の終わりを越えるくり返しなど）。
# 1つの関数が使うスタックの量も、ここで見る。ふだんのビルドは ASan がスタックを膨らませるので、正しい量にならない
set -u
cd "$(dirname "$0")/.." || exit 1
for os in own freertos; do
  cmake -S . -B "build/warnings-$os" -G Ninja -DPython3_EXECUTABLE=/opt/venv/bin/python -DVECU_OS="$os" \
    -DVECU_SANITIZE=OFF -DCMAKE_C_FLAGS="-O2 -Wstack-usage=512" \
    && cmake --build "build/warnings-$os" --target ecu_a ecu_b \
    || { echo "NG $os：最適化を付けたビルドで、警告が出た"; exit 1; }
done
echo "2つの OS の版で、警告0件"
