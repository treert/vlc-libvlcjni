cmake_minimum_required(VERSION 3.21) # proper support with the NDK

project(libvlcjni)

set(CMAKE_C_STANDARD 11)
# we don't have any C++ file
# set(CMAKE_CXX_STANDARD 11)

set(VLC_SRC_DIR         ${CMAKE_CURRENT_SOURCE_DIR}/../vlc CACHE PATH "VLC source directory")
set(VLC_BUILD_DIR       ${VLC_SRC_DIR}/build-android-${CMAKE_LIBRARY_ARCHITECTURE} CACHE PATH "built VLC directory")
set(VLC_CONTRIB         ${VLC_SRC_DIR}/contrib/${CMAKE_LIBRARY_ARCHITECTURE} CACHE PATH "built VLC contribs directory")
set(REDEFINED_VLC_MODULES_DIR ${VLC_BUILD_DIR}/install/lib/vlc/plugins CACHE PATH "built VLC modules directory")

# VLC's buildsystem resulting binaries
add_library(vlc_compat STATIC IMPORTED)
set_target_properties(vlc_compat
                      PROPERTIES IMPORTED_LOCATION
                      ${VLC_BUILD_DIR}/compat/.libs/libcompat.a)

add_library(vlc_core STATIC IMPORTED)
set_target_properties(vlc_core
                      PROPERTIES IMPORTED_LOCATION
                      ${VLC_BUILD_DIR}/src/.libs/libvlccore.a)


add_library(vlc_libvlc STATIC IMPORTED)
set_target_properties(vlc_libvlc
                      PROPERTIES IMPORTED_LOCATION
                      ${VLC_BUILD_DIR}/lib/.libs/libvlc.a)

find_library(LOG_LIB log)
find_library(MATH_LIB m)
find_library(ZLIB_LIB z)
find_library(EGL_LIB EGL)
find_library(GLESv2_LIB GLESv2)
set(CMAKE_SHARED_LINKER_FLAGS "${CMAKE_SHARED_LINKER_FLAGS} -Wl,-Bsymbolic")

set(VLC_MODULE_BLACKLIST
    "addons.*"
    "stats"
    "access_(bd|shm|imem)"
    "oldrc"
    "real"
    "hotkeys"
    "gestures"
    "sap"
    "dynamicoverlay"
    "rss"
    "ball"
    "audiobargraph_[av]"
    "clone"
    "mosaic"
    "osdmenu"
    "puzzle"
    "mediadirs"
    "t140"
    "ripple"
    "motion"
    "sharpen"
    "grain"
    "posterize"
    "mirror"
    "wall"
    "scene"
    "blendbench"
    "psychedelic"
    "alphamask"
    "netsync"
    "audioscrobbler"
    "motiondetect"
    "motionblur"
    "export"
    "podcast"
    "bluescreen"
    "erase"
    "stream_filter_record"
    "speex_resampler"
    "remoteosd"
    "magnify"
    "gradient"
    "dtstofloat32"
    "logger"
    "visual"
    "fb"
    "aout_file"
    "yuv"
)
list(JOIN VLC_MODULE_BLACKLIST "|" blacklist_regexp)

file(GLOB VLC_MODULES "${REDEFINED_VLC_MODULES_DIR}/lib*plugin.a")
list(FILTER VLC_MODULES EXCLUDE REGEX "lib(${blacklist_regexp})_plugin.a")

file(GLOB VLC_CONTRIB_PACKAGES RELATIVE "${VLC_CONTRIB}/lib/pkgconfig/" "${VLC_CONTRIB}/lib/pkgconfig/*.pc")
list(TRANSFORM VLC_CONTRIB_PACKAGES REPLACE ".pc" "")
# gcrypt has a hard dependency on gpg-error in static mode, which doesn't have a .pc file
# gcrypt and gpg-error are found in the list of needed libraries anyway
list(REMOVE_ITEM VLC_CONTRIB_PACKAGES "libgcrypt")
list(JOIN VLC_CONTRIB_PACKAGES " " VLC_CONTRIB_PACKAGES_LIST)

find_package(PkgConfig)
set(ENV{PKG_CONFIG_PATH} ${VLC_CONTRIB}/lib/pkgconfig)
set(PKG_CONFIG_ARGN "--static")
pkg_check_modules(VLC_CONTRIBS QUIET ${VLC_CONTRIB_PACKAGES_LIST})
if(NOT VLC_CONTRIBS_FOUND)
    message(FATAL_ERROR "Failed to get VLC contrib libraries")
endif()
list(JOIN VLC_CONTRIBS_LIBRARIES " -l" VLC_CONTRIB_LDLIBS)

list(APPEND VLC_CONTRIB_LDLIBS "-ljpeg" "-la52")

# TODO: generate libvlcjni-modules.c/libvlcjni-symbols.c via CMake

add_library(vlc SHARED
            ${VLC_BUILD_DIR}/ndk/libvlcjni-modules.c
            ${VLC_BUILD_DIR}/ndk/libvlcjni-symbols.c)
target_link_libraries(vlc
                      ${VLC_MODULES}
                      vlc_libvlc vlc_core vlc_compat
                      ${VLC_CONTRIB_LDLIBS}
                      ${LOG_LIB} ${MATH_LIB} ${ZLIB_LIB} ${EGL_LIB} ${GLESv2_LIB}
                      )
set_target_properties(vlc PROPERTIES LINKER_LANGUAGE CXX)
target_link_options(vlc PRIVATE "-Wl,-z,max-page-size=16384")
target_link_directories(vlc PUBLIC ${VLC_CONTRIB}/lib)
set_target_properties(vlc PROPERTIES
                      LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/jni/cmake/${ANDROID_NDK_ABI_NAME}")

if(ANDROID_STL STREQUAL c++_shared)
    # Copy the C++ runtime
    add_custom_command(TARGET vlc PRE_BUILD
                    COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    ${ANDROID_TOOLCHAIN_ROOT}/sysroot/usr/lib/${CMAKE_LIBRARY_ARCHITECTURE}/libc++_shared.so
                    ${CMAKE_CURRENT_SOURCE_DIR}/jni/cmake/${ANDROID_NDK_ABI_NAME})
endif()

