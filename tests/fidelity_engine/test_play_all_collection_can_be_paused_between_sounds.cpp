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

    // Whatever a pause catches of the first tone, which ends near 13000, the second one waits for the resume.
    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, play_all_collection_can_be_paused_between_sounds)
    {
    public:
        void Run() override
        {
            // The first tone ends inside the fade.
            Check(200.0, 8000, kVoiceAsap);
            Check(200.0, 800, 10000);

            for (std::uint64_t sample = 11200; sample <= 14400; sample += 800)
                Check(0.0, sample, kVoiceAsap);

            for (AmUInt64 clock = 12600; clock <= 13400; clock += 100)
                Check(5.0, 800, clock);
        }

    private:
        void Check(AmTime fade, std::uint64_t sample, AmUInt64 clock)
        {
            StopRecord stops;
            auto channel = std::make_shared<Channel>();
            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, StereoSettings(51200),
                { { 800, "play",
                    [&stops, channel]()
                    {
                        *channel = amEngine->Play(amEngine->GetCollectionHandle(kPlayAllCollectionName));
                        channel->On(eChannelEvent_Stop, &RecordStop, &stops);
                    } },
                  { sample, "pause",
                    [=]()
                    {
                        if (clock == kVoiceAsap)
                            channel->Pause(fade);
                        else
                            channel->Pause(fade, clock);
                    } },
                  { 24000, "resume", [=, this]()
                    {
                        AM_EXPECT(channel->GetPlaybackState() == eChannelPlaybackState_Paused);
                        channel->Resume(0.0);
                    } } });
            AM_EXPECT(outcome.error.empty());

            AM_EXPECT_EQ(0.0f, PeakBetween(outcome, 18500, 23900));
            AM_EXPECT(PeakBetween(outcome, 27500, 34000) > 0.1f);
            AM_EXPECT_EQ(0.0f, PeakBetween(outcome, 42000, 51200));
            AM_EXPECT_EQ(1, stops.count);
        }
    };

    AM_REGISTER_TEST(fidelity_engine, play_all_collection_can_be_paused_between_sounds);
} // namespace SparkyStudios::Audio::Amplitude::Tests
