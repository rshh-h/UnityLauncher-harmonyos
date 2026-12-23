cmake_minimum_required(VERSION 3.16)
project(launcher LANGUAGES C CXX)

if(DEFINED PACKAGE_FIND_FILE)
    include(${PACKAGE_FIND_FILE})
endif()

add_library(launcher SHARED napi_init.cpp)
target_compile_features(launcher PRIVATE cxx_std_17)
set(CORE "${CMAKE_CURRENT_LIST_DIR}/../../../../../.local/target/aarch64-unknown-linux-ohos/release/libunity_harmony.a")
if(NOT EXISTS "${CORE}")
    message(FATAL_ERROR "Run tools/build-core.sh --locked before building the HarmonyOS app")
endif()
target_link_libraries(launcher PRIVATE converter libace_napi.z.so z)

set(BRIDGE "${CMAKE_CURRENT_LIST_DIR}/../../../../../upstream/portmaster-unity/runtime/mono64")
set_source_files_properties("${BRIDGE}/il2cpp_mono.c" PROPERTIES
    COMPILE_DEFINITIONS il2cpp_add_internal_call=ua_add_internal_call)
add_library(il2cpp SHARED "${BRIDGE}/il2cpp_mono.c"
    "${CMAKE_CURRENT_LIST_DIR}/../../../../../native/player/desktop.c")
set_target_properties(il2cpp PROPERTIES C_VISIBILITY_PRESET hidden)
target_link_libraries(il2cpp PRIVATE dl pthread libnative_display_manager.so)

add_library(session SHARED mono_session.cpp unity_bridge.cpp)
target_compile_features(session PRIVATE cxx_std_17)
target_include_directories(session PRIVATE "${BRIDGE}")
target_include_directories(session SYSTEM PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../../../../../.local/mono-build")
target_link_libraries(session PRIVATE libhilog_ndk.z.so)

include("${CMAKE_CURRENT_LIST_DIR}/../../../../../native/player/player.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/../../../../../native/converter/converter.cmake")
