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

#include <SparkyStudios/Audio/Amplitude/Amplitude.h>

#include <Math/LinearAlgebra.h>
#include <Utils/Utils.h>

#include "PureUnitTestCase.h"
#include "TestRegistry.h"

using namespace SparkyStudios::Audio::Amplitude;

namespace SparkyStudios::Audio::Amplitude::Tests
{
    AM_TEST_CASE(PureUnitTestCase, math_utils, doppler_factor)
    {
    public:
        void Run() override
        {
            constexpr AmReal32 soundSpeed = 343.0f;
            constexpr AmVector3 source = { 10.0f, 25.0f, 1.0f };
            constexpr AmVector3 listener = { 0.0f, 0.0f, 0.0f };

            const AmReal32 dopplerFactor = ComputeDopplerFactor(Sub(source, listener), source, listener, soundSpeed, 1.0f);

            AM_EXPECT(std::abs(dopplerFactor - 0.927166343f) < kEpsilon);

            // One unit away in front of the listener, along the direction both of them move in.
            constexpr AmVector3 delta = { 0.0f, 1.0f, 0.0f };
            const auto compute = [&](AmReal32 sourceSpeed, AmReal32 listenerSpeed, AmReal32 factor, AmReal32 speedOfSound = 343.0f)
            {
                return ComputeDopplerFactor(delta, { 0.0f, sourceSpeed, 0.0f }, { 0.0f, listenerSpeed, 0.0f }, speedOfSound, factor);
            };

            AM_EXPECT(std::abs(compute(-34.3f, 0.0f, 1.0f) - 1.0f / 0.9f) < 1e-4f);
            AM_EXPECT(std::abs(compute(34.3f, 0.0f, 1.0f) - 1.0f / 1.1f) < 1e-4f);
            AM_EXPECT(std::abs(compute(0.0f, 34.3f, 1.0f) - 1.1f) < 1e-4f);
            AM_EXPECT(std::abs(compute(-34.3f, 0.0f, 2.0f) - 1.0f / 0.8f) < 1e-4f);

            // Moving together changes nothing, and neither does an effect turned off.
            AM_EXPECT(std::abs(compute(50.0f, 50.0f, 1.0f) - 1.0f) < 1e-4f);
            AM_EXPECT_EQ(compute(-34.3f, 0.0f, 0.0f), 1.0f);
            AM_EXPECT_EQ(compute(-34.3f, 0.0f, 1.0f, 0.0f), 1.0f);
            AM_EXPECT_EQ(ComputeDopplerFactor(kVector3Zero, source, source, soundSpeed, 1.0f), 1.0f);

            // At the speed of sound and beyond, the pitch stays one that can be played.
            for (const AmReal32 speed : { 343.0f, -343.0f, 1e6f, -1e6f })
            {
                AM_EXPECT(compute(speed, 0.0f, 1.0f) >= 0.25f && compute(speed, 0.0f, 1.0f) <= 4.0f);
                AM_EXPECT(compute(0.0f, speed, 1.0f) >= 0.25f && compute(0.0f, speed, 1.0f) <= 4.0f);
            }
        }
    };

    AM_REGISTER_TEST(math_utils, doppler_factor);
} // namespace SparkyStudios::Audio::Amplitude::Tests
