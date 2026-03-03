cmake_minimum_required(VERSION 3.21) # proper support with the NDK

project(libvlcjni)

set(CMAKE_C_STANDARD 17)
# we don't have any C++ file
# set(CMAKE_CXX_STANDARD 17)

# TODO find the VLC package as a regular package
set(_VLC_DIR_INSTALLED ${CMAKE_CURRENT_SOURCE_DIR}/../vlc/build-android-${CMAKE_LIBRARY_ARCHITECTURE}/install)
set(_VLC_DIR_SOURCE    ${CMAKE_CURRENT_SOURCE_DIR}/../vlc)
if(EXISTS "${_VLC_DIR_INSTALLED}/include/vlc/libvlc_version.h")
        set(_DEFAULT_VLC_INSTALL_DIR ${_VLC_DIR_INSTALLED})
elseif(EXISTS "${_VLC_DIR_SOURCE}/include/vlc/libvlc_version.h")
        set(_DEFAULT_VLC_INSTALL_DIR ${_VLC_DIR_SOURCE})
else()
        message(FATAL_ERROR "no VLC includes found in ${_VLC_DIR_INSTALLED} or ${_VLC_DIR_SOURCE}")
endif()
set(VLC_INSTALL_DIR  ${_DEFAULT_VLC_INSTALL_DIR} CACHE PATH "VLC source directory")

# VLC's buildsystem resulting binaries
add_library(vlc STATIC IMPORTED)
set_target_properties(vlc
        PROPERTIES IMPORTED_LOCATION
        ${CMAKE_CURRENT_SOURCE_DIR}/jni/libs/${ANDROID_NDK_ABI_NAME}/libvlc.so)

find_library(LOG_LIB log)

# libvlcjni
add_library(vlcjni
        SHARED
        ${CMAKE_CURRENT_SOURCE_DIR}/jni/libvlcjni.c
        ${CMAKE_CURRENT_SOURCE_DIR}/jni/libvlcjni-mediaplayer.c
        ${CMAKE_CURRENT_SOURCE_DIR}/jni/libvlcjni-vlcobject.c
        ${CMAKE_CURRENT_SOURCE_DIR}/jni/libvlcjni-media.c
        ${CMAKE_CURRENT_SOURCE_DIR}/jni/libvlcjni-medialist.c
        ${CMAKE_CURRENT_SOURCE_DIR}/jni/libvlcjni-mediadiscoverer.c
        ${CMAKE_CURRENT_SOURCE_DIR}/jni/libvlcjni-rendererdiscoverer.c
        ${CMAKE_CURRENT_SOURCE_DIR}/jni/libvlcjni-dialog.c
        ${CMAKE_CURRENT_SOURCE_DIR}/jni/std_logger.c)

target_link_libraries(vlcjni vlc ${LOG_LIB})
target_include_directories(vlcjni PRIVATE ${VLC_INSTALL_DIR}/include)

if (${CMAKE_ANDROID_STL_TYPE} STREQUAL "c++_shared")
    # Copy the C++ runtime
    add_custom_command(TARGET vlcjni PRE_BUILD
                    COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    ${ANDROID_TOOLCHAIN_ROOT}/sysroot/usr/lib/${CMAKE_LIBRARY_ARCHITECTURE}/libc++_shared.so
                    "${CMAKE_LIBRARY_OUTPUT_DIRECTORY}/")
endif()
