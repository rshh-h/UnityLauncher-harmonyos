cmake_minimum_required(VERSION 3.16)
project(launcher LANGUAGES CXX)

if(DEFINED PACKAGE_FIND_FILE)
    include(${PACKAGE_FIND_FILE})
endif()

add_library(launcher SHARED napi_init.cpp)
target_compile_features(launcher PRIVATE cxx_std_17)
target_link_libraries(launcher PRIVATE libace_napi.z.so)
