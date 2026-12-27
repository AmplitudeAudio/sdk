# Copyright (c) 2025-present Sparky Studios. All rights reserved.
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.
#
# Inspired from AUI, licensed under MPL 2.0 - https://github.com/aui-framework/aui/blob/master/cmake/aui.build.cmake

# Platforms
if (WIN32)
    set(AM_PLATFORM_WIN 1 CACHE INTERNAL "Platform")
    list(REMOVE_ITEM AM_EXCLUDE_PLATFORMS win32)
else ()
    set(AM_PLATFORM_WIN 0 CACHE INTERNAL "Platform")
endif ()

if (CMAKE_SYSTEM_NAME STREQUAL Linux)
    set(AM_PLATFORM_LINUX 1 CACHE INTERNAL "Platform")
    list(REMOVE_ITEM AM_EXCLUDE_PLATFORMS linux)
else ()
    set(AM_PLATFORM_LINUX 0 CACHE INTERNAL "Platform")
endif ()

if (UNIX AND APPLE)
    set(AM_PLATFORM_APPLE 1 CACHE INTERNAL "Platform")
    list(REMOVE_ITEM AM_EXCLUDE_PLATFORMS apple)
else ()
    set(AM_PLATFORM_APPLE 0 CACHE INTERNAL "Platform")
endif ()

if (UNIX AND APPLE AND NOT IOS)
    set(AM_PLATFORM_MACOS 1 CACHE INTERNAL "Platform")
    list(REMOVE_ITEM AM_EXCLUDE_PLATFORMS macos)
else ()
    set(AM_PLATFORM_MACOS 0 CACHE INTERNAL "Platform")
endif ()

if (ANDROID)
    set(AM_PLATFORM_ANDROID 1 CACHE INTERNAL "Platform")
    list(REMOVE_ITEM AM_EXCLUDE_PLATFORMS android)
else ()
    set(AM_PLATFORM_ANDROID 0 CACHE INTERNAL "Platform")
endif ()

if (IOS)
    set(AM_PLATFORM_IOS 1 CACHE INTERNAL "Platform")
    list(REMOVE_ITEM AM_EXCLUDE_PLATFORMS ios)
else ()
    set(AM_PLATFORM_IOS 0 CACHE INTERNAL "Platform")
endif ()

if (CMAKE_SYSTEM_NAME STREQUAL "Emscripten")
    set(AM_PLATFORM_EMSCRIPTEN 1 CACHE INTERNAL "Platform")
    list(REMOVE_ITEM AM_EXCLUDE_PLATFORMS emscripten)
else ()
    set(AM_PLATFORM_EMSCRIPTEN 0 CACHE INTERNAL "Platform")
endif ()

if (UNIX AND NOT AM_PLATFORM_EMSCRIPTEN)
    set(AM_PLATFORM_UNIX 1 CACHE INTERNAL "Platform")
    list(REMOVE_ITEM AM_EXCLUDE_PLATFORMS unix)
else ()
    set(AM_PLATFORM_UNIX 0 CACHE INTERNAL "Platform")
endif ()

# Compilers
if (CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    set(AM_COMPILER_CLANG 1 CACHE INTERNAL "Compiler")
else ()
    set(AM_COMPILER_CLANG 0 CACHE INTERNAL "Compiler")
endif ()

if (CMAKE_CXX_COMPILER_ID MATCHES "GNU")
    set(AM_COMPILER_GCC 1 CACHE INTERNAL "Compiler")
else ()
    set(AM_COMPILER_GCC 0 CACHE INTERNAL "Compiler")
endif ()

if (MSVC)
    set(AM_COMPILER_MSVC 1 CACHE INTERNAL "Compiler")
else ()
    set(AM_COMPILER_MSVC 0 CACHE INTERNAL "Compiler")
endif ()

# Architectures
# Apple toolchains choose the architecture with CMAKE_OSX_ARCHITECTURES, whatever the processor of the host is.
set(_am_processor "${CMAKE_SYSTEM_PROCESSOR}")
list(LENGTH CMAKE_OSX_ARCHITECTURES _am_osx_arch_count)
if (AM_PLATFORM_APPLE AND _am_osx_arch_count EQUAL 1)
    set(_am_processor "${CMAKE_OSX_ARCHITECTURES}")
endif ()
string(TOLOWER "${_am_processor}" _am_processor)

set(_am_detected_arch "")
if (CMAKE_GENERATOR_PLATFORM MATCHES "(arm64)|(ARM64)" OR _am_processor MATCHES "(aarch64|arm64)")
    set(_am_detected_arch AM_ARCH_ARM_64)
elseif (_am_processor MATCHES "armv7")
    set(_am_detected_arch AM_ARCH_ARM_V7)
elseif (_am_processor MATCHES "(x86)|(amd64)|(i.86)")
    if (CMAKE_SIZEOF_VOID_P STREQUAL 8)
        set(_am_detected_arch AM_ARCH_X86_64)
    else ()
        set(_am_detected_arch AM_ARCH_X86)
    endif ()
endif ()

foreach (_var AM_ARCH_X86_64 AM_ARCH_X86 AM_ARCH_ARM_64 AM_ARCH_ARM_V7)
    if (_var STREQUAL _am_detected_arch)
        set(${_var} 1 CACHE INTERNAL "Arch")
    else ()
        set(${_var} 0 CACHE INTERNAL "Arch")
    endif ()
endforeach ()

if (AM_ARCH_ARM_V7 OR AM_ARCH_ARM_64)
    set(AM_ARCH_ARM 1 CACHE INTERNAL "Arch")
else ()
    set(AM_ARCH_ARM 0 CACHE INTERNAL "Arch")
endif ()

# SDK Platform Identifier
# Derives AM_SDK_PLATFORM from detected arch and platform, matching the
# "{arch}-{plat}" format used by xmake (e.g. "x86_64-linux", "arm64-macosx").

# Determine arch string (xmake arch names)
if (AM_PLATFORM_ANDROID)
    if (AM_ARCH_X86_64)
        set(_am_arch "x86_64")
    elseif (AM_ARCH_X86)
        set(_am_arch "x86")
    elseif (AM_ARCH_ARM_64)
        set(_am_arch "arm64-v8a")
    elseif (AM_ARCH_ARM_V7)
        set(_am_arch "armeabi-v7a")
    endif ()
elseif (AM_PLATFORM_WIN)
    if (AM_ARCH_X86_64)
        set(_am_arch "x64")
    elseif (AM_ARCH_X86)
        set(_am_arch "x86")
    elseif (AM_ARCH_ARM_64)
        set(_am_arch "arm64")
    endif ()
else ()
    if (AM_ARCH_X86_64)
        set(_am_arch "x86_64")
    elseif (AM_ARCH_X86)
        set(_am_arch "i386")
    elseif (AM_ARCH_ARM_64)
        set(_am_arch "arm64")
    elseif (AM_ARCH_ARM_V7)
        set(_am_arch "armv7")
    else ()
        set(_am_arch "${CMAKE_SYSTEM_PROCESSOR}")
    endif ()
endif ()

# Determine platform string (xmake plat names)
if (AM_PLATFORM_ANDROID)
    set(_am_plat "android")
elseif (AM_PLATFORM_IOS)
    set(_am_plat "iphoneos")
elseif (AM_PLATFORM_MACOS)
    set(_am_plat "macosx")
elseif (AM_PLATFORM_WIN)
    set(_am_plat "windows")
elseif (AM_PLATFORM_LINUX)
    set(_am_plat "linux")
elseif (AM_PLATFORM_EMSCRIPTEN)
    set(_am_plat "wasm")
else ()
    string(TOLOWER "${CMAKE_SYSTEM_NAME}" _am_plat)
endif ()

# Setting the cache entry removes the variable of the project with the same name in old CMake policies.
if (NOT AM_SDK_PLATFORM)
    set(AM_SDK_PLATFORM "${_am_arch}-${_am_plat}" CACHE STRING "The platform identifier for Amplitude Audio SDK libraries (e.g. x86_64-linux, arm64-macosx).")
endif ()

# Targets
# Every platforms supports static library.
set(AM_BUILDSYSTEM_SUPPORTS_STATIC 1 CACHE INTERNAL "Build System Supports Static")

if (NOT AM_PLATFORM_IOS)
    # iOS does not support shared library.
    set(AM_BUILDSYSTEM_SUPPORTS_SHARED 1 CACHE INTERNAL "Build System Supports Shared")
endif ()

set(AM_EXCLUDE_PLATFORMS ${AM_EXCLUDE_PLATFORMS} CACHE INTERNAL "")

# ------------------------------------------------------------------------------
# am_apply_detected_platform_defines(TARGET_NAME)
#
# Adds compile definitions for each detected platform variables.
#
# Arguments:
#
# * TARGET_NAME: The name of the project where to add compile definitions.
function(am_apply_detected_platform_defines TARGET_NAME)
    foreach (_var AM_PLATFORM_WIN
            AM_PLATFORM_LINUX
            AM_PLATFORM_APPLE
            AM_PLATFORM_MACOS
            AM_PLATFORM_IOS
            AM_PLATFORM_ANDROID
            AM_PLATFORM_UNIX
            AM_PLATFORM_EMSCRIPTEN

            AM_COMPILER_CLANG
            AM_COMPILER_GCC
            AM_COMPILER_MSVC

            AM_ARCH_X86
            AM_ARCH_X86_64
            AM_ARCH_ARM_64
            AM_ARCH_ARM_V7
            AM_ARCH_ARM

            AM_SDK_PLATFORM
    )
        target_compile_definitions(${TARGET_NAME} PUBLIC ${_var}=${${_var}})
    endforeach ()
endfunction()