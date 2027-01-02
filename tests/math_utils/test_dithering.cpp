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

#include <algorithm>
#include <cstdint>

#include <SparkyStudios/Audio/Amplitude/Amplitude.h>

#include "PureUnitTestCase.h"
#include "TestRegistry.h"

using namespace SparkyStudios::Audio::Amplitude;

namespace SparkyStudios::Audio::Amplitude::Tests
{
    AM_TEST_CASE(PureUnitTestCase, math_utils, dithering)
    {
    public:
        void Run() override
        {
            constexpr AmReal32 kMin = 1.0f / INT16_MIN;
            constexpr AmReal32 kMax = 1.0f / INT16_MAX;

            AmReal32 lowest = kMax;
            AmReal32 highest = kMin;
            for (AmUInt32 i = 0; i < 10000; ++i)
            {
                const AmReal32 value = AmDitherReal32(kMin, kMax);
                lowest = std::min(lowest, value);
                highest = std::max(highest, value);
            }

            AM_EXPECT(lowest >= kMin);
            AM_EXPECT(highest <= kMax);

            // The values spread over the whole range.
            AM_EXPECT(lowest < 0.9f * kMin);
            AM_EXPECT(highest > 0.9f * kMax);
        }
    };

    AM_REGISTER_TEST(math_utils, dithering);
} // namespace SparkyStudios::Audio::Amplitude::Tests
