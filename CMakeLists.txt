cmake_minimum_required(VERSION 3.28)
project(vecu_lab C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# メモリーの誤りと未定義の動作を、動かしたときに見つける検査（ASan・UBSan）
option(VECU_SANITIZE "ASan and UBSan" ON)

add_library(vecu_options INTERFACE)
target_compile_options(vecu_options INTERFACE
  -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Wshadow -Wstrict-prototypes
  -Wmissing-prototypes -Wcast-align -Wformat=2 -Wundef -fstack-protector-strong)
target_compile_definitions(vecu_options INTERFACE _GNU_SOURCE)
if(VECU_SANITIZE)
  target_compile_options(vecu_options INTERFACE -fsanitize=address,undefined -fno-sanitize-recover=all -g)
  target_link_options(vecu_options INTERFACE -fsanitize=address,undefined)
endif()

# ---- 生成：設定・スキーマ・テンプレートのどれかが変わったら、必ず作り直す ----
set(GENERATED ${CMAKE_BINARY_DIR}/generated)
file(GLOB_RECURSE GENERATOR_INPUTS CONFIGURE_DEPENDS
  ${CMAKE_SOURCE_DIR}/config/*.yaml ${CMAKE_SOURCE_DIR}/config/*.json
  ${CMAKE_SOURCE_DIR}/tools/vecugen/*.py ${CMAKE_SOURCE_DIR}/tools/vecugen/*.j2)
set(GENERATED_FILES)
foreach(ecu ecu_a ecu_b)
  list(APPEND GENERATED_FILES ${GENERATED}/${ecu}/Rte.h ${GENERATED}/${ecu}/Rte.c ${GENERATED}/${ecu}/Bsw_Cfg.c)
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
add_library(crypto STATIC bsw/crypto/Crypto.c)
target_include_directories(crypto PUBLIC bsw/include)
target_link_libraries(crypto PRIVATE vecu_options wolfssl)

# ---- ECU ----
foreach(ecu ecu_a ecu_b)
  file(GLOB SWC_SOURCES CONFIGURE_DEPENDS ${ecu}/swc/*.c)
  add_executable(${ecu}
    ${ecu}/main.c ${SWC_SOURCES} ${GENERATED}/${ecu}/Rte.c ${GENERATED}/${ecu}/Bsw_Cfg.c
    bsw/secpdu/SecPdu.c bsw/csm/Csm.c bsw/os/Os.c
    bsw/platform/CanIf.c bsw/platform/EcuM.c bsw/platform/NvM.c)
  add_dependencies(${ecu} generate)
  target_include_directories(${ecu} PRIVATE ${GENERATED}/${ecu} bsw/include)
  target_link_libraries(${ecu} PRIVATE vecu_options crypto)
endforeach()

# ---- 単体テスト（Unity） ----
enable_testing()
add_library(unity STATIC /opt/unity/unity.c)
target_include_directories(unity PUBLIC /opt/unity)

add_executable(test_smart_unlock tests/unit/test_smart_unlock.c)
add_dependencies(test_smart_unlock generate)
target_include_directories(test_smart_unlock PRIVATE ${GENERATED}/ecu_b bsw/include ecu_b/swc)

add_executable(test_secpdu tests/unit/test_secpdu.c bsw/secpdu/SecPdu.c bsw/csm/Csm.c)
target_include_directories(test_secpdu PRIVATE bsw/include)
target_link_libraries(test_secpdu PRIVATE crypto)

foreach(name test_smart_unlock test_secpdu)
  target_link_libraries(${name} PRIVATE vecu_options unity)
  add_test(NAME ${name} COMMAND ${name})
endforeach()
