# YRemote. Development build:
#   cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug -DYREMOTE_ASAN=ON && cmake --build build -j8
# CUI, libnpf, libuv and yyjson come from a ycode checkout (CLAUDE.md "语言与依赖"): YREMOTE_YCODE_DIR, default ../ycode.
cmake_minimum_required(VERSION 3.20)
if(APPLE)
    project(yremote C OBJC)
else()
    project(yremote C)
endif()

set(YREMOTE_YCODE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../ycode" CACHE PATH "a ycode checkout: its third_party/ is used here")
get_filename_component(YCODE "${YREMOTE_YCODE_DIR}" ABSOLUTE)
if(NOT EXISTS "${YCODE}/third_party/libnpf/CMakeLists.txt")
    message(FATAL_ERROR "no ycode checkout at ${YCODE} (set YREMOTE_YCODE_DIR)")
endif()
option(YREMOTE_ASAN "Debug build with AddressSanitizer and UBSan" OFF)
option(YREMOTE_FUZZ "Build the fuzz targets (tests/fuzz)" OFF)
option(YREMOTE_UI "Build the app (needs CUI)" ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(YREMOTE_FUZZ AND NOT MSVC)
    # everything instrumented for coverage (not only the targets' own files), with ASan and UBSan
    include(CheckCSourceCompiles)
    set(CMAKE_REQUIRED_FLAGS -fsanitize=fuzzer)
    check_c_source_compiles("#include <stddef.h>
#include <stdint.h>
int LLVMFuzzerTestOneInput(const uint8_t *d, size_t n) { (void)d; (void)n; return 0; }" YR_FUZZER_FLAGS)
    unset(CMAKE_REQUIRED_FLAGS)
    if(YR_FUZZER_FLAGS)
        add_compile_options(-fsanitize=fuzzer-no-link)
    endif()
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=undefined)
    add_link_options(-fsanitize=address,undefined)
endif()
if(YREMOTE_ASAN AND NOT MSVC)
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
endif()

# ---- third party (from ycode) ----
add_library(yr_yyjson STATIC ${YCODE}/third_party/yyjson/src/yyjson.c)
target_include_directories(yr_yyjson PUBLIC ${YCODE}/third_party/yyjson/src)

set(LIBUV_BUILD_SHARED OFF CACHE BOOL "" FORCE)
set(LIBUV_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(LIBUV_BUILD_BENCH OFF CACHE BOOL "" FORCE)
add_subdirectory(${YCODE}/third_party/libuv libuv EXCLUDE_FROM_ALL)

add_library(monocypher STATIC ${YCODE}/third_party/monocypher/monocypher.c ${YCODE}/third_party/monocypher/monocypher-ed25519.c)
target_include_directories(monocypher PUBLIC ${YCODE}/third_party/monocypher)
set(NPF_BUILD_LIB OFF CACHE BOOL "" FORCE)
set(NPF_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(NPF_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
add_subdirectory(${YCODE}/third_party/libnpf libnpf EXCLUDE_FROM_ALL)

if(YREMOTE_UI)
    set(CUI_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(CUI_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    if(APPLE)
        set(CUI_METAL ON CACHE BOOL "" FORCE)
    endif()
    add_subdirectory(${YCODE}/third_party/cui cui EXCLUDE_FROM_ALL)
endif()

foreach(lib monocypher yr_yyjson)
    if(MSVC)
        target_compile_options(${lib} PRIVATE /w)
    else()
        target_compile_options(${lib} PRIVATE -w)
    endif()
endforeach()

# ---- our layers (CLAUDE.md "目录与分层"; tools/check-deps.sh) ----
function(yr_layer name)
    set_target_properties(${name} PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON)
    target_include_directories(${name} PUBLIC ${PROJECT_SOURCE_DIR}/src)
    if(MSVC)
        target_compile_options(${name} PRIVATE /W4)
    else()
        target_compile_options(${name} PRIVATE -Wall -Wextra -Wshadow -Wno-unused-parameter)
    endif()
endfunction()

set(YR_BASE src/base/util.c src/base/ring.c)
set(YR_PROTO src/proto/msg.c src/proto/frame.c src/proto/input.c src/proto/caps.c src/proto/policy.c)

add_library(yr_base STATIC ${YR_BASE})
yr_layer(yr_base)
add_library(yr_proto STATIC ${YR_PROTO})
yr_layer(yr_proto)
target_link_libraries(yr_proto PUBLIC yr_base yr_yyjson)
if(NOT MSVC)
    target_link_libraries(yr_proto PUBLIC m)
endif()

# ---- tests ----
add_executable(yremote_unit tests/unit/main.c tests/unit/test_base.c tests/unit/test_proto.c tests/unit/test_policy.c)
yr_layer(yremote_unit)
target_include_directories(yremote_unit PRIVATE tests/unit)
target_link_libraries(yremote_unit PRIVATE yr_proto)

if(YREMOTE_FUZZ)
    add_subdirectory(tests/fuzz)
endif()
