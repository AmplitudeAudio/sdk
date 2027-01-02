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

    // The voices a switch change starts after the game scheduled a command obey it, and the ones it ends do not trigger it.
    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, scheduled_command_survives_a_switch_change)
    {
    public:
        void Run() override
        {
            for (const bool pauses : { false, true })
            {
                StopRecord stops;
                auto channel = std::make_shared<Channel>();
                const RenderOutcome outcome = Render(
                    kDefaultAssetsPath, StereoSettings(51200),
                    { { 800, "play",
                        [&stops, channel, pauses]()
                        {
                            amEngine->GetSwitchHandle(kSwitchName)->SetState(AmString(kFirstSwitchStateName));
                            *channel = amEngine->Play(amEngine->GetSwitchContainerHandle(kSwitchContainerName));
                            channel->On(eChannelEvent_Stop, &RecordStop, &stops);

                            if (pauses)
                                channel->Pause(0.0, 30000);
                            else
                                channel->Stop(0.0, 30000);
                        } },
                      // The first loop is gone 4800 samples later, long before the command.
                      { 10000, "switch",
                        []()
                        {
                            amEngine->GetSwitchHandle(kSwitchName)->SetState(AmString(kSecondSwitchStateName));
                        } },
                      { 25000, "check",
                        [&stops, this]()
                        {
                            AM_EXPECT_EQ(0, stops.count);
                        } },
                      { 45000, "check", [&stops, this, channel, pauses]()
                        {
                            AM_EXPECT_EQ(pauses ? 0 : 1, stops.count);
                            if (pauses)
                                AM_EXPECT(channel->GetPlaybackState() == eChannelPlaybackState_Paused);
                            else
                                AM_EXPECT(stops.clock >= 30000);
                        } } });
                AM_EXPECT(outcome.error.empty());

                AM_EXPECT(PeakBetween(outcome, 20000, 29900) > 0.1f);
                AM_EXPECT_EQ(0.0f, PeakBetween(outcome, 30500, 51200));
            }
        }
    };

    AM_REGISTER_TEST(fidelity_engine, scheduled_command_survives_a_switch_change);
} // namespace SparkyStudios::Audio::Amplitude::Tests
