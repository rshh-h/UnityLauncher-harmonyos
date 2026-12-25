# Build only the Android compatibility components. Leave the Linux SDL host and
# the original submodules untouched, with all patched sources in the build tree.
enable_language(ASM)
get_filename_component(ROOT "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
set(R "${ROOT}/upstream/portmaster-unity/runtime")
set(H "${R}/thirdparty/libhybris/hybris")
set(T "${CMAKE_CURRENT_BINARY_DIR}/portmaster")
set(patch "${CMAKE_CURRENT_LIST_DIR}/portmaster-ohos.patch")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${patch}")
foreach(f loader/so_loader.c loader/hybris_compat.c jni/fakejni.c jni/unityplayer.c
          jni/up_android.c host/framerate.c
          mono64/il2cpp_mono.c android/egl_glue.c android/native_window.c android/opensles.c media/um_codec.c
          thirdparty/libhybris/hybris/common/hooks.c)
    configure_file("${R}/${f}" "${T}/${f}" COPYONLY)
endforeach()
execute_process(COMMAND patch -s -p1 -i "${patch}" WORKING_DIRECTORY "${T}"
                RESULT_VARIABLE patch_error)
if(patch_error)
    message(FATAL_ERROR "PortMaster OHOS patch did not apply. Check both pinned submodules.")
endif()

set_source_files_properties("${T}/mono64/il2cpp_mono.c" PROPERTIES
    COMPILE_DEFINITIONS il2cpp_add_internal_call=ua_add_internal_call)
add_library(il2cpp SHARED "${T}/mono64/il2cpp_mono.c" "${CMAKE_CURRENT_LIST_DIR}/desktop.c"
    "${CMAKE_CURRENT_LIST_DIR}/screen.c")
target_include_directories(il2cpp PRIVATE "${R}/mono64" "${CMAKE_CURRENT_LIST_DIR}")
set_target_properties(il2cpp PROPERTIES C_VISIBILITY_PRESET hidden)
target_link_libraries(il2cpp PRIVATE dl pthread libnative_display_manager.so)

set(STEAM_HEADERS "${ROOT}/.local/steam")
if(NOT EXISTS "${STEAM_HEADERS}/channel.h")
    message(FATAL_ERROR "Prepare the paired Steam headers first (see native/steam/README.md)")
endif()
add_library(player SHARED
    ${ROOT}/native/steam/client.cpp
    ${CMAKE_CURRENT_LIST_DIR}/game_ipc.c ${CMAKE_CURRENT_LIST_DIR}/game_host.c
    ${CMAKE_CURRENT_LIST_DIR}/refresh.c ${CMAKE_CURRENT_LIST_DIR}/performance.c
    ${R}/host/mono64.c ${T}/host/framerate.c ${R}/host/plugstubs.c
    ${CMAKE_CURRENT_LIST_DIR}/player_session.c ${CMAKE_CURRENT_LIST_DIR}/performance_probes.c
    ${R}/host/steamstub.c
    ${CMAKE_CURRENT_LIST_DIR}/guest_tls.c
    ${CMAKE_CURRENT_LIST_DIR}/guest_tls.S
    ${T}/loader/so_loader.c ${T}/loader/hybris_compat.c
    ${R}/loader/relayout.c ${R}/loader/eglproc.c ${R}/loader/fastclock.c ${R}/loader/bionic_setjmp.S
    ${T}/jni/fakejni.c ${T}/jni/unityplayer.c
    ${T}/jni/up_android.c ${R}/jni/up_input.c ${R}/jni/up_softinput.c ${R}/jni/up_media.c
    ${R}/jni/up_fmod.c ${R}/jni/up_http.c ${R}/jni/up_legacy.c ${R}/jni/up_services.c
    ${R}/jni/up_tls.c ${R}/jni/up_unity6.c
    ${R}/android/shim_tables.c ${T}/android/opensles.c
    ${R}/android/log_shim.c ${T}/android/native_window.c
    ${R}/android/asset_manager.c ${R}/android/looper_input_sensor.c ${R}/android/choreographer.c
    ${R}/android/ndk_newer.c ${R}/android/media_ndk.c ${T}/android/egl_glue.c
    ${R}/media/um_vpx.c ${R}/media/um_audio.c ${R}/media/um_format.c ${T}/media/um_codec.c
    ${R}/media/um_extractor.c ${R}/media/um_webm.c ${R}/media/um_mp4.c ${R}/media/um_stubs.c
    ${R}/media/um_surface.c ${CMAKE_CURRENT_LIST_DIR}/media.c
    ${CMAKE_CURRENT_LIST_DIR}/texture.c
    ${H}/common/sysconf.c ${H}/common/hooks_shm.c ${H}/common/logging.c
    ${H}/common/legacy_properties/properties.c ${H}/common/legacy_properties/cache.c
    ${H}/common/legacy_properties/runtime_cache.c ${H}/properties/hybris_properties.c
    ${H}/common/dso_handle_counters.cpp)
target_compile_features(player PRIVATE cxx_std_17)
set_source_files_properties("${ROOT}/native/steam/client.cpp" PROPERTIES
    INCLUDE_DIRECTORIES "${STEAM_HEADERS};${STEAM_HEADERS}/generated;${STEAM_HEADERS}/win-layout")
target_include_directories(player PRIVATE "${CMAKE_CURRENT_LIST_DIR}" ${R}/loader/hybris ${R}/media
    ${H}/include ${H}/common ${R}/jni/include ${R}/jni ${R}/loader ${R}/android ${R}/host ${R}/mono64)
set_source_files_properties("${CMAKE_CURRENT_LIST_DIR}/performance_probes.c" PROPERTIES
    INCLUDE_DIRECTORIES "${ROOT}/.local/mono-build")
target_link_options(player PRIVATE -Wl,--wrap=AAssetManager_open,--wrap=AAsset_read,--wrap=AAsset_getBuffer)
target_compile_definitions(player PRIVATE UM_HAVE_MP4=1 _GNU_SOURCE _LARGEFILE64_SOURCE)
target_compile_options(player PRIVATE -fvisibility=hidden -O2)
target_link_libraries(player PRIVATE libhilog_ndk.z.so libnative_window.so libipc_capi.so libohaudio.so dl m EGL GLESv3 z)
target_link_libraries(player PRIVATE converter libqos.so libnative_vsync.so libnative_display_manager.so libnative_media_core.so libnative_media_vdec.so
                                    libnative_media_acodec.so libnative_media_codecbase.so)
target_sources(launcher PRIVATE game_window.cpp)
target_include_directories(launcher PRIVATE "${CMAKE_CURRENT_LIST_DIR}")
target_link_libraries(launcher PRIVATE libnative_window.so libchild_process.so libipc_capi.so libhilog_ndk.z.so)
