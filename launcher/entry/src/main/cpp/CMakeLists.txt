cmake_minimum_required(VERSION 3.16)
project(launcher LANGUAGES C CXX)

if(DEFINED PACKAGE_FIND_FILE)
    include(${PACKAGE_FIND_FILE})
endif()

get_filename_component(UNITY_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../../../.." ABSOLUTE)
# The loader resolves sibling libraries from the signed HAP. Do not embed
# the developer's temporary build tree in RUNPATH, source names or debug info.
set(CMAKE_SKIP_RPATH TRUE)
add_compile_options("-ffile-prefix-map=${UNITY_ROOT}=." "-fdebug-compilation-dir=.")
add_subdirectory("${UNITY_ROOT}/native/host" unity_runtime)

# Standalone launcher's optional offline provider. Never linked into the SDK.
set(UP "${UNITY_ROOT}/upstream/portmaster-unity/runtime")
add_library(unity_host_plugin SHARED offline.c "${UP}/host/steamstub.c" "${UP}/host/plugstubs.c")
target_include_directories(unity_host_plugin PRIVATE "${UP}/host" "${UP}/loader" "${UNITY_ROOT}/native/host")
target_compile_options(unity_host_plugin PRIVATE -fvisibility=hidden)
