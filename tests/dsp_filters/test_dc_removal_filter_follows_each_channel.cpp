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

#include <SparkyStudios/Audio/Amplitude/Amplitude.h>

#include <DSP/Filters/DCRemovalFilter.h>

#include "DSPTestCase.h"
#include "TestRegistry.h"

using namespace SparkyStudios::Audio::Amplitude;

namespace SparkyStudios::Audio::Amplitude::Tests
{
    AM_TEST_CASE(DSPTestCase, dsp_filters, dc_removal_filter_follows_each_channel)
    {
    public:
        void Run() override
        {
            // Smaller than the history of the filter, as in the mixer, and not a divisor of it.
            constexpr AmUInt64 kFrames = 500;
            constexpr AmUInt32 kRate = 48000;
            constexpr AmReal32 kOffsets[2] = { 0.5f, -0.25f };

            const auto filter = amshared(DCRemovalFilter);
            filter->Initialize(0.1f);
            const auto instance = filter->CreateInstance();

            AudioBuffer input(kFrames, 2);
            AudioBuffer output(kFrames, 2);

            AmReal32 sums[2] = {};
            AmReal32 peaks[2] = {};
            constexpr int kBlocks = 48; // Half a second, of which the last 0.2 s are measured.
            constexpr int kMeasured = 19;
            for (int block = 0; block < kBlocks; ++block)
            {
                for (AmUInt16 c = 0; c < 2; ++c)
                    for (AmUInt64 i = 0; i < kFrames; ++i)
                        input[c][i] = kOffsets[c] +
                            0.2f * std::sin(2.0f * AM_PI32 * 960.0f * static_cast<AmReal32>(block * kFrames + i) / kRate);

                instance->Process(input, output, kFrames, kRate);

                if (block < kBlocks - kMeasured)
                    continue;

                for (AmUInt16 c = 0; c < 2; ++c)
                {
                    for (AmUInt64 i = 0; i < kFrames; ++i)
                    {
                        sums[c] += output[c][i];
                        peaks[c] = std::max(peaks[c], std::abs(output[c][i]));
                    }
                }
            }

            for (AmUInt16 c = 0; c < 2; ++c)
            {
                AM_EXPECT(std::abs(sums[c] / static_cast<AmReal32>(kMeasured * kFrames)) < 0.002f);
                AM_EXPECT(std::abs(peaks[c] - 0.2f) < 0.01f);
            }
        }
    };

    AM_REGISTER_TEST(dsp_filters, dc_removal_filter_follows_each_channel);
} // namespace SparkyStudios::Audio::Amplitude::Tests
