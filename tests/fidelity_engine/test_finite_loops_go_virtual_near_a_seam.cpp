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
#include <vector>

#include "EngineRenderUtils.h"
#include "PureUnitTestCase.h"
#include "TestRegistry.h"
#include "VirtualLayerTestUtils.h"

namespace SparkyStudios::Audio::Amplitude::Tests
{
    using namespace SparkyStudios::Audio::Amplitude::Fidelity;

    // A voice reads its next pass a bit before it is heard, and the game learns about it a bit after.
    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, finite_loops_go_virtual_near_a_seam)
    {
    public:
        void Run() override
        {
            // Frames between the demotion and the seam: the release fade ends right before it, or the demotion is around it.
            for (const std::int64_t untilSeam : { 484, 100, 4, 1, -120 })
                for (const bool dispatched : { false, true })
                    Check(untilSeam, dispatched);
        }

    private:
        void Check(std::int64_t untilSeam, bool dispatched)
        {
            constexpr AmUInt64 kDemotion = 60 * 256;
            constexpr AmUInt64 kPasses = 3;

            const AmUInt64 start = kDemotion + untilSeam - kToneFrames;
            const AmUInt64 end = start + kPasses * kToneFrames;

            const auto endsOnTime = [end](const Channel& channel)
            {
                const std::vector<VirtualLayer>& layers = channel.GetState()->GetVirtualLayers();
                const AmUInt64 clock = layers.size() == 1 ? layers.front().cursor.EndClock() : 0;
                return clock + 4 >= end && clock <= end + 4;
            };

            Channel channel;
            Channel thief;

            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(8 * kFrame),
                { { kFrame, "play",
                    [&]()
                    {
                        channel = amEngine->Play(amEngine->GetSoundHandle(kLoopedToneName), kVector3Zero, 1.0f);
                        AM_EXPECT(channel.ScheduleStart(start));
                        AM_UNUSED(PlayMany(kRealChannelCount - 1, 1.0f));
                    } },
                  { 3 * kFrame, "play a sound without a real channel",
                    [&]()
                    {
                        thief = PlayMany(1, 0.1f).front();
                    } },
                  { 6 * kFrame, "demote", [&]()
                    {
                        AM_EXPECT(IsPromoted(channel));
                        AM_EXPECT(IsVirtual(thief));

                        AmplimixImpl* mixer = static_cast<EngineImpl*>(amEngine)->GetMixer();
                        const auto mixUntil = [mixer](AmUInt64 clock)
                        {
                            AudioBuffer* out = nullptr;
                            while (mixer->GetAudioClock() < clock)
                                mixer->Mix(&out, 256);
                        };

                        mixUntil(kDemotion);
                        AM_EXPECT_EQ(kDemotion, mixer->GetAudioClock());
                        if (dispatched)
                            mixer->DispatchVoiceEvents();

                        thief.GetState()->Devirtualize(channel.GetState());
                        AM_EXPECT(IsVirtual(channel));
                        AM_EXPECT(endsOnTime(channel));

                        // The voice tells where it was at the end of its fade.
                        mixer->FlushVoiceCommands();
                        mixUntil(kDemotion + 4 * 256);
                        mixer->DispatchVoiceEvents();
                        AM_EXPECT(channel.GetState()->GetVirtualLayers().front().cursor.GetAnchorClock() > kDemotion);
                        AM_EXPECT(endsOnTime(channel));
                    } } });
            AM_EXPECT(outcome.error.empty());
        }
    };

    AM_REGISTER_TEST(fidelity_engine, finite_loops_go_virtual_near_a_seam);
} // namespace SparkyStudios::Audio::Amplitude::Tests
