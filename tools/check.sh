#!/bin/sh
# 一括の検査。コンテナの中で流す：docker compose run --rm dev sh tools/check.sh
# ビルドのあと、互いに頼らない検査を同時に流す。1つでも落ちたら、その出力を全部出して 1 で終わる。
# 検査の名前（下の「run 名前」）を渡すと、ビルドのあと、それだけを流す。コミットの前に tools/quick.py が使う
set -u
cd "$(dirname "$0")/.." || exit 1
export PYTHONPATH=tools PYTHONDONTWRITEBYTECODE=1
OUT=build/reports
CMAKE_DIR=build/cmake
# OS の層を FreeRTOS に替えた版（docs/standard/01-architecture.md）
RTOS_DIR=build/cmake-freertos
# 名前の間違いを、飛ばして合格にしない
NAMES=$(sed -n 's/^run \([a-z_-]*\) .*/\1/p' tools/check.sh)
ONLY=" $* "
NO_RESULT=none
for name in "$@"; do
  echo "$NAMES" | grep -qxF -e "$name" || { echo "NG 知らない検査：$name"; exit 2; }
done
mkdir -p "$OUT" || exit 1
# 同じ作業場所で2つ同時に流すと、先に落ちた検査の結果を消して合格に見せる。終わるまで鍵を持ち、2つ目は始めない
exec 9> build/check.lock
flock -n 9 || { echo "NG ほかの検査が動いている。終わってから流す"; exit 2; }
rm -f "$OUT"/*.code "$OUT"/*.txt

# 仮想 CAN が作れるかを先に見る。だめなら、直し方を出して止まる
if ! ip link add vccheck type vcan 2> /dev/null; then
  echo "NG vcan：カーネルに仮想 CAN のモジュールが読み込まれていない。README.md「仮想 CAN が使えないとき」"
  exit 1
fi
ip link del vccheck

cmake -S . -B "$CMAKE_DIR" -G Ninja -DPython3_EXECUTABLE=/opt/venv/bin/python > "$OUT/build.txt" 2>&1 \
  && cmake --build "$CMAKE_DIR" >> "$OUT/build.txt" 2>&1 \
  && cmake -S . -B "$RTOS_DIR" -G Ninja -DPython3_EXECUTABLE=/opt/venv/bin/python -DVECU_OS=freertos >> "$OUT/build.txt" 2>&1 \
  && cmake --build "$RTOS_DIR" >> "$OUT/build.txt" 2>&1 \
  || { cat "$OUT/build.txt"; echo "NG build"; exit 1; }
echo "OK build"

run() { # run 名前 コマンド…。名前を渡されたときは、ほかの検査を飛ばす
  name=$1; shift
  case "$ONLY" in "  " | *" $name "*) ;; *) return ;; esac
  # 先に「結果なし」と書く。途中で止められた検査（メモリー不足など）は、上書きできないので、下の判定で NG になる
  echo "$NO_RESULT" > "$OUT/$name.code" || { echo "NG $name：結果を書く場所がない"; exit 1; }
  ( "$@" > "$OUT/$name.txt" 2>&1; echo $? > "$OUT/$name.code" ) &
}
# --no-tests=error：テストが1件も見つからないときも、落とす
run unit ctest --test-dir "$CMAKE_DIR" --output-on-failure --no-tests=error
# 最適化を付けたビルドの警告
run warnings sh tools/warnings.sh
run unit-freertos ctest --test-dir "$RTOS_DIR" --output-on-failure --no-tests=error
# 生成した C の書き方・警告・整形を、設定の組ごとに見る。1つで約2分かかるので、ほかの生成器のテストと同時に流す
run generated-code python -m pytest tests/gen/test_generated_code.py -p no:cacheprovider
run generator python -m pytest tests/gen -p no:cacheprovider --ignore=tests/gen/test_generated_code.py
run docs python -m pytest tests/docs -p no:cacheprovider
# tests/ci の中の1つ。約2秒で済み、C を直すとよく落ちるので、名前を分ける
run mutation-texts python -m pytest tests/ci/test_mutation_texts.py -p no:cacheprovider
# これも tests/ci の中の1つ。承認の番号のない「指摘を消すコメント」と、MISRA C の検査に渡し忘れた C を見つける
run misra-scope python -m pytest tests/ci/test_misra_scope.py -p no:cacheprovider
# 上の2つは、2回流さないように外す
run ci-config python -m pytest tests/ci -p no:cacheprovider \
  --ignore=tests/ci/test_mutation_texts.py --ignore=tests/ci/test_misra_scope.py
# 検査の道具に、わざと誤りを入れた C を渡す。守りを外す確かめが、壊し方ごとに流し直さないように、tests/ci/ と分ける
run checks python -m pytest tests/checks -p no:cacheprovider
# Simulink のモデルの出力の記録と、C の出力を比べる（docs/model-comparison.md）
run model python -m pytest tests/model -p no:cacheprovider
run integration python -m pytest tests/integration -m "not realtime" -p no:cacheprovider
# でたらめな入力の短い版（種と件数は固定）。長い版は tools/fuzz.sh long
# 優先度を下げる（nice）：CPU を取り合って、結合テストを遅らせないため
run fuzz nice -n 19 sh tools/fuzz.sh short
run ruff ruff check --no-cache .
run ruff-format ruff format --no-cache --check .
run mypy mypy --cache-dir=/tmp/mypy
# Simulink が生成した C（tests/model/generated/）は、手で直さないので見ない
run clang-format sh -c 'find bsw ecu_a ecu_b tests -path tests/model/generated -prune -o -name "*.[ch]" -exec clang-format --style=file:.clang-format --dry-run --Werror {} +'
# 生成した C も見る。破っていたら、生成したファイルではなく、生成器（tools/vecugen/）を直す。
# 行の長さは、設定に書いた名前の長さで変わり、設定を書く人には直せないので、見ない
run clang-format-generated sh -c 'sed "s/^ColumnLimit:.*/ColumnLimit: 0/" .clang-format > /tmp/generated.clang-format \
  && find build/cmake/generated -name "*.[ch]" -exec clang-format --style=file:/tmp/generated.clang-format --dry-run --Werror {} +'
# C の書き方の決まり（docs/standard/03-coding.md のうち、道具で見られるものと、分かれ道の数）。例外は config/c_rules.yaml。
# テストの C も見る。Simulink が生成した C は、手で直さないので、外の部品として扱う
run c-rules python tools/c_rules.py --generated "$CMAKE_DIR/generated" -I bsw/include -I bsw/os -I bsw/os_freertos -I bsw/platform \
  -I bsw/secpdu -I bsw/bswm -I bsw/keym -I ecu_a/swc -I ecu_b/swc -I tests/unit -I tests/model -I tests/fuzz \
  --outside tests/model/generated --outside tests/model/matlab_types --outside /opt/unity --outside /usr/include --outside /opt/wolfssl/include --outside /opt/freertos/include --outside /opt/freertos/portable/ThirdParty/GCC/Posix \
  $(find bsw ecu_a ecu_b tests "$CMAKE_DIR/generated" -path tests/model/generated -prune -o -name '*.c' -print | sort)
# C のインクルードの決まり（並び順・使っていないヘッダー・層の境界）。表は config/c_includes.yaml
run c-includes python tools/c_includes.py --generated "$CMAKE_DIR/generated"
run cppcheck cppcheck --std=c11 -q --check-level=exhaustive --error-exitcode=1 --inline-suppr --enable=warning,performance,portability \
  --suppress=missingIncludeSystem -I bsw/include -D_GNU_SOURCE bsw ecu_a ecu_b
# 手書きの製品の C に、誤りやすい書き方を見る道具（clang-tidy）と、むだな計算・使わない値を見る種類（cppcheck の style）
run clang-tidy sh tools/static.sh tidy "$CMAKE_DIR"
run clang-tidy-freertos sh tools/static.sh tidy "$RTOS_DIR" bsw/os_freertos/OsFreeRtos.c
run cppcheck-style sh tools/static.sh style
# MISRA C：手書きの C と生成した C の全部（docs/standard/03-coding.md「適用の範囲」）
run misra-ecu_a sh tools/misra.sh ecu_a "$CMAKE_DIR/generated"
run misra-ecu_b sh tools/misra.sh ecu_b "$CMAKE_DIR/generated"
# FreeRTOS の版で、自分で書いた所だけ。/opt の中は外の部品なので、指摘を出さない。
# 2.5（使っていないマクロ）と 8.7（ほかで使わない関数）は、使う側の部品が、ここに入っていないので外す
run misra-freertos cppcheck --std=c11 -q --error-exitcode=1 --inline-suppr --addon=misra --enable=style \
  --suppressions-list=config/misra-suppressions.txt --suppress='*:/opt/freertos/*' --suppress=misra-c2012-2.5 --suppress=misra-c2012-8.7 -D_GNU_SOURCE -D__linux__ \
  -I bsw/include -I bsw/os -I bsw/os_freertos -I /opt/freertos/include \
  -I /opt/freertos/portable/ThirdParty/GCC/Posix bsw/os/Os.c bsw/os_freertos
wait
# 本当の時計で時間を測るテスト。PC が混むと周期が遅れるので、単独で流す（保存先はメモリーの上。tests/integration/conftest.py）
run integration-realtime python -m pytest tests/integration -m realtime -p no:cacheprovider
wait
# 処理時間を測れること（速さは見ない。docs/timing.md）。本当の時計を使うので、これも単独で流す
run timing python -m pytest tests/timing -p no:cacheprovider
wait
# 同じ結合・攻撃のテストを、FreeRTOS の版でもう1回。上と同じ理由で、単独で流す
run integration-freertos env VECU_OS=freertos VECU_BUILD_DIR="$PWD/$RTOS_DIR" \
  python -m pytest tests/integration -p no:cacheprovider
wait

failed=0
for code in "$OUT"/*.code; do
  [ -e "$code" ] || { echo "NG 検査が1つも流れなかった"; exit 1; }
  name=$(basename "$code" .code)
  result=$(cat "$code")
  if [ "$result" = 0 ]; then
    echo "OK $name：$(tail -n 1 "$OUT/$name.txt")"
  else
    failed=1
    case "$result" in
      "$NO_RESULT") echo "NG $name：結果を残さずに止まった" ;;
      *) echo "NG $name" ;;
    esac
    cat "$OUT/$name.txt"
  fi
done
exit $failed
