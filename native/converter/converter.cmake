set(CVT "${CMAKE_CURRENT_LIST_DIR}")
get_filename_component(ROOT "${CVT}/../.." ABSOLUTE)
set(HLSL "${ROOT}/.local/HLSLcc-3ea1fcd6bd0ac445bc078de0bf32f0950188577b")
file(GLOB TRANSLATOR_SOURCES "${HLSL}/src/*.cpp")
add_library(converter SHARED ${CVT}/convert.cpp ${CVT}/hlsl.cpp ${TRANSLATOR_SOURCES}
    ${HLSL}/src/cbstring/bsafe.c ${HLSL}/src/cbstring/bstraux.c ${HLSL}/src/cbstring/bstrlib.c)
target_include_directories(converter PRIVATE ${HLSL} ${HLSL}/include ${HLSL}/src
    ${HLSL}/src/cbstring ${HLSL}/src/internal_includes ${ROOT}/upstream/portmaster-unity/tools/hlslcc)
target_compile_options(converter PRIVATE -fvisibility=hidden -O2)
target_compile_definitions(converter PRIVATE NDEBUG)
target_link_options(converter PRIVATE -Wl,-u,scan_library -Wl,-u,upload_color_blocks -Wl,--version-script=${CVT}/exports.map)
set_property(TARGET converter APPEND PROPERTY LINK_DEPENDS "${CVT}/exports.map")
target_link_libraries(converter PRIVATE "${CORE}" libhilog_ndk.z.so z)
