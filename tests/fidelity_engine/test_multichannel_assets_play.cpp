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

#include <memory>

#include "EngineRenderUtils.h"
#include "PureUnitTestCase.h"
#include "TestRegistry.h"

namespace SparkyStudios::Audio::Amplitude::Tests
{
    using namespace SparkyStudios::Audio::Amplitude::Fidelity;

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, multichannel_assets_play)
    {
    public:
        void Run() override
        {
            for (const char* sound : { kQuadToneName, kSurround51ToneName, kSurround71ToneName })
            {
                RenderSettings settings = StereoSettings(20480);
                Check(settings, sound);

                settings.configFile = ConfigName("surround51", 1024, 48000, ".config.amconfig");
                Check(settings, sound);
            }
        }

    private:
        void Check(const RenderSettings& settings, const char* sound)
        {
            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, settings,
                { { 800, "play", [=]()
                    {
                        AM_UNUSED(amEngine->Play(amEngine->GetSoundHandle(sound)));
                    } } });
            AM_EXPECT(outcome.error.empty());
            AM_EXPECT(PeakBetween(outcome, 4000, 10000) > 0.1f);
            AM_EXPECT_EQ(0.0f, PeakBetween(outcome, 16000, 20480));
        }
    };

    AM_REGISTER_TEST(fidelity_engine, multichannel_assets_play);
} // namespace SparkyStudios::Audio::Amplitude::Tests
