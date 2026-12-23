#!/bin/sh
# 一括の検査。コンテナの中で流す：docker compose run --rm dev tools/check.sh
# ビルドのあと、互いに頼らない検査を同時に流す。1つでも落ちたら、その出力を全部出して 1 で終わる。
set -u
cd "$(dirname "$0")/.." || exit 1
export PYTHONPATH=tools PYTHONDONTWRITEBYTECODE=1
OUT=build/reports
CMAKE_DIR=build/cmake
mkdir -p "$OUT" || exit 1
rm -f "$OUT"/*.code "$OUT"/*.txt

# 仮想 CAN が作れるかを先に見る。だめなら、直し方を出して止まる
if ! ip link add vccheck type vcan 2> /dev/null; then
  echo "NG vcan：カーネルに仮想 CAN のモジュールが読み込まれていない。README.md「仮想 CAN が使えないとき」"
  exit 1
fi
ip link del vccheck

cmake -S . -B "$CMAKE_DIR" -G Ninja -DPython3_EXECUTABLE=/opt/venv/bin/python > "$OUT/build.txt" 2>&1 \
  && cmake --build "$CMAKE_DIR" >> "$OUT/build.txt" 2>&1 \
  || { cat "$OUT/build.txt"; echo "NG build"; exit 1; }
echo "OK build"

run() { # run 名前 コマンド…
  name=$1; shift
  ( "$@" > "$OUT/$name.txt" 2>&1; echo $? > "$OUT/$name.code" ) &
}
run unit ctest --test-dir "$CMAKE_DIR" --output-on-failure
run generator python -m pytest tests/gen -p no:cacheprovider
run docs python -m pytest tests/docs -p no:cacheprovider
run ci-config python -m pytest tests/ci -p no:cacheprovider
run integration python -m pytest tests/integration -p no:cacheprovider
# でたらめな入力の短い版（種と件数は固定）。長い版は tools/fuzz.sh long
# 優先度を下げる（nice）：CPU を取り合って、10秒を本当の時計で測る結合テストを遅らせないため
run fuzz nice -n 19 sh tools/fuzz.sh short
run ruff ruff check --no-cache .
run ruff-format ruff format --no-cache --check .
run mypy mypy --cache-dir=/tmp/mypy
run clang-format sh -c 'find bsw ecu_a ecu_b tests -name "*.[ch]" -exec clang-format --dry-run --Werror {} +'
run cppcheck cppcheck --std=c11 -q --check-level=exhaustive --error-exitcode=1 --inline-suppr --enable=warning,performance,portability \
  --suppress=missingIncludeSystem -I bsw/include -D_GNU_SOURCE bsw ecu_a ecu_b
# MISRA C の適用の範囲（docs/standard/03-coding.md）：SWC・生成した RTE・PC に頼らない BSW
for ecu in ecu_a ecu_b; do
  run "misra-$ecu" cppcheck --std=c11 -q --check-level=exhaustive --error-exitcode=1 --inline-suppr --addon=misra --enable=style \
    --suppressions-list=config/misra-suppressions.txt \
    -I bsw/include -I "$CMAKE_DIR/generated/$ecu" bsw/secpdu bsw/challenge bsw/keym bsw/bswm bsw/csm bsw/os "$ecu/swc" "$CMAKE_DIR/generated/$ecu"
done
wait

failed=0
for code in "$OUT"/*.code; do
  name=$(basename "$code" .code)
  if [ "$(cat "$code")" = 0 ]; then
    echo "OK $name：$(tail -n 1 "$OUT/$name.txt")"
  else
    failed=1
    echo "NG $name"
    cat "$OUT/$name.txt"
  fi
done
exit $failed
