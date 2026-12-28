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

#ifndef _AM_TESTS_ATTENUATION_TEST_UTILS_H
#define _AM_TESTS_ATTENUATION_TEST_UTILS_H

#include <functional>
#include <vector>

#include <Sound/Attenuation.h>

#include "AttenuationReferenceModel.h"

namespace SparkyStudios::Audio::Amplitude::Tests
{
    using ZoneBuilder = std::function<flatbuffers::Offset<void>(flatbuffers::FlatBufferBuilder&)>;

    /// An attenuation with a linear gain curve over the maximum distance and the given shape.
    inline void LoadAttenuation(
        AttenuationImpl& attenuation, const AttenuationReference::Setup& setup, ZoneDefinition type, const ZoneBuilder& zone)
    {
        flatbuffers::FlatBufferBuilder builder;

        const auto shape =
            CreateAttenuationShapeDefinition(builder, type, zone(builder), static_cast<AmReal32>(setup.maxAttenuationFactor));

        const CurvePointDefinition start(0.0f, 1.0f);
        const CurvePointDefinition end(static_cast<AmReal32>(setup.maxDistance), 0.0f);
        const std::vector parts{ CreateCurvePartDefinitionDirect(builder, &start, &end, "Linear") };
        const auto curve = CreateCurveDefinitionDirect(builder, &parts);

        builder.Finish(CreateAttenuationDefinition(builder, 1, builder.CreateString("reference"), setup.maxDistance, shape, curve));
        attenuation.LoadDefinition(GetAttenuationDefinition(builder.GetBufferPointer()), nullptr);
    }
} // namespace SparkyStudios::Audio::Amplitude::Tests

#endif // _AM_TESTS_ATTENUATION_TEST_UTILS_H
