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

    // Two buses duck the same one, to 0.25 at once and to 0.75 in 50 ms.
    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, strongest_duck_wins)
    {
    public:
        void Run() override
        {
            AM_EXPECT_EQ(0.25f, DuckedGain({ kFirstToneName }));
            AM_EXPECT(std::abs(DuckedGain({ kSecondToneName }) - 0.75f) < 1e-4f);
            AM_EXPECT_EQ(0.25f, DuckedGain({ kFirstToneName, kSecondToneName }));
        }

    private:
        float DuckedGain(std::vector<const char*> sounds)
        {
            auto during = std::make_shared<float>(0.0f);
            auto after = std::make_shared<float>(0.0f);
            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, StereoSettings(30720),
                { { 800, "play",
                    [sounds]()
                    {
                        for (const char* sound : sounds)
                            AM_UNUSED(amEngine->Play(amEngine->GetSoundHandle(sound)));
                    } },
                  { 6000, "while they play",
                    [=]()
                    {
                        *during = amEngine->FindBus("ducked").GetFinalGain();
                    } },
                  { 25000, "after they ended", [=]()
                    {
                        *after = amEngine->FindBus("ducked").GetFinalGain();
                    } } });
            AM_EXPECT(outcome.error.empty());
            AM_EXPECT_EQ(1.0f, *after);
            return *during;
        }
    };

    AM_REGISTER_TEST(fidelity_engine, strongest_duck_wins);
} // namespace SparkyStudios::Audio::Amplitude::Tests
