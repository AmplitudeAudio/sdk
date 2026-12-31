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

#include <limits>
#include <vector>

#include <SparkyStudios/Audio/Amplitude/Amplitude.h>

#include <Mixer/Amplimix.h>

#include "ComponentTestCase.h"
#include "TestRegistry.h"

using namespace SparkyStudios::Audio::Amplitude;

namespace SparkyStudios::Audio::Amplitude::Tests
{
    // The mixer looks at as many handles as it has layers to find a free one: none of them can be wasted on 0, or a layer is missed.
    AM_TEST_CASE(ComponentTestCase, core_engine, mixer_layer_ids_survive_their_wrap_around)
    {
    public:
        void Run() override
        {
            constexpr AmUInt32 kLast = std::numeric_limits<AmUInt32>::max();

            for (const AmUInt32 first : { 0U, 1U, kAmplimixLayersCount - 1, kLast - kAmplimixLayersCount, kLast - 100, kLast - 1, kLast })
            {
                std::vector<bool> seen(kAmplimixLayersCount, false);
                AmUInt32 slots = 0;
                AmUInt32 id = first;

                for (AmUInt32 i = 0; i < kAmplimixLayersCount; ++i)
                {
                    id = AmplimixImpl::GetNextLayerId(id);
                    AM_EXPECT(id != 0);

                    if (const AmUInt32 slot = id & kAmplimixLayersMask; !seen[slot])
                    {
                        seen[slot] = true;
                        ++slots;
                    }
                }

                AM_EXPECT_EQ(kAmplimixLayersCount, slots);
            }
        }
    };

    AM_REGISTER_TEST(core_engine, mixer_layer_ids_survive_their_wrap_around);
} // namespace SparkyStudios::Audio::Amplitude::Tests
