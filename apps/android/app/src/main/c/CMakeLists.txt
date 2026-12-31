# libyremote_jni.so: yremote-kit's bridge and painter, the book beside them, over the engine tools/build-phone.sh android made
# (ENGINE: its build-phone/out/android).
cmake_minimum_required(VERSION 3.22)
project(yremote_jni C)
include(${CMAKE_CURRENT_SOURCE_DIR}/../../../../../../third_party/yremote-kit/android/jni.cmake)
add_library(yremote_jni SHARED book_jni.c)
yremote_kit_jni(yremote_jni ENGINE ${ENGINE} ONLOAD)
