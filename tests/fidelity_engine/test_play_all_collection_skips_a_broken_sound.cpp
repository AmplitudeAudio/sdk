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

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, play_all_collection_skips_a_broken_sound)
    {
    public:
        void Run() override
        {
            StopRecord ends;
            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, StereoSettings(40960),
                { { 800, "play", [&ends]()
                    {
                        amEngine->Play(amEngine->GetCollectionHandle(kPlayAllWithBrokenSoundName))
                            .On(eChannelEvent_End, &RecordStop, &ends);
                    } } });
            AM_EXPECT(outcome.error.empty());

            AM_EXPECT(PeakBetween(outcome, 4000, 8000) > 0.1f);
            AM_EXPECT(PeakBetween(outcome, 18000, 22000) > 0.1f);
            AM_EXPECT_EQ(0.0f, PeakBetween(outcome, 32000, 40960));
            AM_EXPECT_EQ(1, ends.count);
        }
    };

    AM_REGISTER_TEST(fidelity_engine, play_all_collection_skips_a_broken_sound);
} // namespace SparkyStudios::Audio::Amplitude::Tests
