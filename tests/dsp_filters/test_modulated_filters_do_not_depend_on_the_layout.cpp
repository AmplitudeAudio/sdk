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

#include <DSP/Filters/FlangerFilter.h>
#include <DSP/Filters/RobotizeFilter.h>

#include "DSPTestCase.h"
#include "TestRegistry.h"

using namespace SparkyStudios::Audio::Amplitude;

namespace SparkyStudios::Audio::Amplitude::Tests
{
    // The modulation follows the time of the sound, not the blocks or the channels it is processed in.
    AM_TEST_CASE(DSPTestCase, dsp_filters, modulated_filters_do_not_depend_on_the_layout)
    {
    public:
        void Run() override
        {
            const auto flanger = amshared(FlangerFilter);
            flanger->Initialize(0.005f, 3.0f);
            Check(*flanger);

            for (const auto wave :
                 { RobotizeFilter::WAVE_SIN, RobotizeFilter::WAVE_SQUARE, RobotizeFilter::WAVE_SAW, RobotizeFilter::WAVE_TRIANGLE })
            {
                const auto robotize = amshared(RobotizeFilter);
                robotize->Initialize(30.0f, wave);
                Check(*robotize);
            }
        }

    private:
        static constexpr AmUInt64 kFrames = 12000;
        static constexpr AmUInt32 kRate = 48000;

        static AudioBuffer Render(Filter& filter, const AudioBuffer& input, AmUInt64 blockSize, AmUInt16 channels)
        {
            const auto instance = filter.CreateInstance();
            AudioBuffer result(kFrames, channels);
            AudioBuffer in(blockSize, channels);
            AudioBuffer out(blockSize, channels);

            for (AmUInt64 start = 0; start < kFrames; start += blockSize)
            {
                for (AmUInt16 c = 0; c < channels; ++c)
                    std::copy_n(input[0].begin() + start, blockSize, in[c].begin());

                instance->Process(in, out, blockSize, kRate);

                for (AmUInt16 c = 0; c < channels; ++c)
                    std::copy_n(out[c].begin(), blockSize, result[c].begin() + start);
            }

            return result;
        }

        void Check(Filter& filter)
        {
            AudioBuffer input(kFrames, 1);
            GenerateSineWaveAtFrequency(input, kRate, 440.0f, 0.5f);

            const AudioBuffer whole = Render(filter, input, kFrames, 1);
            const AudioBuffer blocks = Render(filter, input, 500, 1);
            const AudioBuffer stereo = Render(filter, input, 500, 2);

            AmUInt32 differentFromWhole = 0;
            AmUInt32 differentFromMono = 0;
            for (AmUInt64 i = 0; i < kFrames; ++i)
            {
                // The rounding of the phase can move the edge of a square or saw wave by one frame.
                differentFromWhole += std::abs(blocks[0][i] - whole[0][i]) > 2e-3f ? 1 : 0;
                differentFromMono += stereo[0][i] != blocks[0][i] || stereo[1][i] != blocks[0][i] ? 1 : 0;
            }

            AM_EXPECT(differentFromWhole <= 16);
            AM_EXPECT_EQ(differentFromMono, 0U);
        }
    };

    AM_REGISTER_TEST(dsp_filters, modulated_filters_do_not_depend_on_the_layout);
} // namespace SparkyStudios::Audio::Amplitude::Tests
