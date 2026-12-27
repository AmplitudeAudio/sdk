# Copyright (c) 2021-present Sparky Studios. All rights reserved.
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

# An empty value in the cache would hide the detected one.
if(NOT AM_SDK_PLATFORM)
    unset(AM_SDK_PLATFORM CACHE)
endif()

include("${CMAKE_CURRENT_LIST_DIR}/DetectPlatform.cmake")

if(NOT (AM_ARCH_X86 OR AM_ARCH_X86_64 OR AM_ARCH_ARM))
    message(FATAL_ERROR "Unable to detect the target architecture. Set CMAKE_SYSTEM_PROCESSOR, or CMAKE_OSX_ARCHITECTURES to a single architecture on Apple platforms.")
endif()

# Check for a known file in the SDK path to verify the path
function(is_valid_sdk sdk_path is_valid)
    set(${is_valid} FALSE PARENT_SCOPE)
    if(EXISTS ${sdk_path})
        set(sdk_file ${sdk_path}/include/SparkyStudios/Audio/Amplitude/Amplitude.h)
        if(EXISTS ${sdk_file})
            set(${is_valid} TRUE PARENT_SCOPE)
        endif()
    endif()
endfunction()

# Paths that will be checked, in order:
# - CMake cache variable
# - A Environment Variable
set(AMPLITUDE_SDK_PATHS
    "${AM_SDK_PATH}"
    "$ENV{AM_SDK_PATH}"
)

set(found_sdk FALSE)
foreach(candidate_path ${AMPLITUDE_SDK_PATHS})
    is_valid_sdk(${candidate_path} found_sdk)
    if(found_sdk)
        string(REPLACE "\\" "/" sdk_path ${candidate_path})
        # Update the Amplitude installation path variable internally
        set(AM_SDK_PATH "${sdk_path}" CACHE PATH "The path to Amplitude Audio SDK libraries.")
        break()
    endif()
endforeach()

if(NOT found_sdk)
    # If we don't find a path that appears to be a valid Amplitude install, we can bail here.
    message(SEND_ERROR "Unable to find a valid Amplitude Audio SDK installation. Please provide a valid path to the SDK through a AM_SDK_PATH CMake variable or environment variable.")
    return()
endif()

message(STATUS "Using Amplitude Audio SDK at ${AM_SDK_PATH}")
set(AmplitudeAudioSDK_FOUND TRUE)

# The public headers must see the same definitions as the library. All these configurations use the release one.
set(AMPLITUDE_COMPILE_DEFINITIONS "")
foreach(config RELEASE PROFILE MINSIZEREL RELWITHDEBINFO)
    list(APPEND AMPLITUDE_COMPILE_DEFINITIONS
        $<$<CONFIG:${config}>:AM_NO_ASSERTS>
        $<$<CONFIG:${config}>:AM_NO_MEMORY_STATS>
    )
endforeach()

foreach(definition
    AM_PLATFORM_WIN AM_PLATFORM_LINUX AM_PLATFORM_APPLE AM_PLATFORM_MACOS AM_PLATFORM_IOS AM_PLATFORM_ANDROID AM_PLATFORM_UNIX
    AM_PLATFORM_EMSCRIPTEN
    AM_COMPILER_CLANG AM_COMPILER_GCC AM_COMPILER_MSVC
    AM_ARCH_X86 AM_ARCH_X86_64 AM_ARCH_ARM_64 AM_ARCH_ARM_V7 AM_ARCH_ARM
)
    list(APPEND AMPLITUDE_COMPILE_DEFINITIONS "${definition}=${${definition}}")
endforeach()

# Use these to get the parent path and folder name before adding the external 3rd party target.
get_filename_component(AMPLITUDE_INSTALL_ROOT ${AM_SDK_PATH} DIRECTORY)
get_filename_component(AMPLITUDE_FOLDER ${AM_SDK_PATH} NAME)

if(WIN32)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        set(AMPLITUDE_STATIC_LIB_NAME "libAmplitude.a")
        set(AMPLITUDE_STATIC_LIB_NAME_DEBUG "libAmplitude_d.a")
        set(AMPLITUDE_SHARED_LIB_NAME "libAmplitude.dll")
        set(AMPLITUDE_SHARED_LIB_NAME_DEBUG "libAmplitude_d.dll")
    else()
        set(AMPLITUDE_STATIC_LIB_NAME "Amplitude.lib")
        set(AMPLITUDE_STATIC_LIB_NAME_DEBUG "Amplitude_d.lib")
        set(AMPLITUDE_SHARED_LIB_NAME "Amplitude.dll")
        set(AMPLITUDE_SHARED_LIB_NAME_DEBUG "Amplitude_d.dll")
    endif()
elseif(APPLE)
    set(AMPLITUDE_STATIC_LIB_NAME "libAmplitude.a")
    set(AMPLITUDE_STATIC_LIB_NAME_DEBUG "libAmplitude_d.a")
    set(AMPLITUDE_SHARED_LIB_NAME "libAmplitude.dylib")
    set(AMPLITUDE_SHARED_LIB_NAME_DEBUG "libAmplitude_d.dylib")
else()
    set(AMPLITUDE_STATIC_LIB_NAME "libAmplitude.a")
    set(AMPLITUDE_STATIC_LIB_NAME_DEBUG "libAmplitude_d.a")
    set(AMPLITUDE_SHARED_LIB_NAME "libAmplitude.so")
    set(AMPLITUDE_SHARED_LIB_NAME_DEBUG "libAmplitude_d.so")
endif()

add_library(SparkyStudios::Audio::Amplitude::SDK::Static STATIC IMPORTED GLOBAL)

set_property(
    TARGET SparkyStudios::Audio::Amplitude::SDK::Static
    APPEND PROPERTY IMPORTED_CONFIGURATIONS DEBUG RELEASE
)

set_property(
    TARGET SparkyStudios::Audio::Amplitude::SDK::Static
    APPEND PROPERTY INTERFACE_COMPILE_DEFINITIONS ${AMPLITUDE_COMPILE_DEFINITIONS} AM_BUILDSYSTEM_STATIC
)

set_target_properties(SparkyStudios::Audio::Amplitude::SDK::Static PROPERTIES
    IMPORTED_LOCATION_DEBUG "${AM_SDK_PATH}/lib/${AM_SDK_PLATFORM}/static/${AMPLITUDE_STATIC_LIB_NAME_DEBUG}"
    IMPORTED_LOCATION_RELEASE "${AM_SDK_PATH}/lib/${AM_SDK_PLATFORM}/static/${AMPLITUDE_STATIC_LIB_NAME}"
    INTERFACE_INCLUDE_DIRECTORIES "${AM_SDK_PATH}/include"
)

set_target_properties(SparkyStudios::Audio::Amplitude::SDK::Static PROPERTIES
    MAP_IMPORTED_CONFIG_PROFILE RELEASE
    MAP_IMPORTED_CONFIG_MINSIZEREL RELEASE
    MAP_IMPORTED_CONFIG_RELWITHDEBINFO RELEASE
)

add_library(SparkyStudios::Audio::Amplitude::SDK::Shared SHARED IMPORTED GLOBAL)

set_property(
    TARGET SparkyStudios::Audio::Amplitude::SDK::Shared
    APPEND PROPERTY IMPORTED_CONFIGURATIONS DEBUG RELEASE
)

set_property(
    TARGET SparkyStudios::Audio::Amplitude::SDK::Shared
    APPEND PROPERTY INTERFACE_COMPILE_DEFINITIONS ${AMPLITUDE_COMPILE_DEFINITIONS} AM_BUILDSYSTEM_SHARED
)

set_target_properties(SparkyStudios::Audio::Amplitude::SDK::Shared PROPERTIES
    IMPORTED_LOCATION_DEBUG "${AM_SDK_PATH}/lib/${AM_SDK_PLATFORM}/shared/${AMPLITUDE_SHARED_LIB_NAME_DEBUG}"
    IMPORTED_LOCATION_RELEASE "${AM_SDK_PATH}/lib/${AM_SDK_PLATFORM}/shared/${AMPLITUDE_SHARED_LIB_NAME}"
    INTERFACE_INCLUDE_DIRECTORIES "${AM_SDK_PATH}/include"
)

set_target_properties(SparkyStudios::Audio::Amplitude::SDK::Shared PROPERTIES
    MAP_IMPORTED_CONFIG_PROFILE RELEASE
    MAP_IMPORTED_CONFIG_MINSIZEREL RELEASE
    MAP_IMPORTED_CONFIG_RELWITHDEBINFO RELEASE
)

if(WIN32)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        set(AMPLITUDE_STATIC_LIB_NAME "libAmplitude.dll.a")
        set(AMPLITUDE_STATIC_LIB_NAME_DEBUG "libAmplitude_d.dll.a")
    endif()

    set_target_properties(SparkyStudios::Audio::Amplitude::SDK::Shared PROPERTIES
        IMPORTED_IMPLIB_DEBUG "${AM_SDK_PATH}/lib/${AM_SDK_PLATFORM}/shared/${AMPLITUDE_STATIC_LIB_NAME_DEBUG}"
        IMPORTED_IMPLIB_RELEASE "${AM_SDK_PATH}/lib/${AM_SDK_PLATFORM}/shared/${AMPLITUDE_STATIC_LIB_NAME}"
    )
endif()
