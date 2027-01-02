// Copyright (c) 2021-present Sparky Studios. All rights reserved.
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#pragma once

#ifndef _AM_CORE_COMMON_PLATFORMS_WINDOWS_CONFIG_H
#define _AM_CORE_COMMON_PLATFORMS_WINDOWS_CONFIG_H

#include <climits>
#include <string>
#include <string_view>

// Call policy
#define AM_CALL_POLICY __cdecl

// Library export policy
#define AM_LIB_EXPORT __declspec(dllexport)
#define AM_LIB_IMPORT __declspec(dllimport)
#define AM_LIB_PRIVATE static

// Function inline
#define AM_INLINE __forceinline
#define AM_NO_INLINE __declspec(noinline)

// Restrict keyword
#define AM_RESTRICT __restrict

// Alignment required for SIMD data processing
#define AM_TYPE_ALIGN(_declaration_, _alignment_) __declspec(align(_alignment_)) _declaration_
#define AM_TYPE_ALIGN_SIMD(_declaration_) AM_TYPE_ALIGN(_declaration_, AM_SIMD_ALIGNMENT)

// Windows platforms supports wchar_t
#define AM_WCHAR_SUPPORTED

// Defines the format used to print AmOsString text
#define AM_OS_CHAR_FMT "%ls"

// Defines the format used to print AmObjectId value
#define AM_ID_CHAR_FMT "%llu"

// Macro used to convert a string literal to an AmOsString string at compile-time
#define AM_OS_STRING(s) L##s

// Conversion between OS strings and default strings. The pointer is only valid until the end of the expression.
#define AM_OS_STRING_TO_STRING(s) am_wstring_narrow(s).c_str()
#define AM_STRING_TO_OS_STRING(s) am_string_widen(s).c_str()

// Include Windows headers
#ifndef VC_EXTRALEAN
#define VC_EXTRALEAN
#endif // VC_EXTRALEAN
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif // WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX // No need of min and max macros
#endif // NOMINMAX
#include <Windows.h> // OutputDebugStringA, MultiByteToWideChar and WideCharToMultiByte

/**
 * @brief Converts UTF-8 text to an OS string.
 *
 * Text that is not valid UTF-8, like a command line argument in the code page of the system, is widened byte by byte.
 */
inline std::wstring am_string_widen(std::string_view str)
{
    unsigned int bits = 0;
    for (const char c : str)
        bits |= static_cast<unsigned char>(c);

    std::wstring wide(str.size(), L'\0');

    // UTF-8 text never has more UTF-16 units than bytes, so the text always has enough room.
    if (bits >= 0x80 && str.size() <= INT_MAX)
    {
        const int size = static_cast<int>(str.size());
        if (const int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, str.data(), size, wide.data(), size); length > 0)
        {
            wide.resize(static_cast<size_t>(length));
            return wide;
        }
    }

    // ASCII text, or text that is not UTF-8.
    for (size_t i = 0; i < str.size(); ++i)
        wide[i] = static_cast<wchar_t>(static_cast<unsigned char>(str[i]));
    return wide;
}

/**
 * @brief Converts an OS string to UTF-8 text.
 */
inline std::string am_wstring_narrow(std::wstring_view str)
{
    unsigned int bits = 0;
    for (const wchar_t c : str)
        bits |= c;

    if (bits < 0x80)
    {
        std::string text(str.size(), '\0');
        for (size_t i = 0; i < str.size(); ++i)
            text[i] = static_cast<char>(str[i]);
        return text;
    }

    // A UTF-16 unit needs at most three bytes in UTF-8. Text whose size does not fit in an int cannot be converted.
    if (str.size() > INT_MAX / 3)
        return {};

    std::string text(str.size() * 3, '\0');
    const int length = WideCharToMultiByte(
        CP_UTF8, 0, str.data(), static_cast<int>(str.size()), text.data(), static_cast<int>(text.size()), nullptr, nullptr);
    text.resize(static_cast<size_t>(length));
    return text;
}

// AMPLITUDE_ASSERT Config
#ifdef AM_NO_ASSERTS
#define AMPLITUDE_ASSERT(x)
#else
#ifdef _MSC_VER
#include <cstdio> // for sprintf in asserts
#define AMPLITUDE_ASSERT(x)                                                                                                                \
    if (!(x))                                                                                                                              \
    {                                                                                                                                      \
        char temp[200];                                                                                                                    \
        sprintf(temp, "%s(%d): assert(%s) failed.\n", __FILE__, __LINE__, #x);                                                             \
        OutputDebugStringA(temp);                                                                                                          \
        __debugbreak();                                                                                                                    \
    }                                                                                                                                      \
    (void)0
#else
#include <cassert> // assert
#define AMPLITUDE_ASSERT(x) assert(x)
#endif // _MSC_VER
#endif // AM_NO_ASSERTS

#endif // _AM_CORE_COMMON_PLATFORMS_WINDOWS_CONFIG_H
