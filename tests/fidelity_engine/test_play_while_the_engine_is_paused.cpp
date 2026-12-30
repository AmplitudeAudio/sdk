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

    namespace
    {
        Channel PlayAt(AmReal32 distance)
        {
            return amEngine->Play(amEngine->GetSoundHandle(kAttenuatedSoundName), At(distance));
        }

        bool HasVoice(const Channel& channel)
        {
            return !channel.GetState()->GetRealChannel().GetMixerLayerIds().empty();
        }

        /// Takes every virtual channel with sounds that are out of range, which leaves the real ones free. They take a real channel
        /// each until the next frame: this needs two of them.
        std::vector<TimedAction> FillVirtualChannels(std::vector<Channel>& culled)
        {
            const auto play = [&culled]()
            {
                for (int i = 0; i < kVirtualChannelCount / 2; ++i)
                    culled.push_back(PlayAt(kFar));
            };

            return { { kFrame, "play out of range", play }, { 2 * kFrame, "play out of range", play } };
        }
    } // namespace

    // The culled sounds took the virtual channels and freed the real ones.
    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, play_while_paused_takes_a_real_channel_before_evicting)
    {
    public:
        void Run() override
        {
            // A full callback queue starts the sounds from Play() when the engine is not paused.
            for (const bool isQueueFull : { false, true })
                Check(isQueueFull);
        }

    private:
        void Check(bool isQueueFull)
        {
            std::vector<Channel> culled;
            Channel audible;
            Channel quiet;
            Channel resumed;

            std::vector<TimedAction> actions = FillVirtualChannels(culled);
            actions.push_back(
                { 5 * kFrame, "play while paused", [&]()
                  {
                      AM_EXPECT(amEngine->GetState()->virtual_channel_free_list.empty());
                      AM_EXPECT_NOT(amEngine->GetState()->real_channel_free_list.empty());

                      amEngine->Pause(true);
                      while (isQueueFull &&
                             amEngine->OnNextFrame(
                                 [](AmTime)
                                 {
                                 }))
                      {
                      }

                      // As quiet as the culled ones: it can evict none of them.
                      quiet = PlayAt(kFar);
                      audible = PlayAt(kNear);
                      resumed = PlayAt(kNear);
                      resumed.Pause(0.0);
                      resumed.Resume(0.0);

                      AM_EXPECT(quiet.Valid());
                      for (const Channel& channel : { audible, resumed })
                      {
                          AM_EXPECT(channel.Valid());
                          AM_EXPECT(channel.GetState()->IsReal());
                          AM_EXPECT_NOT(HasVoice(channel));
                      }
                  } });
            actions.push_back(
                { 10 * kFrame, "resume", [&]()
                  {
                      AM_EXPECT_NOT(HasVoice(audible));
                      AM_EXPECT_NOT(HasVoice(resumed));
                      amEngine->Pause(false);
                  } });
            actions.push_back(
                { 14 * kFrame, "check", [&]()
                  {
                      for (const Channel& channel : { audible, resumed })
                      {
                          AM_EXPECT(channel.Playing());
                          AM_EXPECT(IsPromoted(channel));
                          AM_EXPECT_EQ(static_cast<std::size_t>(1), VoiceFrames(channel).size());
                      }

                      // None of the others made way for them.
                      AM_EXPECT_EQ(static_cast<std::size_t>(kVirtualChannelCount), culled.size());
                      for (const Channel& channel : culled)
                      {
                          AM_EXPECT(channel.Playing());
                          AM_EXPECT(IsVirtual(channel));
                      }
                  } });

            const RenderOutcome outcome = Render(kDefaultAssetsPath, SmallBlocks(16 * kFrame), actions);
            AM_EXPECT(outcome.error.empty());
            AM_EXPECT_EQ(0.0f, PeakBetween(outcome, 0, 10 * kFrame));
            AM_EXPECT(PeakBetween(outcome, 12 * kFrame, 16 * kFrame) > 0.1f);
        }
    };

    AM_REGISTER_TEST(fidelity_engine, play_while_paused_takes_a_real_channel_before_evicting);

    // Paused before its start, then resumed while the engine is paused: it starts with the engine.
    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, resume_before_the_start_while_the_engine_is_paused_starts_no_voice)
    {
    public:
        void Run() override
        {
            Channel channel;
            StopRecord begins;
            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(14 * kFrame),
                { { kFrame, "play, then pause",
                    [&]()
                    {
                        channel = PlayAt(kNear);
                        channel.On(eChannelEvent_Begin, &RecordStop, &begins);
                        channel.Pause(0.0);
                    } },
                  { 3 * kFrame, "resume while the engine is paused",
                    [&]()
                    {
                        amEngine->Pause(true);
                        channel.Resume(0.0);
                        AM_EXPECT(channel.GetState()->IsReal());
                        AM_EXPECT_NOT(HasVoice(channel));
                    } },
                  { 6 * kFrame, "resume the engine",
                    [&]()
                    {
                        AM_EXPECT_NOT(HasVoice(channel));
                        amEngine->Pause(false);
                    } },
                  { 10 * kFrame, "check", [&]()
                    {
                        AM_EXPECT(channel.Playing());
                        AM_EXPECT(IsPromoted(channel));
                        AM_EXPECT_EQ(1, begins.count);
                    } } });
            AM_EXPECT(outcome.error.empty());
        }
    };

    AM_REGISTER_TEST(fidelity_engine, resume_before_the_start_while_the_engine_is_paused_starts_no_voice);
} // namespace SparkyStudios::Audio::Amplitude::Tests
