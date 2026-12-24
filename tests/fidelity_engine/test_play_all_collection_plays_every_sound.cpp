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

    namespace
    {
        std::size_t ZeroCrossings(const RenderOutcome& outcome, std::size_t from, std::size_t to)
        {
            const auto& samples = outcome.capture.channels[0];
            std::size_t count = 0;
            for (std::size_t i = from + 1; i < to; ++i)
                count += (samples[i - 1] < 0.0f) != (samples[i] < 0.0f) ? 1 : 0;

            return count;
        }
    } // namespace

    // The collection holds a 500 Hz tone, then a 2 kHz one, 12000 samples each.
    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, play_all_collection_plays_every_sound)
    {
    public:
        void Run() override
        {
            StopRecord stops;
            const auto play = [&stops](AmUInt64 stopClock)
            {
                const Channel channel = amEngine->Play(amEngine->GetCollectionHandle(kPlayAllCollectionName));
                channel.On(eChannelEvent_Stop, &RecordStop, &stops);
                if (stopClock != 0)
                    channel.Stop(0.0, stopClock);
            };

            {
                const RenderOutcome outcome = Render(
                    kDefaultAssetsPath, StereoSettings(40960),
                    { { 800, "play", [&]()
                        {
                            play(0);
                        } } });
                AM_EXPECT(outcome.error.empty());

                AM_EXPECT(PeakBetween(outcome, 4000, 8000) > 0.1f);
                AM_EXPECT(PeakBetween(outcome, 18000, 22000) > 0.1f);
                AM_EXPECT_EQ(0.0f, PeakBetween(outcome, 32000, 40960));

                AM_EXPECT(ZeroCrossings(outcome, 4000, 8000) < 100);
                AM_EXPECT(ZeroCrossings(outcome, 18000, 22000) > 300);

                AM_EXPECT_EQ(1, stops.count);
            }

            // A stop scheduled while the first sound plays also reaches the second one.
            stops = {};
            {
                const RenderOutcome outcome = Render(
                    kDefaultAssetsPath, StereoSettings(40960),
                    { { 800, "play", [&]()
                        {
                            play(20000);
                        } } });
                AM_EXPECT(outcome.error.empty());

                AM_EXPECT(PeakBetween(outcome, 17000, 19900) > 0.1f);
                AM_EXPECT_EQ(0.0f, PeakBetween(outcome, 20500, 40960));

                AM_EXPECT_EQ(1, stops.count);
                AM_EXPECT(stops.clock >= 20000);
            }

            // Two playbacks share the scheduler's position: each still gets both sounds, once.
            stops = {};
            {
                const RenderOutcome outcome = Render(
                    kDefaultAssetsPath, StereoSettings(61440),
                    { { 800, "play twice", [&]()
                        {
                            play(0);
                            play(0);
                        } } });
                AM_EXPECT(outcome.error.empty());

                AM_EXPECT(PeakBetween(outcome, 18000, 22000) > 0.1f);
                AM_EXPECT_EQ(0.0f, PeakBetween(outcome, 32000, 61440));
                AM_EXPECT_EQ(2, stops.count);
            }
        }
    };

    AM_REGISTER_TEST(fidelity_engine, play_all_collection_plays_every_sound);
} // namespace SparkyStudios::Audio::Amplitude::Tests
