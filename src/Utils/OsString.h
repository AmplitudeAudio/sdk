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

#ifndef _AM_IMPLEMENTATION_UTILS_OS_STRING_H
#define _AM_IMPLEMENTATION_UTILS_OS_STRING_H

#include <SparkyStudios/Audio/Amplitude/Core/Common.h>

#include <string_view>

namespace SparkyStudios::Audio::Amplitude
{
    /**
     * @brief Converts UTF-8 text, like the names in the assets, to an OS string.
     *
     * Unlike @c AM_STRING_TO_OS_STRING, this gives the string itself and not a pointer to a temporary one.
     */
    [[nodiscard]] inline AmOsString ToOsString(std::string_view text)
    {
#if defined(AM_WCHAR_SUPPORTED)
        return am_string_widen(text);
#else
        return AmOsString(text);
#endif
    }
} // namespace SparkyStudios::Audio::Amplitude

#endif // _AM_IMPLEMENTATION_UTILS_OS_STRING_H
