# YRemote. Development build:
#   cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug -DYREMOTE_ASAN=ON && cmake --build build -j8
# The engine is libyremote (third_party/libyremote); CUI, ykit, libnpf and ybase are submodules in third_party/; libuv,
# yyjson and Monocypher are vendored there, the same bytes as ycode's (CLAUDE.md "语言与依赖"):
#   git submodule update --init
cmake_minimum_required(VERSION 3.20)
# the oldest macOS it runs on (Info.plist.in's LSMinimumSystemVersion; libghostty-vt is built for it): unset, it is the
# building Mac's own, and the program does not start on an older one. tools/package.sh checks what came out
if(NOT CMAKE_OSX_DEPLOYMENT_TARGET)   # (read on macOS only; before project())
    set(CMAKE_OSX_DEPLOYMENT_TARGET 13.0 CACHE STRING "The oldest macOS" FORCE)
endif()
if(APPLE)
    project(yremote C OBJC)
else()
    project(yremote C)
endif()

foreach(f libyremote/CMakeLists.txt cui/CMakeLists.txt ykit/CMakeLists.txt libnpf/CMakeLists.txt libuv/CMakeLists.txt
          yyjson/src/yyjson.c monocypher/monocypher.c)
    if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/${f}")   # (a checkout without them, or a tarball short of one)
        message(FATAL_ERROR "third_party/${f} is missing: git submodule update --init")
    endif()
endforeach()
set(TP ${CMAKE_CURRENT_SOURCE_DIR}/third_party)
option(YREMOTE_ASAN "Debug build with AddressSanitizer and UBSan" OFF)
option(YREMOTE_FUZZ "Build the fuzz targets (libyremote's tests/fuzz)" OFF)
option(YREMOTE_UI "Build the app (needs CUI)" ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# ---- the engine: libyremote (a submodule, yaibest/libyremote; its CLAUDE.md) and the libraries it shares with us ----
include(${TP}/libyremote/cmake/deps.cmake)
yremote_sanitizers()
yremote_add_deps(${TP} ${YREMOTE_UI})   # (yyjson, libuv, ybase, Monocypher, libnpf; CUI and YKit for the app)
set(YREMOTE_LIB_UI ${YREMOTE_UI} CACHE BOOL "" FORCE)
set(YREMOTE_LIB_TESTS ON CACHE BOOL "" FORCE)   # (yremote_unit: tests/run.sh, tools/win-build.sh)
add_subdirectory(${TP}/libyremote libyremote)

# the program's identity for the libraries (YB_APP, yr_ident): the app's and the lab's
add_library(yremote_ident STATIC src/app/ident.c)
set_target_properties(yremote_ident PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON)
target_include_directories(yremote_ident PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(yremote_ident PUBLIC yr_base)

function(yr_program name)
    set_target_properties(${name} PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON)
    target_include_directories(${name} PRIVATE ${PROJECT_SOURCE_DIR}/src)
    if(MSVC)
        target_compile_options(${name} PRIVATE /W4)
    else()
        target_compile_options(${name} PRIVATE -Wall -Wextra -Wshadow -Wno-unused-parameter)
    endif()
endfunction()

if(YREMOTE_UI AND (APPLE OR WIN32))
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS packaging/macos/Info.plist.in)   # (the version: tools/version.sh)
    file(STRINGS ${PROJECT_SOURCE_DIR}/packaging/macos/Info.plist.in yr_ver_line REGEX "CFBundleShortVersionString")
    string(REGEX REPLACE ".*<string>([^<]+)<.*" "\\1" YR_VER_TEXT "${yr_ver_line}")
    # the icon (tools/gen-icons.py): the bundle's Resources on macOS; on Windows the resource script's icon and version
    if(APPLE)
        set(YR_APP_RES ${PROJECT_SOURCE_DIR}/packaging/macos/YRemote.icns)
        set_source_files_properties(${YR_APP_RES} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    elseif(WIN32)
        string(REGEX REPLACE ".*<string>([0-9]+)\\.([0-9]+)\\.([0-9]+).*" "\\1,\\2,\\3" YR_VER_COMMAS "${yr_ver_line}")
        configure_file(${PROJECT_SOURCE_DIR}/packaging/windows/yremote.rc.in ${CMAKE_CURRENT_BINARY_DIR}/yremote.rc @ONLY)
        set(YR_APP_RES ${CMAKE_CURRENT_BINARY_DIR}/yremote.rc)
    endif()
    add_executable(yremote MACOSX_BUNDLE src/app/main.c src/app/window.c src/app/record_page.c src/app/wake_page.c src/app/demo.c src/app/take.c src/app/secrets.c src/app/tray.c src/app/tray_icon.c src/app/strings.c src/app/tr_table.c
        ${YR_APP_RES})
    yr_program(yremote)
    target_compile_definitions(yremote PRIVATE YREMOTE_VERSION="${YR_VER_TEXT}")   # (--version)
    target_link_libraries(yremote PRIVATE yremote_ident yremote_core yremote_ui cui ykit)
    if(APPLE)   # (secrets.c: the Keychain)
        target_link_libraries(yremote PRIVATE "-framework Security" "-framework CoreFoundation")
    elseif(WIN32)   # (secrets.c: the Credential Manager)
        target_link_libraries(yremote PRIVATE advapi32)
    endif()
    set_target_properties(yremote PROPERTIES OUTPUT_NAME YRemote MACOSX_BUNDLE_GUI_IDENTIFIER best.yai.yremote
        MACOSX_BUNDLE_BUNDLE_NAME YRemote MACOSX_BUNDLE_INFO_PLIST ${PROJECT_SOURCE_DIR}/packaging/macos/Info.plist.in)
    if(WIN32)   # a windowed program (no console window when it opens); main() kept; the commands attach to their console
        set_target_properties(yremote PROPERTIES WIN32_EXECUTABLE ON)
        if(MSVC)
            target_link_options(yremote PRIVATE /ENTRY:mainCRTStartup)
        else()
            target_link_options(yremote PRIVATE -mwindows)
        endif()
    endif()
endif()

# the app's own (tests/run.sh): the keys kept by the system
add_executable(yremote_app_unit tests/secrets_test.c src/app/secrets.c)
yr_program(yremote_app_unit)
target_link_libraries(yremote_app_unit PRIVATE yremote_ident yr_proto yr_os)
if(APPLE)
    target_link_libraries(yremote_app_unit PRIVATE "-framework Security" "-framework CoreFoundation")
endif()

add_executable(yremote-lab tools/lab/lab.c tools/lab/account.c tools/lab/grants.c tools/lab/tasks.c tools/lab/terms.c tools/lab/privacy.c tools/lab/keep.c tools/lab/synth.c tools/lab/play.c tools/lab/pages.c tools/lab/netem.c tools/lab/bench.c tools/lab/measure.c tools/lab/capcheck.c tools/lab/keycheck.c)
if(APPLE)
    target_sources(yremote-lab PRIVATE tools/lab/keycheck.m)
    set_source_files_properties(tools/lab/keycheck.m PROPERTIES COMPILE_FLAGS "-fobjc-arc")
endif()
yr_program(yremote-lab)
target_include_directories(yremote-lab PRIVATE tools/lab)
target_link_libraries(yremote-lab PRIVATE yremote_ident yremote_core)
if(WIN32)
    target_link_libraries(yremote-lab PRIVATE dwmapi)   # (capcheck: DwmFlush)
endif()

# ---- tests: libyremote's (yremote_unit, its fuzz targets) and the lab's checks (tests/run.sh) ----
