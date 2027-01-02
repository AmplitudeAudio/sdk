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

    // The state plays a tone of 12000 samples, and one of 36000 samples.
    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, switch_container_ends_with_its_last_sound)
    {
    public:
        void Run() override
        {
            StopRecord ends;
            StopRecord stops;
            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, StereoSettings(49152),
                { { 800, "play",
                    [&]()
                    {
                        amEngine->GetSwitchHandle(kSwitchName)->SetState(AmString(kFirstSwitchStateName));
                        const Channel channel = amEngine->Play(amEngine->GetSwitchContainerHandle(kLayeredSwitchContainerName));
                        channel.On(eChannelEvent_End, &RecordStop, &ends);
                        channel.On(eChannelEvent_Stop, &RecordStop, &stops);
                    } },
                  { 30000, "check", [&]()
                    {
                        AM_EXPECT_EQ(0, ends.count);
                        AM_EXPECT_EQ(0, stops.count);
                    } } });
            AM_EXPECT(outcome.error.empty());

            AM_EXPECT(PeakBetween(outcome, 18000, 34000) > 0.1f);
            AM_EXPECT_EQ(0.0f, PeakBetween(outcome, 42000, 49152));
            AM_EXPECT_EQ(1, ends.count);
            AM_EXPECT_EQ(1, stops.count);
        }
    };

    AM_REGISTER_TEST(fidelity_engine, switch_container_ends_with_its_last_sound);
} // namespace SparkyStudios::Audio::Amplitude::Tests
