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

#include <functional>
#include <vector>

#include "EngineRenderUtils.h"
#include "PureUnitTestCase.h"
#include "TestRegistry.h"
#include "VirtualLayerTestUtils.h"

namespace SparkyStudios::Audio::Amplitude::Tests
{
    using namespace SparkyStudios::Audio::Amplitude::Fidelity;

    // The voice of a demoted sound runs out during its last short fade: only the place of the virtual channel tells whether the
    // sound ended.
    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, demoted_sound_is_not_ended_by_its_old_voice)
    {
    public:
        void Run() override
        {
            // Left alone, it ends as soon as its voice would have.
            Check(
                [](const Channel&)
                {
                },
                0);

            Check(
                [this](const Channel& channel)
                {
                    AM_EXPECT(channel.SetPlaybackPosition(0.0));
                },
                kToneFrames - kLeft);

            Check(
                [](const Channel& channel)
                {
                    channel.Pause(0.0);
                },
                kPause);
        }

    private:
        /// What is left of the sound when it loses its real channel, less than the fade of its voice (480 frames).
        static constexpr AmUInt64 kLeft = 300;

        static constexpr std::uint64_t kDemotion = 20 * kFrame;
        static constexpr std::uint64_t kPause = 10 * kFrame;

        /// Runs @p command right after the demotion. The sound must end @p delay frames later than it would have.
        void Check(const std::function<void(const Channel&)>& command, AmUInt64 delay)
        {
            Channel channel;
            StopRecord ends;
            StopRecord stops;
            AmUInt64 end = 0;

            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(kDemotion + 25 * kFrame),
                { { kFrame, "play",
                    [&]()
                    {
                        // The clock moves by whole blocks.
                        end = (kDemotion + 255) / 256 * 256 + kLeft;
                        channel = amEngine->Play(amEngine->GetSoundHandle(kFirstToneName), kVector3Zero, 0.5f);
                        AM_EXPECT(channel.ScheduleStart(end - kToneFrames));
                        ListenTo(channel, ends, stops);
                    } },
                  { kDemotion, "demote",
                    [&]()
                    {
                        AM_EXPECT_EQ(end - kLeft, amEngine->GetAudioClock());
                        AM_EXPECT(IsPromoted(channel));
                        AM_UNUSED(FillRealChannels(1.0f));
                        amEngine->AdvanceFrame(1000.0 / 60.0);

                        AM_EXPECT(IsVirtual(channel));
                        AM_EXPECT_EQ(0, ends.count);
                        command(channel);
                    } },
                  { kDemotion + kPause, "resume a paused one", [&]()
                    {
                        if (channel.GetPlaybackState() == eChannelPlaybackState_Paused)
                            channel.Resume(0.0);
                    } } });
            AM_EXPECT(outcome.error.empty());

            // The end is seen on the next frame, and its events fire on the one after.
            AM_EXPECT_EQ(1, ends.count);
            AM_EXPECT_EQ(1, stops.count);
            AM_EXPECT(ends.clock >= end + delay);
            AM_EXPECT(ends.clock <= end + delay + 2 * kFrame + 512);
        }
    };

    AM_REGISTER_TEST(fidelity_engine, demoted_sound_is_not_ended_by_its_old_voice);
} // namespace SparkyStudios::Audio::Amplitude::Tests
