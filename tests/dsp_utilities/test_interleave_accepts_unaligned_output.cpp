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

#include <vector>

#include <SparkyStudios/Audio/Amplitude/Amplitude.h>

#include <Utils/Utils.h>

#include "ComponentTestCase.h"
#include "TestRegistry.h"

using namespace SparkyStudios::Audio::Amplitude;

namespace SparkyStudios::Audio::Amplitude::Tests
{
    // Device buffers are only aligned as their driver pleases.
    AM_TEST_CASE(ComponentTestCase, dsp_utilities, interleave_accepts_unaligned_output)
    {
    public:
        void Run() override
        {
            constexpr AmInt32 kFrames = 67;

            AudioBuffer input(kFrames, 2);
            for (AmInt32 i = 0; i < kFrames; ++i)
            {
                input[0][i] = static_cast<AmReal32>(i);
                input[1][i] = static_cast<AmReal32>(-i);
            }

            // One of these offsets breaks any alignment above that of a float.
            for (std::size_t offset = 0; offset < 8; ++offset)
            {
                std::vector<AmReal32> output(offset + 2 * kFrames);
                Interleave(&input, 0, output.data() + offset, 0, kFrames, 2);

                for (AmInt32 i = 0; i < kFrames; ++i)
                {
                    AM_EXPECT_EQ(static_cast<AmReal32>(i), output[offset + 2 * i]);
                    AM_EXPECT_EQ(static_cast<AmReal32>(-i), output[offset + 2 * i + 1]);
                }
            }
        }
    };

    AM_REGISTER_TEST(dsp_utilities, interleave_accepts_unaligned_output);
} // namespace SparkyStudios::Audio::Amplitude::Tests
