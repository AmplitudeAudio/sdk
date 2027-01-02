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
#include <Utils/Audio/Reverb/DattoroReverb.h>

#include "DSPTestCase.h"
#include "TestRegistry.h"

using namespace SparkyStudios::Audio::Amplitude;
using namespace SparkyStudios::Audio::Amplitude::Internal;

namespace SparkyStudios::Audio::Amplitude::Tests
{
    AM_TEST_CASE(DSPTestCase, dsp_reverbs, dattoro_delay_lines_hold_their_length)
    {
    public:
        void Run() override
        {
            for (const AmUInt32 sampleRate : { 22050U, 44100U, 48000U, 96000U })
            {
                const Probe reverb(sampleRate);
                AM_EXPECT(reverb.CountShortDelayLines() == 0);
            }

            // Once the input stops, the tail only decays.
            DattoroReverb reverb(48000);
            AudioBuffer in(4096, 1);
            AudioBuffer out(4096, 2);
            GenerateMultiTone(in, 48000, { 200.0f, 1000.0f, 5000.0f }, 0.3f);
            for (int block = 0; block < 10; ++block)
                reverb.Process(in, out);

            in.Clear();
            for (int block = 0; block < 10; ++block)
            {
                out.Clear();
                reverb.Process(in, out);
            }
            const AmReal32 early = CalculateRMS(out);

            for (int block = 0; block < 60; ++block)
            {
                out.Clear();
                reverb.Process(in, out);
            }
            AM_EXPECT(early < 4.0f);
            AM_EXPECT(CalculateRMS(out) < 0.5f * early);
        }

    private:
        class Probe final : public DattoroReverb
        {
        public:
            using DattoroReverb::DattoroReverb;

            [[nodiscard]] AmUInt32 CountShortDelayLines() const
            {
                // The ones this reverb goes through.
                constexpr AmSize kAllPassCount = 8;

                AmUInt32 count = 0;
                for (AmSize i = 0; i < kAllPassCount; ++i)
                    if (static_cast<AmReal32>(_arrayAllPass[i]._delayLines.size()) < _feedBackAllPass[i])
                        ++count;

                return count;
            }
        };
    };

    AM_REGISTER_TEST(dsp_reverbs, dattoro_delay_lines_hold_their_length);
} // namespace SparkyStudios::Audio::Amplitude::Tests
