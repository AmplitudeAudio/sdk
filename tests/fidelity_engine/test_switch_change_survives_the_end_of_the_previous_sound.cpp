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

    // The one-shot of the first state ends inside its fade-out, while the loop of the second one plays.
    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, switch_change_survives_the_end_of_the_previous_sound)
    {
    public:
        void Run() override
        {
            StopRecord stops;
            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, StereoSettings(30720),
                { { 800, "play",
                    [&stops]()
                    {
                        amEngine->GetSwitchHandle(kSwitchName)->SetState(AmString(kFirstSwitchStateName));
                        amEngine->Play(amEngine->GetSwitchContainerHandle(kOneShotSwitchContainerName))
                            .On(eChannelEvent_Stop, &RecordStop, &stops);
                    } },
                  { 10400, "switch",
                    []()
                    {
                        amEngine->GetSwitchHandle(kSwitchName)->SetState(AmString(kSecondSwitchStateName));
                    } },
                  { 30000, "check", [&stops, this]()
                    {
                        AM_EXPECT_EQ(0, stops.count);
                    } } });
            AM_EXPECT(outcome.error.empty());
            AM_EXPECT(PeakBetween(outcome, 20000, 30720) > 0.1f);
        }
    };

    AM_REGISTER_TEST(fidelity_engine, switch_change_survives_the_end_of_the_previous_sound);
} // namespace SparkyStudios::Audio::Amplitude::Tests
