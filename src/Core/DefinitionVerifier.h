// Copyright (c) 2026-present Sparky Studios. All rights reserved.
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

#ifndef _AM_IMPLEMENTATION_CORE_DEFINITION_VERIFIER_H
#define _AM_IMPLEMENTATION_CORE_DEFINITION_VERIFIER_H

#include <SparkyStudios/Audio/Amplitude/Core/Common.h>

namespace SparkyStudios::Audio::Amplitude
{
    /**
     * @brief Tells whether a compiled asset can be read safely.
     *
     * An asset is refused when its data is truncated or corrupted, when the version of its format is not supported, or when
     * it lacks something the engine cannot do without. The reason is logged. Every asset has to go through this before
     * anything is read from it.
     *
     * @tparam Definition The type of the definition the data is expected to have.
     *
     * @param[in] data The compiled asset.
     * @param[in] size The size of the compiled asset, in bytes.
     *
     * @return @c true if the asset can be used, @c false otherwise.
     */
    template<typename Definition>
    [[nodiscard]] bool VerifyDefinition(AmConstVoidPtr data, AmSize size);

    /**
     * @copybrief VerifyDefinition(AmConstVoidPtr, AmSize)
     *
     * @param[in] source The compiled asset, as read by @c LoadFile(), which adds a null character at the end.
     */
    template<typename Definition>
    [[nodiscard]] bool VerifyDefinition(const AmString& source)
    {
        return !source.empty() && VerifyDefinition<Definition>(source.data(), source.size() - 1);
    }
} // namespace SparkyStudios::Audio::Amplitude

#endif // _AM_IMPLEMENTATION_CORE_DEFINITION_VERIFIER_H
