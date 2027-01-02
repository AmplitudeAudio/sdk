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

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, loud_mix_stays_within_full_scale)
    {
    public:
        void Run() override
        {
            const std::string sound = SoundName(*FindStimulus("sine_997_48000"), false);

            RenderSettings settings;
            settings.configFile = ConfigName("isolated", 1024, 48000, ".config.amconfig");
            settings.durationSamples = 30000;
            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, settings,
                { { 800, "play", [=]()
                    {
                        for (int i = 0; i < 12; ++i)
                            AM_UNUSED(amEngine->Play(amEngine->GetSoundHandle(sound)));
                    } } });
            AM_EXPECT(outcome.error.empty());

            float peak = 0.0f;
            for (const float sample : outcome.capture.channels[0])
                peak = std::max(peak, std::abs(sample));
            AM_EXPECT(peak <= 1.0f);
            AM_EXPECT(peak > 0.9f);
        }
    };

    AM_REGISTER_TEST(fidelity_engine, loud_mix_stays_within_full_scale);
} // namespace SparkyStudios::Audio::Amplitude::Tests
