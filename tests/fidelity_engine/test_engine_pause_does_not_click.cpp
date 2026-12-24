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
#include <vector>

#include <SparkyStudios/Audio/Amplitude/Amplitude.h>

#include <Fidelity/AssetGenerator.h>
#include <Fidelity/RenderSession.h>
#include <Fidelity/Stimuli.h>

#include "PureUnitTestCase.h"
#include "TestRegistry.h"

namespace SparkyStudios::Audio::Amplitude::Tests
{
    using namespace SparkyStudios::Audio::Amplitude::Fidelity;

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, engine_pause_does_not_click)
    {
    public:
        void Run() override
        {
            const std::string sound = SoundName(*FindStimulus("sine_100_48000"), false);

            RenderSettings settings;
            settings.configFile = ConfigName("isolated", 1024, 48000, ".config.amconfig");
            settings.durationSamples = 60000;
            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, settings,
                { { 800, "play",
                    [=]()
                    {
                        AM_UNUSED(amEngine->Play(amEngine->GetSoundHandle(sound)));
                    } },
                  { 20000, "pause",
                    []()
                    {
                        amEngine->Pause(true);
                    } },
                  { 40000, "resume", []()
                    {
                        amEngine->Pause(false);
                    } } });
            AM_EXPECT(outcome.error.empty());

            const std::vector<float>& output = outcome.capture.channels[0];
            const float steady = LargestStep(output, 8000, 19000);
            AM_EXPECT(steady > 0.0f);
            AM_EXPECT(LargestStep(output, 19000, 30000) < 2.0f * steady);
            AM_EXPECT(LargestStep(output, 39000, 50000) < 2.0f * steady);

            // Silent in between, and back at full level afterwards.
            AM_EXPECT_EQ(0.0f, Peak(output, 24000, 39000));
            AM_EXPECT(std::abs(Peak(output, 50000, 59000) - Peak(output, 8000, 19000)) < 1e-3f);
        }

    private:
        static float LargestStep(const std::vector<float>& x, std::size_t from, std::size_t to)
        {
            float step = 0.0f;
            for (std::size_t i = from + 1; i < to; ++i)
                step = std::max(step, std::abs(x[i] - x[i - 1]));
            return step;
        }

        static float Peak(const std::vector<float>& x, std::size_t from, std::size_t to)
        {
            float peak = 0.0f;
            for (std::size_t i = from; i < to; ++i)
                peak = std::max(peak, std::abs(x[i]));
            return peak;
        }
    };

    AM_REGISTER_TEST(fidelity_engine, engine_pause_does_not_click);
} // namespace SparkyStudios::Audio::Amplitude::Tests
