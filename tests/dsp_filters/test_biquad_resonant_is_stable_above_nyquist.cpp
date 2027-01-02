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

#include <DSP/Filters/BiquadResonantFilter.h>

#include "DSPTestCase.h"
#include "TestRegistry.h"

using namespace SparkyStudios::Audio::Amplitude;

namespace SparkyStudios::Audio::Amplitude::Tests
{
    AM_TEST_CASE(DSPTestCase, dsp_filters, biquad_resonant_is_stable_above_nyquist)
    {
    public:
        void Run() override
        {
            for (const AmUInt32 sampleRate : { 22050U, 44100U, 48000U })
            {
                for (const AmReal32 frequency : { 12000.0f, 22050.0f, 24000.0f, 30000.0f })
                {
                    BiquadResonantFilter filter;

                    filter.InitializeLowPass(frequency, 0.707f);
                    CheckBounded(filter, sampleRate);
                    filter.InitializeHighPass(frequency, 0.707f);
                    CheckBounded(filter, sampleRate);
                    filter.InitializeBandPass(frequency, 0.707f);
                    CheckBounded(filter, sampleRate);
                    filter.InitializePeaking(frequency, 0.707f, 6.0f);
                    CheckBounded(filter, sampleRate);
                    filter.InitializeNotching(frequency, 0.707f);
                    CheckBounded(filter, sampleRate);
                    filter.InitializeLowShelf(frequency, 0.707f, 6.0f);
                    CheckBounded(filter, sampleRate);
                    filter.InitializeHighShelf(frequency, 0.707f, 6.0f);
                    CheckBounded(filter, sampleRate);
                }
            }

            // Everything there is to hear is below such a cutoff frequency.
            BiquadResonantFilter lowPass;
            lowPass.InitializeLowPass(30000.0f, 0.707f);
            const auto instance = lowPass.CreateInstance();

            AudioBuffer input(4096, 1);
            AudioBuffer output(4096, 1);
            GenerateSineWaveAtFrequency(input, 48000, 1000.0f, 0.5f);
            instance->Process(input, output, 4096, 48000);
            ExpectRMSNear(CalculateRMS(input), output, 0.01f);
        }

    private:
        void CheckBounded(BiquadResonantFilter& filter, AmUInt32 sampleRate)
        {
            const auto instance = filter.CreateInstance();

            AudioBuffer input(4096, 1);
            AudioBuffer output(4096, 1);
            GenerateMultiTone(input, sampleRate, { 100.0f, 1000.0f, 9000.0f }, 0.3f);

            for (int block = 0; block < 4; ++block)
            {
                instance->Process(input, output, 4096, sampleRate);

                // A NaN is not below the limit either.
                for (AmUInt64 i = 0; i < 4096; ++i)
                {
                    if (!(std::abs(output[0][i]) < 4.0f))
                    {
                        AM_EXPECT(std::abs(output[0][i]) < 4.0f);
                        return;
                    }
                }
            }
        }
    };

    AM_REGISTER_TEST(dsp_filters, biquad_resonant_is_stable_above_nyquist);
} // namespace SparkyStudios::Audio::Amplitude::Tests
