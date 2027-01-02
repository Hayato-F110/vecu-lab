# 仮想 ECU（ecu_a・ecu_b）と、C のテストのビルド。C を生成してから作る。流し方は tools/check.sh
cmake_minimum_required(VERSION 3.28)
project(vecu_lab C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# メモリーの誤りと未定義の動作を、動かしたときに見つける検査（ASan・UBSan）
option(VECU_SANITIZE "ASan and UBSan" ON)
# テストが通った行と分岐を数える（tools/coverage.sh が使う。普段の検査では使わない）
option(VECU_COVERAGE "gcov" OFF)
# ファジング（tools/fuzz.sh）。clang でだけ作れる。ON のときは、ほかのもの（ECU・単体テスト）を作らない
option(VECU_FUZZ "libFuzzer" OFF)
# 処理時間を測る専用の ECU（tools/timing.sh が使う。ふだんの ecu_a・ecu_b には何も足さない）
option(VECU_TIMING "timing" OFF)
if(VECU_TIMING AND (VECU_SANITIZE OR NOT CMAKE_C_FLAGS MATCHES "-O2"))
  message(FATAL_ERROR "VECU_TIMING は、-DVECU_SANITIZE=OFF -DCMAKE_C_FLAGS=-O2 と一緒に使う")
endif()
# OS の層の版：own（自作）か freertos（FreeRTOS の Linux 版）。SWC と、ほかの BSW は同じものを使う
set(VECU_OS own CACHE STRING "own / freertos")
if(NOT VECU_OS MATCHES "^(own|freertos)$")
  message(FATAL_ERROR "VECU_OS は own か freertos：${VECU_OS}")
endif()

# 守られたフレームの部品。受ける側と窓口、送る側、認証へ渡す値、外側の解析
set(SECPDU_SOURCES bsw/secpdu/SecPdu.c bsw/secpdu/SecPdu_Held.c bsw/secpdu/SecPdu_Queue.c bsw/secpdu/SecPdu_Route.c bsw/secpdu/SecPdu_Tx.c bsw/secpdu/SecPdu_Bind.c bsw/secpdu/SecPdu_Parse.c)

# 電源を切っても残す値。別のプロセスを作る NvM_Process.c と、その本体 NvM_Worker.c は、使う所で足す（テストは代役に替えるため）
set(NVM_SOURCES bsw/platform/NvM.c bsw/platform/NvM_Lock.c bsw/platform/NvM_Slot.c bsw/platform/NvM_Key.c bsw/platform/NvM_File.c bsw/platform/NvM_Place.c bsw/platform/NvM_Message.c bsw/platform/NvM_Reply.c)

add_library(vecu_options INTERFACE)
target_compile_options(vecu_options INTERFACE
  -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Wshadow -Wstrict-prototypes
  -Wmissing-prototypes -Wcast-align -Wformat=2 -Wundef -fstack-protector-strong
  # const を外す変換、書き換えられる文字列、長さが動くときに決まる配列、古い形の関数、C11 にない書き方
  -Wcast-qual -Wwrite-strings -Wvla -Wold-style-definition -pedantic-errors)
# gcc だけが知る指定：計算の途中で広がった型を狭い型に戻す所、CPU によらず、境界のずれたポインターへの変換
if(CMAKE_C_COMPILER_ID STREQUAL "GNU")
  target_compile_options(vecu_options INTERFACE -Warith-conversion -Wcast-align=strict)
endif()
target_compile_definitions(vecu_options INTERFACE _GNU_SOURCE)
if(VECU_SANITIZE)
  target_compile_options(vecu_options INTERFACE -fsanitize=address,undefined -fno-sanitize-recover=all -g)
  target_link_options(vecu_options INTERFACE -fsanitize=address,undefined)
endif()
if(VECU_COVERAGE)
  # 最適化で行や分岐がまとめられると数がずれるので、最適化しない
  target_compile_options(vecu_options INTERFACE --coverage -O0 -g -fprofile-update=atomic)
  target_link_options(vecu_options INTERFACE --coverage)
endif()

# ---- 生成：設定・スキーマ・テンプレートのどれかが変わったら、必ず作り直す ----
set(GENERATED ${CMAKE_BINARY_DIR}/generated)
file(GLOB_RECURSE GENERATOR_INPUTS CONFIGURE_DEPENDS
  ${CMAKE_SOURCE_DIR}/config/*.yaml ${CMAKE_SOURCE_DIR}/config/*.json
  ${CMAKE_SOURCE_DIR}/tools/vecugen/*.py ${CMAKE_SOURCE_DIR}/tools/vecugen/*.j2)
set(GENERATED_FILES)
foreach(ecu ecu_a ecu_b)
  list(APPEND GENERATED_FILES ${GENERATED}/${ecu}/Rte.h ${GENERATED}/${ecu}/Rte.c
    ${GENERATED}/${ecu}/Rte_Valid.h ${GENERATED}/${ecu}/Rte_Valid.c ${GENERATED}/${ecu}/Bsw_Cfg.c)
endforeach()
find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_custom_command(
  OUTPUT ${GENERATED}/stamp
  BYPRODUCTS ${GENERATED_FILES}
  COMMAND ${CMAKE_COMMAND} -E env PYTHONPATH=${CMAKE_SOURCE_DIR}/tools PYTHONDONTWRITEBYTECODE=1
          ${Python3_EXECUTABLE} -m vecugen generate --out ${GENERATED}
  COMMAND ${CMAKE_COMMAND} -E touch ${GENERATED}/stamp
  DEPENDS ${GENERATOR_INPUTS}
  WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
  VERBATIM)
add_custom_target(generate DEPENDS ${GENERATED}/stamp)

# ---- wolfSSL（crypto の層だけが使う） ----
add_library(wolfssl STATIC IMPORTED)
set_target_properties(wolfssl PROPERTIES
  IMPORTED_LOCATION /opt/wolfssl/lib/libwolfssl.a
  INTERFACE_INCLUDE_DIRECTORIES /opt/wolfssl/include
  INTERFACE_LINK_LIBRARIES m)

# 受信の解析を Rust で書いたもの。比べる試験だけが使い、ECU には入れない（docs/c-and-rust.md）
# lto=fat：Rust の標準の部品のうち、使う所だけを残す。ないと、使わない後始末の処理を探してリンクに失敗する
set(RUST_PARSE ${CMAKE_BINARY_DIR}/librust_parse.a)
add_custom_command(OUTPUT ${RUST_PARSE}
  COMMAND rustc --edition 2021 --crate-type staticlib -C panic=abort -C lto=fat -C opt-level=2 -C overflow-checks=on
    -o ${RUST_PARSE} ${CMAKE_SOURCE_DIR}/tests/rust/parse.rs
  DEPENDS tests/rust/parse.rs VERBATIM)
add_custom_target(rust_parse DEPENDS ${RUST_PARSE})

# ---- ファジング：CAN・不揮発メモリー・乱数・時計を偽物に替え、受信の処理だけを動かす ----
if(VECU_FUZZ)
  if(NOT CMAKE_C_COMPILER_ID STREQUAL "Clang")
    message(FATAL_ERROR "VECU_FUZZ は clang でだけ使える（tools/fuzz.sh で流す）")
  endif()
  # OS の関数を、fuzz_can.c の代役に替える。全体で替えると、libFuzzer 自身の読み書きにも効いてしまう
  set_source_files_properties(bsw/platform/CanIf.c PROPERTIES COMPILE_DEFINITIONS
    "socket=__wrap_socket;setsockopt=__wrap_setsockopt;ioctl=__wrap_ioctl;bind=__wrap_bind;close=__wrap_close;read=__wrap_read;write=__wrap_write")
  # 乱数だけを偽物に替え、暗号の計算は本物を使う
  set_source_files_properties(bsw/crypto/Crypto.c PROPERTIES COMPILE_DEFINITIONS Crypto_Random=Real_Crypto_Random)
  set(FUZZ_SOURCES
    tests/fuzz/fuzz_rx.c tests/fuzz/fuzz_cycle.c tests/fuzz/fuzz_start.c # 入口と操作、1周期、起動
    tests/fuzz/fuzz_input.c tests/fuzz/fuzz_frame.c tests/fuzz/fuzz_build.c tests/fuzz/fuzz_break.c # 入力とフレーム
    tests/fuzz/fuzz_fakes.c tests/fuzz/fuzz_secrets.c tests/fuzz/fuzz_can.c tests/fuzz/rust_parse.c # 代役と、Rust との比較
    tests/fuzz/fuzz_model.c tests/fuzz/fuzz_judge.c tests/fuzz/fuzz_deliver.c
    tests/fuzz/fuzz_queue.c tests/fuzz/fuzz_drain.c tests/fuzz/fuzz_arrive.c # 模型
    tests/fuzz/fuzz_check.c tests/fuzz/fuzz_after.c tests/fuzz/fuzz_facts.c # 照らし合わせ
    tests/fuzz/fuzz_common.c tests/fuzz/fuzz_setup.c tests/fuzz/fuzz_report.c) # 共通
  # スタックの深さは記録しない。起動のたびにアドレスがずれると深さの値も変わることがあり、同じ種でも、選ぶ入力が変わってしまう。
  # 深い再帰を見つけるための記録で、ECU のコードは再帰を使わない（docs/standard/03-coding.md）
  set(FUZZ_COVERAGE -fsanitize=fuzzer-no-link -fno-sanitize-coverage=stack-depth)
  foreach(ecu ecu_a ecu_b)
    # RTE に渡るところを記録してから、本物を呼ぶ
    set_source_files_properties(${GENERATED}/${ecu}/Rte.c PROPERTIES COMPILE_DEFINITIONS
      "Rte_OnMessage=Real_Rte_OnMessage;Rte_OnMessageLost=Real_Rte_OnMessageLost;Rte_OnMessageArrived=Real_Rte_OnMessageArrived")
    add_executable(fuzz_${ecu} ${FUZZ_SOURCES} tests/fuzz/swc_${ecu}.c ${GENERATED}/${ecu}/Rte.c ${GENERATED}/${ecu}/Rte_Valid.c ${GENERATED}/${ecu}/Bsw_Cfg.c
      bsw/platform/CanIf.c ${SECPDU_SOURCES} bsw/challenge/Challenge.c bsw/keym/KeyM.c bsw/bswm/BswM.c bsw/csm/Csm.c
      bsw/crypto/Crypto.c)
    add_dependencies(fuzz_${ecu} generate rust_parse)
    target_include_directories(fuzz_${ecu} PRIVATE ${GENERATED}/${ecu} bsw/include bsw/secpdu tests/fuzz)
    target_compile_options(fuzz_${ecu} PRIVATE -O1 ${FUZZ_COVERAGE})
    target_link_options(fuzz_${ecu} PRIVATE -fsanitize=fuzzer)
    target_link_libraries(fuzz_${ecu} PRIVATE vecu_options wolfssl ${RUST_PARSE})
  endforeach()
  # C と Rust に同じ入力を入れて比べる
  add_executable(fuzz_parse tests/fuzz/fuzz_parse.c tests/fuzz/rust_parse.c bsw/secpdu/SecPdu_Parse.c)
  add_dependencies(fuzz_parse rust_parse)
  target_include_directories(fuzz_parse PRIVATE bsw/include bsw/secpdu)
  target_compile_options(fuzz_parse PRIVATE -O1 ${FUZZ_COVERAGE})
  target_link_options(fuzz_parse PRIVATE -fsanitize=fuzzer)
  target_link_libraries(fuzz_parse PRIVATE vecu_options ${RUST_PARSE})
  # 入力の行の処理。読み込みだけを代役に替える
  set_source_files_properties(bsw/platform/EcuM_Input.c PROPERTIES COMPILE_DEFINITIONS "read=__wrap_read")
  add_executable(fuzz_line tests/fuzz/fuzz_line.c tests/fuzz/fuzz_expect.c bsw/platform/EcuM_Input.c)
  target_include_directories(fuzz_line PRIVATE bsw/include bsw/platform)
  target_compile_options(fuzz_line PRIVATE -O1 ${FUZZ_COVERAGE})
  target_link_options(fuzz_line PRIVATE -fsanitize=fuzzer)
  target_link_libraries(fuzz_line PRIVATE vecu_options)
  return()
endif()

add_library(crypto STATIC bsw/crypto/Crypto.c)
target_include_directories(crypto PUBLIC bsw/include)
target_link_libraries(crypto PRIVATE vecu_options wolfssl)

# ---- OS の層 ----
if(VECU_OS STREQUAL freertos)
  set(FREERTOS /opt/freertos)
  set(FREERTOS_PORT ${FREERTOS}/portable/ThirdParty/GCC/Posix)
  # 警告の設定（vecu_options）は付けない。外の部品なので直せない
  add_library(freertos STATIC ${FREERTOS}/tasks.c ${FREERTOS}/list.c ${FREERTOS}/queue.c
    ${FREERTOS_PORT}/port.c ${FREERTOS_PORT}/utils/wait_for_event.c)
  target_include_directories(freertos SYSTEM PUBLIC ${FREERTOS}/include ${FREERTOS_PORT})
  target_include_directories(freertos PUBLIC bsw/os_freertos)
  target_compile_definitions(freertos PRIVATE "_GNU_SOURCE=") # port.c の中の定義と同じ形（空）にする
  target_link_libraries(freertos PUBLIC pthread)
  if(VECU_SANITIZE)
    target_compile_options(freertos PRIVATE -fsanitize=address,undefined -fno-sanitize-recover=all -g)
  endif()
  add_library(os STATIC bsw/os/Os.c bsw/os_freertos/OsFreeRtos.c)
  target_link_libraries(os PRIVATE freertos)
else()
  add_library(os STATIC bsw/os/Os.c bsw/os/OsOwn.c)
endif()
target_include_directories(os PRIVATE bsw/include bsw/os)
target_link_libraries(os PRIVATE vecu_options)

# ---- ECU ----
foreach(ecu ecu_a ecu_b)
  file(GLOB SWC_SOURCES CONFIGURE_DEPENDS ${ecu}/swc/*.c)
  add_executable(${ecu}
    ${ecu}/main.c ${SWC_SOURCES} ${GENERATED}/${ecu}/Rte.c ${GENERATED}/${ecu}/Rte_Valid.c ${GENERATED}/${ecu}/Bsw_Cfg.c
    ${SECPDU_SOURCES} bsw/challenge/Challenge.c bsw/keym/KeyM.c bsw/bswm/BswM.c bsw/csm/Csm.c
    bsw/platform/CanIf.c bsw/platform/EcuM.c bsw/platform/EcuM_Input.c bsw/platform/EcuM_Memory.c bsw/platform/EcuM_Output.c bsw/platform/EcuM_Prepare.c bsw/platform/EcuM_Standard.c bsw/platform/EcuM_Stored.c ${NVM_SOURCES} bsw/platform/NvM_Process.c bsw/platform/NvM_Worker.c)
  add_dependencies(${ecu} generate)
  target_include_directories(${ecu} PRIVATE ${GENERATED}/${ecu} bsw/include)
  target_link_libraries(${ecu} PRIVATE vecu_options crypto os)
endforeach()

# 終わったあとに鍵が残っていないかを見る、試験用の入口。main.c だけを替える
get_target_property(ecu_b_sources ecu_b SOURCES)
list(REMOVE_ITEM ecu_b_sources ecu_b/main.c)
add_executable(keys_after_run tests/integration/keys_after_run.c tests/unit/csm_use.c ${ecu_b_sources})
add_dependencies(keys_after_run generate)
target_include_directories(keys_after_run PRIVATE ${GENERATED}/ecu_b bsw/include tests/unit)
target_link_libraries(keys_after_run PRIVATE vecu_options crypto os)
# 終わるときに呼ばれたかを見る
target_link_options(keys_after_run PRIVATE -Wl,--wrap=SecPdu_DeInit)

# ---- 処理時間を測る専用の ECU ----
if(VECU_TIMING)
  foreach(ecu ecu_a ecu_b)
    get_target_property(sources ${ecu} SOURCES)
    add_executable(${ecu}_timing ${sources} tests/timing/timing.c tests/timing/timing_save.c)
    add_dependencies(${ecu}_timing generate)
    target_include_directories(${ecu}_timing PRIVATE ${GENERATED}/${ecu} bsw/include bsw/os)
    target_link_libraries(${ecu}_timing PRIVATE vecu_options crypto os)
    # 処理の入口を、tests/timing/timing.c の __wrap_* に替える
    target_link_options(${ecu}_timing PRIVATE
      -Wl,--wrap=Os_AdvanceTick,--wrap=Os_RunTick,--wrap=Os_RunTask,--wrap=CanIf_MainFunction,--wrap=SecPdu_RxIndication
      -Wl,--wrap=SecPdu_MainFunction,--wrap=Rte_OnMessage
      -Wl,--wrap=Challenge_OnStart,--wrap=Challenge_OnChallenge,--wrap=Challenge_MainFunction
      -Wl,--wrap=Crypto_Decrypt,--wrap=Crypto_Encrypt,--wrap=NvM_WriteKey,--wrap=NvM_RequestCounter,--wrap=NvM_GetStatus)
  endforeach()
endif()

# ---- 単体テスト（Unity） ----
enable_testing()
add_library(unity STATIC /opt/unity/unity.c)
target_include_directories(unity PUBLIC /opt/unity)

# 名前の終わりの _20ms は、同じテストを、Runnable の周期が 20 ms の場合で作ったもの（10秒が周期に左右されないことの確かめ）
foreach(name test_smart_unlock test_smart_unlock_20ms test_smart_unlock_speed test_lock_check test_lock_check_20ms test_lock_change test_lock_change_20ms)
  string(REPLACE "_20ms" "" source ${name})
  add_executable(${name} tests/unit/${source}.c tests/unit/lock_check_reset.c tests/unit/unlock_rte.c tests/unit/count.c)
  add_dependencies(${name} generate)
  target_include_directories(${name} PRIVATE ${GENERATED}/ecu_b bsw/include ecu_b/swc)
endforeach()
target_compile_definitions(test_smart_unlock_20ms PRIVATE TEST_STEP_PERIOD_MS=20U)
target_compile_definitions(test_lock_check_20ms PRIVATE TEST_STEP_PERIOD_MS=20U)
target_compile_definitions(test_lock_change_20ms PRIVATE TEST_STEP_PERIOD_MS=20U)

# SmartUnlock の C に入力の CSV を入れ、Simulink のモデルの出力と比べる（tests/model/）
add_executable(smart_unlock_csv tests/model/smart_unlock_csv.c tests/model/csv_row.c ecu_b/swc/LockCheck.c)
add_dependencies(smart_unlock_csv generate)
target_include_directories(smart_unlock_csv PRIVATE ${GENERATED}/ecu_b bsw/include ecu_b/swc)
target_link_libraries(smart_unlock_csv PRIVATE vecu_options)

# 同じことを、モデルから自動生成した C で行う。ECU には入れない
add_executable(codegen_csv tests/model/codegen_csv.c tests/model/csv_row.c
  tests/model/generated/smart_unlock_model.c tests/model/generated/smart_unlock_model_data.c)
target_include_directories(codegen_csv PRIVATE tests/model/generated tests/model/matlab_types bsw/include)
target_link_libraries(codegen_csv PRIVATE vecu_options)

add_executable(test_speed_sender tests/unit/test_speed_sender.c tests/unit/count.c)
add_dependencies(test_speed_sender generate)
target_include_directories(test_speed_sender PRIVATE ${GENERATED}/ecu_a bsw/include ecu_a/swc)

# ファイルを書く関数を、テストの中の __wrap_* に差し替える（途中で止める・失敗させる・順番を見る）
foreach(name test_nvm test_nvm_key)
  add_executable(${name} tests/unit/${name}.c tests/unit/nvm_bench.c tests/unit/nvm_calls.c tests/unit/nvm_files.c tests/unit/nvm_serve.c
    tests/unit/count.c ${NVM_SOURCES} bsw/platform/NvM_Worker.c)
  target_include_directories(${name} PRIVATE bsw/include bsw/platform)
  target_link_options(${name} PRIVATE
    -Wl,--wrap=open,--wrap=write,--wrap=pwrite,--wrap=fsync,--wrap=close,--wrap=rename,--wrap=unlink)
endforeach()

# 保存のプロセスとのやり取り：頼む側（テストが保存のプロセスの役）、保存する側（テストが ECU の役）、バイトの並べ方
add_executable(test_nvm_reply tests/unit/test_nvm_reply.c tests/unit/reply_bench.c tests/unit/save_request.c tests/unit/count.c ${NVM_SOURCES})
target_link_options(test_nvm_reply PRIVATE -Wl,--wrap=recv,--wrap=nanosleep)
add_executable(test_nvm_worker tests/unit/test_nvm_worker.c tests/unit/save_request.c tests/unit/count.c
  bsw/platform/NvM_Worker.c bsw/platform/NvM_Message.c bsw/platform/NvM_Slot.c bsw/platform/NvM_File.c bsw/platform/NvM_Place.c)
target_link_options(test_nvm_worker PRIVATE -Wl,--wrap=fsync,--wrap=send)
add_executable(test_nvm_message tests/unit/test_nvm_message.c bsw/platform/NvM_Message.c)
foreach(name test_nvm_reply test_nvm_worker test_nvm_message)
  target_include_directories(${name} PRIVATE bsw/include bsw/platform)
endforeach()

# 標準出力への書き出し。write を、少しずつしか書けない代役に替える
add_executable(test_ecum_output tests/unit/test_ecum_output.c tests/unit/count.c bsw/platform/EcuM_Output.c)
target_include_directories(test_ecum_output PRIVATE bsw/include)
target_link_options(test_ecum_output PRIVATE -Wl,--wrap=write)

# 1周期の処理。ecu_b の全部をつなぎ、1周期に呼ぶ相手だけを差し替える
add_executable(test_ecum_tick tests/unit/test_ecum_tick.c tests/unit/count.c ${ecu_b_sources})
add_dependencies(test_ecum_tick generate)
target_include_directories(test_ecum_tick PRIVATE ${GENERATED}/ecu_b bsw/include bsw/platform)
target_link_libraries(test_ecum_tick PRIVATE crypto os)
target_link_options(test_ecum_tick PRIVATE
  -Wl,--wrap=Os_AdvanceTick,--wrap=SecPdu_MainFunction,--wrap=CanIf_MainFunction,--wrap=Challenge_MainFunction,--wrap=Os_RunTick,--wrap=EcuMOutput_MainFunction)

# ECU が止まって周期が遅れたときの動き。時計・入力待ち・起動の準備を、テストの代役に替える
add_executable(test_ecum_late tests/unit/test_ecum_late.c tests/unit/count.c ${ecu_b_sources})
add_dependencies(test_ecum_late generate)
target_include_directories(test_ecum_late PRIVATE ${GENERATED}/ecu_b bsw/include bsw/platform)
target_link_libraries(test_ecum_late PRIVATE crypto os)
target_link_options(test_ecum_late PRIVATE
  -Wl,--wrap=clock_gettime,--wrap=ppoll,--wrap=EcuMPrepare_All,--wrap=EcuMInput_Read,--wrap=Os_Start,--wrap=Os_RunTick
  -Wl,--wrap=SecPdu_MainFunction,--wrap=CanIf_MainFunction,--wrap=Challenge_MainFunction,--wrap=EcuMOutput_MainFunction
  -Wl,--wrap=EcuMOutput_Ready,--wrap=Dem_Report,--wrap=NvM_Stop,--wrap=NvM_Unlock,--wrap=Rte_OnCyclesSkipped)

# 名前の終わりの _66ms は、設定で許すいちばん長い周期で作ったもの
foreach(name test_secpdu test_held test_held_tick test_held_tick_66ms test_held_update test_held_sender test_held_arrived test_challenge test_challenge_sender test_keym test_keym_init test_message_limit)
  string(REPLACE "_66ms" "" source ${name})
  add_executable(${name} tests/unit/${source}.c
    tests/unit/count.c ${SECPDU_SOURCES} bsw/challenge/Challenge.c bsw/keym/KeyM.c bsw/bswm/BswM.c bsw/csm/Csm.c)
  target_include_directories(${name} PRIVATE bsw/include)
  target_link_libraries(${name} PRIVATE crypto)
endforeach()
# テストの代役（頼まれた保存を、その場で終える）。test_held〜 は、保存が遅れる代役（held_bench.c）を使う
foreach(name test_secpdu test_challenge test_challenge_sender test_keym test_keym_init test_message_limit)
  target_sources(${name} PRIVATE tests/unit/nvm_inline.c)
endforeach()
# RTE への知らせを見ないテスト
foreach(name test_secpdu test_keym test_keym_init test_message_limit)
  target_sources(${name} PRIVATE tests/unit/rte_quiet.c)
endforeach()
# テストの側の、フレームの組み立て
foreach(name test_held test_held_tick test_held_tick_66ms test_held_update test_held_sender test_held_arrived test_challenge test_challenge_sender test_keym)
  target_sources(${name} PRIVATE tests/unit/frame.c)
endforeach()
foreach(name test_held test_held_tick test_held_tick_66ms test_held_update test_held_sender test_held_arrived)
  target_sources(${name} PRIVATE tests/unit/held_bench.c tests/unit/held_steps.c tests/unit/held_config.c)
endforeach()
# 待つ列の場所を知るため、中身を消す関数を差し替える
target_link_options(test_held_update PRIVATE -Wl,--wrap=SecPdu_Wipe)
target_sources(test_keym PRIVATE tests/unit/keym_config.c tests/unit/keym_fakes.c)
target_compile_definitions(test_held_tick_66ms PRIVATE TICK_MS=66U HOLD_TICKS=3U ANSWER_TICKS=2U)
# 問いのテストの、差し替えと道具。乱数の失敗を試すため、__wrap_Crypto_Random に差し替える
foreach(name test_challenge test_challenge_sender)
  target_sources(${name} PRIVATE tests/unit/challenge_bench.c)
  target_link_options(${name} PRIVATE -Wl,--wrap=Crypto_Random)
endforeach()

# 同じ試験を、C と Rust の解析に流す
add_executable(test_parse tests/unit/test_parse.c bsw/secpdu/SecPdu_Parse.c)
add_executable(test_parse_rust tests/unit/test_parse.c)
add_dependencies(test_parse_rust rust_parse)
target_compile_definitions(test_parse PRIVATE PARSE_UNDER_TEST=SecPdu_Parse)
target_compile_definitions(test_parse_rust PRIVATE PARSE_UNDER_TEST=Rust_Parse)
target_link_libraries(test_parse_rust PRIVATE ${RUST_PARSE})
foreach(name test_parse test_parse_rust)
  target_include_directories(${name} PRIVATE bsw/include bsw/secpdu)
endforeach()

add_executable(test_key_receiver tests/unit/test_key_receiver.c tests/unit/count.c ecu_a/swc/KeyReceiver.c)
add_dependencies(test_key_receiver generate)
target_include_directories(test_key_receiver PRIVATE ${GENERATED}/ecu_a bsw/include)

add_executable(test_crypto tests/unit/test_crypto.c)
target_link_libraries(test_crypto PRIVATE crypto)

# 鍵の表の後始末。鍵を読む所は、テストの中の代役
add_executable(test_csm tests/unit/test_csm.c tests/unit/count.c tests/unit/csm_use.c bsw/csm/Csm.c)
target_include_directories(test_csm PRIVATE bsw/include)
target_link_libraries(test_csm PRIVATE crypto)

add_executable(test_ecum_standard tests/unit/test_ecum_standard.c bsw/platform/EcuM_Standard.c)
target_include_directories(test_ecum_standard PRIVATE bsw/include bsw/platform)

add_executable(test_bswm tests/unit/test_bswm.c bsw/bswm/BswM.c)
target_include_directories(test_bswm PRIVATE bsw/include)

# 生成した RTE（ecu_b と ecu_a）
foreach(name test_rte test_rte_skip test_rte_output)
  add_executable(${name} tests/unit/${name}.c tests/unit/count.c ${GENERATED}/ecu_b/Rte.c ${GENERATED}/ecu_b/Rte_Valid.c)
  add_dependencies(${name} generate)
  target_include_directories(${name} PRIVATE ${GENERATED}/ecu_b bsw/include)
endforeach()
target_sources(test_rte PRIVATE tests/unit/rte_bench.c)
target_sources(test_rte_skip PRIVATE tests/unit/rte_bench.c)
add_executable(test_rte_a tests/unit/test_rte_a.c tests/unit/count.c ${GENERATED}/ecu_a/Rte.c ${GENERATED}/ecu_a/Rte_Valid.c)
add_dependencies(test_rte_a generate)
target_include_directories(test_rte_a PRIVATE ${GENERATED}/ecu_a bsw/include)

# 生成した Os_CallTask（ecu_a）
add_executable(test_call_task tests/unit/test_call_task.c tests/unit/count.c ${GENERATED}/ecu_a/Bsw_Cfg.c)
add_dependencies(test_call_task generate)
target_include_directories(test_call_task PRIVATE ${GENERATED}/ecu_a bsw/include)

# 別々に決めた定数どうしの関係
add_executable(test_constants tests/unit/test_constants.c)
target_include_directories(test_constants PRIVATE bsw/include bsw/secpdu)

# OS の層。VECU_OS で選んだ版を試す
foreach(name test_os test_os_limit)
  add_executable(${name} tests/unit/${name}.c)
  target_include_directories(${name} PRIVATE bsw/include)
  target_link_libraries(${name} PRIVATE os)
endforeach()

# FreeRTOS の時計の幅。自作の版には、この型がない
if(VECU_OS STREQUAL freertos)
  add_executable(test_os_clock tests/unit/test_os_clock.c)
  target_link_libraries(test_os_clock PRIVATE vecu_options freertos unity)
  add_test(NAME test_os_clock COMMAND test_os_clock)
endif()

foreach(name test_constants test_call_task test_os test_os_limit test_ecum_output test_ecum_tick test_ecum_late test_bswm test_crypto test_csm test_ecum_standard test_smart_unlock test_smart_unlock_20ms test_smart_unlock_speed test_lock_check test_lock_check_20ms test_lock_change test_lock_change_20ms test_speed_sender test_key_receiver test_nvm test_nvm_key test_nvm_reply test_nvm_worker test_nvm_message test_secpdu test_held test_held_tick test_held_tick_66ms
        test_held_update test_held_sender test_held_arrived
        test_challenge test_challenge_sender test_keym test_keym_init test_message_limit test_rte test_rte_skip test_rte_output test_rte_a test_parse test_parse_rust)
  target_link_libraries(${name} PRIVATE vecu_options unity)
  add_test(NAME ${name} COMMAND ${name})
endforeach()
