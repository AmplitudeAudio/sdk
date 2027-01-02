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

#include <Mixer/OutputStage.h>

#include "ComponentTestCase.h"
#include "TestRegistry.h"

using namespace SparkyStudios::Audio::Amplitude;

namespace SparkyStudios::Audio::Amplitude::Tests
{
    AM_TEST_CASE(ComponentTestCase, mixer_output, output_stage_protects_the_device)
    {
    public:
        void Run() override
        {
            constexpr AmUInt64 kFrames = 480;
            constexpr AmUInt32 kRate = 48000;

            const auto fill = [](AudioBuffer& buffer, AmReal32 left, AmReal32 right)
            {
                std::fill_n(buffer[0].begin(), kFrames, left);
                std::fill_n(buffer[1].begin(), kFrames, right);
            };

            AudioBuffer buffer(kFrames, 2);
            OutputStage stage;

            // Within full scale: untouched, bit for bit.
            fill(buffer, 1.0f, -0.123456789f);
            stage.Process(buffer, 2, kFrames, kRate, false);
            AM_EXPECT_EQ(1.0f, buffer[0][kFrames - 1]);
            AM_EXPECT_EQ(-0.123456789f, buffer[1][kFrames - 1]);

            // Above: every channel takes the same gain, so the image does not move.
            fill(buffer, 4.0f, 1.0f);
            stage.Process(buffer, 2, kFrames, kRate, false);
            AM_EXPECT(std::abs(buffer[0][0] - 1.0f) < 1e-6f);
            AM_EXPECT(std::abs(buffer[1][0] - 0.25f) < 1e-6f);

            // Then the gain recovers without a step, up to unity.
            fill(buffer, 0.5f, 0.5f);
            stage.Process(buffer, 2, kFrames, kRate, false);
            AM_EXPECT(buffer[0][0] < 0.13f);
            for (int block = 0; block < 200; ++block)
            {
                fill(buffer, 0.5f, 0.5f);
                stage.Process(buffer, 2, kFrames, kRate, false);
            }
            AM_EXPECT_EQ(0.5f, buffer[0][0]);

            // Silence in between: the next sound does not inherit the reduction of the last one.
            fill(buffer, 4.0f, 4.0f);
            stage.Process(buffer, 2, kFrames, kRate, false);
            stage.Reset();
            fill(buffer, 0.5f, 0.5f);
            stage.Process(buffer, 2, kFrames, kRate, false);
            AM_EXPECT_EQ(0.5f, buffer[0][0]);

            // Non-finite samples become silence and leave nothing behind.
            fill(buffer, 0.5f, 0.5f);
            buffer[0][10] = std::numeric_limits<AmReal32>::quiet_NaN();
            buffer[1][20] = std::numeric_limits<AmReal32>::infinity();
            stage.Process(buffer, 2, kFrames, kRate, false);
            AM_EXPECT_EQ(0.0f, buffer[0][10]);
            AM_EXPECT_EQ(0.0f, buffer[1][20]);
            AM_EXPECT_EQ(0.5f, buffer[0][11]);

            // Small blocks: the pause fade spans several of them, and never steps.
            constexpr AmUInt64 kSmall = 64;
            AmReal32 last = 0.5f;
            for (int block = 0; block < 8; ++block)
            {
                fill(buffer, 0.5f, 0.5f);
                stage.Process(buffer, 2, kSmall, kRate, block < 4);
                for (AmUInt64 i = 0; i < kSmall; ++i)
                {
                    AM_EXPECT(std::abs(buffer[0][i] - last) < 0.01f);
                    last = buffer[0][i];
                }
                AM_EXPECT_EQ(block == 3, stage.IsFadedOut());
            }
            AM_EXPECT_EQ(0.5f, last);

            // Paused for good: whatever is rendered stays silent.
            for (int block = 0; block < 3; ++block)
            {
                fill(buffer, 0.5f, 0.5f);
                stage.Process(buffer, 2, kFrames, kRate, true);
            }
            AM_EXPECT(stage.IsFadedOut());
            AM_EXPECT_EQ(0.0f, buffer[0][0]);
            AM_EXPECT_EQ(0.0f, buffer[1][kFrames - 1]);

            // Nothing to render: the buffer is left alone.
            fill(buffer, 0.5f, 0.5f);
            stage.Process(buffer, 2, 0, kRate, true);
            stage.Process(buffer, 2, kFrames, 0, true);
            AM_EXPECT_EQ(0.5f, buffer[0][0]);
        }
    };

    AM_REGISTER_TEST(mixer_output, output_stage_protects_the_device);
} // namespace SparkyStudios::Audio::Amplitude::Tests
