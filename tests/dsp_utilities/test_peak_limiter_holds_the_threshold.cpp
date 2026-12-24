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

#include <algorithm>
#include <cmath>
#include <limits>

#include <SparkyStudios/Audio/Amplitude/Amplitude.h>

#include <DSP/PeakLimiter.h>

#include "ComponentTestCase.h"
#include "TestRegistry.h"

using namespace SparkyStudios::Audio::Amplitude;

namespace SparkyStudios::Audio::Amplitude::Tests
{
    AM_TEST_CASE(ComponentTestCase, dsp_utilities, peak_limiter_holds_the_threshold)
    {
    public:
        void Run() override
        {
            constexpr AmUInt64 kFrames = 4800;
            constexpr AmReal32 kRate = 48000.0f;
            constexpr AmReal32 kThreshold = 0.5f;

            AudioBuffer buffer(kFrames, 2);
            const auto fill = [&](AmReal32 amplitude)
            {
                for (AmUInt64 i = 0; i < kFrames; ++i)
                {
                    buffer[0][i] = amplitude * std::sin(0.03f * static_cast<AmReal32>(i));
                    buffer[1][i] = 0.25f * buffer[0][i];
                }
            };

            PeakLimiter limiter;
            limiter.SetTimes(0.0f, 0.01f, kRate);

            // Within the threshold: untouched.
            AudioBuffer quiet(kFrames, 2);
            fill(0.4f);
            AudioBuffer::Copy(buffer, 0, quiet, 0, kFrames);
            limiter.Process(buffer, 2, kFrames, kThreshold);
            AM_EXPECT(std::equal(buffer[0].begin(), buffer[0].begin() + kFrames, quiet[0].begin()));
            AM_EXPECT(std::equal(buffer[1].begin(), buffer[1].begin() + kFrames, quiet[1].begin()));

            // Above, without attack time: no sample passes the threshold, and the channels keep their balance.
            fill(3.0f);
            limiter.Process(buffer, 2, kFrames, kThreshold);
            AmReal32 peak = 0.0f;
            bool balanced = true;
            for (AmUInt64 i = 0; i < kFrames; ++i)
            {
                peak = std::max(peak, std::abs(buffer[0][i]));
                balanced = balanced && std::abs(buffer[1][i] - 0.25f * buffer[0][i]) < 1e-6f;
            }
            AM_EXPECT(peak <= kThreshold + 1e-6f);
            AM_EXPECT(peak > 0.49f);
            AM_EXPECT(balanced);
            AM_EXPECT(limiter.GetEnvelope() > kThreshold);

            // The gain comes back to exactly unity.
            fill(0.4f);
            limiter.Process(buffer, 2, kFrames, kThreshold);
            AM_EXPECT(limiter.GetEnvelope() <= kThreshold);
            AM_EXPECT_EQ(quiet[0][kFrames - 1], buffer[0][kFrames - 1]);

            // A broken sample does not silence or spoil the ones after it.
            fill(0.4f);
            buffer[0][100] = std::numeric_limits<AmReal32>::infinity();
            buffer[1][200] = std::numeric_limits<AmReal32>::quiet_NaN();
            limiter.Process(buffer, 2, kFrames, kThreshold);
            AM_EXPECT(std::equal(buffer[0].begin() + 101, buffer[0].begin() + kFrames, quiet[0].begin() + 101));

            // With an attack time, the start of a peak passes through.
            limiter.Reset();
            limiter.SetTimes(0.005f, 0.01f, kRate);
            std::fill_n(buffer[0].begin(), kFrames, 1.0f);
            std::fill_n(buffer[1].begin(), kFrames, 1.0f);
            limiter.Process(buffer, 2, kFrames, kThreshold);
            AM_EXPECT_EQ(1.0f, buffer[0][0]);
            AM_EXPECT(std::abs(buffer[0][kFrames - 1] - kThreshold) < 1e-3f);
        }
    };

    AM_REGISTER_TEST(dsp_utilities, peak_limiter_holds_the_threshold);
} // namespace SparkyStudios::Audio::Amplitude::Tests
