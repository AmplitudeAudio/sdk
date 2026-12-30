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

    namespace
    {
        Channel PlayAt(AmReal32 distance, const char* sound = kAttenuatedSoundName)
        {
            return amEngine->Play(amEngine->GetSoundHandle(sound), At(distance));
        }

        /// Whether the channel has a voice, or had one that is not gone yet.
        bool HasVoice(const Channel& channel)
        {
            return !channel.GetState()->GetRealChannel().GetMixerLayerIds().empty();
        }
    } // namespace

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, started_out_of_range_is_virtual_on_the_first_frame)
    {
    public:
        void Run() override
        {
            for (const char* sound : { kAttenuatedSoundName, kStreamedAttenuatedSoundName })
                Check(
                    [sound]()
                    {
                        return PlayAt(kFar, sound);
                    },
                    1);

            Check(
                []()
                {
                    return amEngine->Play(amEngine->GetCollectionHandle(kAttenuatedCollectionName), At(kFar));
                },
                1);
            Check(
                []()
                {
                    amEngine->GetSwitchHandle(kSwitchName)->SetState(AmString(kFirstSwitchStateName));
                    return amEngine->Play(amEngine->GetSwitchContainerHandle(kAttenuatedSwitchContainerName), At(kFar));
                },
                2);
        }

    private:
        void Check(const std::function<Channel()>& play, std::size_t layers)
        {
            Channel channel;
            AmUInt64 start = 0;
            StopRecord begins;
            StopRecord ends;
            StopRecord stops;

            const auto checkFrames = [&](const std::vector<AmUInt64>& frames)
            {
                AM_EXPECT_EQ(layers, frames.size());
                for (const AmUInt64 frame : frames)
                    AM_EXPECT(IsNear(frame, amEngine->GetAudioClock() - start));
            };

            std::vector<TimedAction> actions{ { kFrame, "play",
                                                [&]()
                                                {
                                                    channel = play();
                                                    AM_EXPECT(channel.GetState()->IsReal());
                                                    ListenTo(channel, ends, stops);
                                                    channel.On(eChannelEvent_Begin, &RecordStop, &begins);
                                                    start = amEngine->GetAudioClock();
                                                } },
                                              { 20 * kFrame, "come close",
                                                [&]()
                                                {
                                                    AM_EXPECT_EQ(1, begins.count);
                                                    checkFrames(VirtualFrames(channel));
                                                    channel.SetLocation(At(kNear));
                                                } },
                                              { 26 * kFrame, "check", [&]()
                                                {
                                                    AM_EXPECT(IsPromoted(channel));
                                                    checkFrames(VoiceFrames(channel));
                                                    AM_EXPECT_EQ(1, begins.count);
                                                    AM_EXPECT_EQ(0, ends.count);
                                                    AM_EXPECT_EQ(0, stops.count);
                                                } } };

            // From the very next frame on.
            for (std::uint64_t frame = 2; frame < 20; ++frame)
                actions.push_back(
                    { frame * kFrame, "check", [&]()
                      {
                          AM_EXPECT(IsVirtual(channel));
                          AM_EXPECT_NOT(HasVoice(channel));
                      } });

            const RenderOutcome outcome = Render(kDefaultAssetsPath, SmallBlocks(30 * kFrame), actions);
            AM_EXPECT(outcome.error.empty());
        }
    };

    AM_REGISTER_TEST(fidelity_engine, started_out_of_range_is_virtual_on_the_first_frame);

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, moved_into_range_before_its_start_stays_real)
    {
    public:
        void Run() override
        {
            Channel moved;
            Channel approached;
            const auto check = [&]()
            {
                for (const Channel& channel : { moved, approached })
                {
                    AM_EXPECT(IsPromoted(channel));
                    AM_EXPECT_EQ(static_cast<std::size_t>(1), VoiceFrames(channel).size());
                }
            };

            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(12 * kFrame),
                { { kFrame, "play, then move",
                    [&]()
                    {
                        moved = PlayAt(2.0f * kFar);
                        approached = PlayAt(kFar);

                        // Both are near the listener once it moved too.
                        moved.SetLocation(At(kFar + kNear));
                        amEngine->GetListener(1).SetLocation(At(kFar));
                    } },
                  { 2 * kFrame, "check", check },
                  { 10 * kFrame, "check", check } });
            AM_EXPECT(outcome.error.empty());
        }
    };

    AM_REGISTER_TEST(fidelity_engine, moved_into_range_before_its_start_stays_real);

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, started_out_of_range_with_a_full_virtual_pool_is_real)
    {
    public:
        void Run() override
        {
            Channel channel;
            std::vector<Channel> others;
            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(45 * kFrame),
                { { kFrame, "play, and take every other channel",
                    [&]()
                    {
                        // As quiet as the first one: none of them takes its real channel.
                        channel = PlayAt(kFar);
                        others = PlayMany(kRealChannelCount - 1 + kVirtualChannelCount, 0.0f);
                        AM_EXPECT(others.back().Valid());
                    } },
                  { 4 * kFrame, "check, then free a virtual channel",
                    [&]()
                    {
                        AM_EXPECT(IsPromoted(channel));
                        AM_EXPECT_EQ(static_cast<std::size_t>(1), VoiceFrames(channel).size());
                        others.back().Stop(0.0);
                    } },
                  { 20 * kFrame, "it had half a second to get one",
                    [&]()
                    {
                        AM_EXPECT(channel.GetState()->IsReal());
                    } },
                  { 40 * kFrame, "check", [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                    } } });
            AM_EXPECT(outcome.error.empty());
        }
    };

    AM_REGISTER_TEST(fidelity_engine, started_out_of_range_with_a_full_virtual_pool_is_real);

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, played_out_of_range_while_the_engine_is_paused_starts_no_voice)
    {
    public:
        void Run() override
        {
            Channel far;
            Channel near;
            std::vector<TimedAction> actions{ { kFrame, "play while paused",
                                                [&]()
                                                {
                                                    amEngine->Pause(true);
                                                    far = PlayAt(kFar);
                                                    near = PlayAt(kNear);
                                                } },
                                              { 5 * kFrame, "resume", [&]()
                                                {
                                                    AM_EXPECT_NOT(far.GetState()->IsReal());
                                                    amEngine->Pause(false);
                                                } } };
            for (std::uint64_t frame = 6; frame < 12; ++frame)
                actions.push_back(
                    { frame * kFrame, "check", [&]()
                      {
                          AM_EXPECT(IsVirtual(far));
                          AM_EXPECT_NOT(HasVoice(far));
                          AM_EXPECT(IsPromoted(near));
                      } });

            const RenderOutcome outcome = Render(kDefaultAssetsPath, SmallBlocks(14 * kFrame), actions);
            AM_EXPECT(outcome.error.empty());
        }
    };

    AM_REGISTER_TEST(fidelity_engine, played_out_of_range_while_the_engine_is_paused_starts_no_voice);

    // Its files are not loaded when it starts: the play fails, wherever it is.
    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, played_out_of_range_before_its_files_are_loaded_fails)
    {
    public:
        void Run() override
        {
            Check(kNear);
            Check(kFar);
        }

    private:
        void Check(AmReal32 distance)
        {
            Channel channel;
            std::size_t freeRealChannels = 0;
            const auto countFree = []()
            {
                std::size_t count = 0;
                for (auto& free : amEngine->GetState()->real_channel_free_list)
                {
                    AM_UNUSED(free);
                    ++count;
                }

                return count;
            };

            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(6 * kFrame),
                { { kFrame, "load the bank again, and play",
                    [&]()
                    {
                        freeRealChannels = countFree();
                        amEngine->UnloadSoundBank(AM_OS_STRING("fidelity.ambank"));
                        AM_EXPECT(amEngine->LoadSoundBank(AM_OS_STRING("fidelity.ambank")));
                        channel = PlayAt(distance);
                        AM_EXPECT(channel.Valid());
                        AM_EXPECT_NOT(channel.GetState()->CanVirtualize());
                    } },
                  { 2 * kFrame, "check", [&]()
                    {
                        // It went back to the list it came from, on the first frame.
                        AM_EXPECT(channel.GetState()->IsReal());
                        AM_EXPECT_NOT(channel.GetState()->IsAlive());
                        AM_EXPECT_EQ(freeRealChannels, countFree());
                    } } });
            AM_EXPECT(outcome.error.empty());
        }
    };

    AM_REGISTER_TEST(fidelity_engine, played_out_of_range_before_its_files_are_loaded_fails);

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, stopped_or_paused_before_an_out_of_range_start)
    {
    public:
        void Run() override
        {
            Channel stopped;
            Channel paused;
            StopRecord ends;
            StopRecord stops;
            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(12 * kFrame),
                { { kFrame, "play, then stop and pause",
                    [&]()
                    {
                        stopped = PlayAt(kFar);
                        ListenTo(stopped, ends, stops);
                        stopped.Stop(0.0);

                        paused = PlayAt(kFar);
                        paused.Pause(0.0);
                    } },
                  { 4 * kFrame, "check, then resume",
                    [&]()
                    {
                        AM_EXPECT_EQ(0, ends.count);
                        AM_EXPECT_EQ(1, stops.count);

                        // A paused channel keeps its real channel.
                        AM_EXPECT(paused.GetPlaybackState() == eChannelPlaybackState_Paused);
                        AM_EXPECT(paused.GetState()->IsReal());
                        AM_EXPECT_NOT(HasVoice(paused));
                        paused.Resume(0.0);
                    } },
                  { 8 * kFrame, "check", [&]()
                    {
                        AM_EXPECT(paused.Playing());
                    } } });
            AM_EXPECT(outcome.error.empty());
        }
    };

    AM_REGISTER_TEST(fidelity_engine, stopped_or_paused_before_an_out_of_range_start);
} // namespace SparkyStudios::Audio::Amplitude::Tests
