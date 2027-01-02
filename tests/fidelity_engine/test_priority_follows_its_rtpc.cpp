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

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, priority_follows_its_rtpc)
    {
    public:
        void Run() override
        {
            Channel channel;
            AmReal32 low = 0.0f;
            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, StereoSettings(12288),
                { { 800, "play",
                    [&]()
                    {
                        amEngine->SetRtpcValue(AmString(kGlideRtpcName), 1.0);
                        channel = amEngine->Play(amEngine->GetSoundHandle(kGlideSoundName));
                    } },
                  { 4000, "raise",
                    [&]()
                    {
                        low = channel.GetState()->Priority().priority;
                        amEngine->SetRtpcValue(AmString(kGlideRtpcName), 4.0);
                    } },
                  { 8000, "check", [&]()
                    {
                        AM_EXPECT(low > 0.0f && low < 0.5f);
                        AM_EXPECT(std::abs(channel.GetState()->Priority().priority - 1.0f) < 1e-3f);
                    } } });
            AM_EXPECT(outcome.error.empty());
        }
    };

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, louder_sounds_do_not_steal_from_higher_priorities)
    {
    public:
        void Run() override
        {
            Channel loud;
            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, StereoSettings(16384),
                { { 800, "fill the real channels",
                    [&]()
                    {
                        amEngine->SetRtpcValue(AmString(kGlideRtpcName), 1.0);
                        FillRealChannels(0.01f);
                    } },
                  { 4000, "play a louder sound, with a lower priority",
                    [&]()
                    {
                        loud = amEngine->Play(amEngine->GetSoundHandle(kGlideSoundName));
                    } },
                  { 8000, "raise its priority to the one of the others",
                    [&]()
                    {
                        AM_EXPECT_NOT(loud.GetState()->IsReal());
                        amEngine->SetRtpcValue(AmString(kGlideRtpcName), 4.0);
                    } },
                  { 14000, "check", [&]()
                    {
                        AM_EXPECT(loud.GetState()->IsReal());
                    } } });
            AM_EXPECT(outcome.error.empty());
        }
    };

    AM_REGISTER_TEST(fidelity_engine, priority_follows_its_rtpc);
    AM_REGISTER_TEST(fidelity_engine, louder_sounds_do_not_steal_from_higher_priorities);
} // namespace SparkyStudios::Audio::Amplitude::Tests
