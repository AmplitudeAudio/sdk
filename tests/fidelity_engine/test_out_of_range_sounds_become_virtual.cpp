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

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <functional>
#include <vector>

#include <Mixer/Pipeline.h>

#include "EngineRenderUtils.h"
#include "PureUnitTestCase.h"
#include "TestRegistry.h"
#include "VirtualLayerTestUtils.h"

namespace SparkyStudios::Audio::Amplitude::Tests
{
    using namespace SparkyStudios::Audio::Amplitude::Fidelity;

    namespace
    {
        /// When the sounds are moved away, and when they are surely virtual: the engine waits 30 frames.
        constexpr std::uint64_t kLeaves = 5 * kFrame;
        constexpr std::uint64_t kCulled = 41 * kFrame;

        Channel PlayAttenuated(AmReal32 gain = 1.0f, const char* sound = kAttenuatedSoundName)
        {
            return amEngine->Play(amEngine->GetSoundHandle(sound), At(kNear), gain);
        }

        /// The same action on each frame of the game, from one sample to another.
        void OnEachFrame(std::vector<TimedAction>& actions, std::uint64_t from, std::uint64_t to, const std::function<void()>& run)
        {
            for (std::uint64_t sample = from; sample <= to; sample += kFrame)
                actions.push_back({ sample, "each frame", run });
        }

        /// The largest difference between two samples in a row of the first output channel.
        float MaxStep(const RenderOutcome& outcome, std::size_t from, std::size_t to)
        {
            float step = 0.0f;
            if (!outcome.capture.channels.empty())
            {
                const auto& samples = outcome.capture.channels[0];
                for (std::size_t i = from + 1; i < std::min(to, samples.size()); ++i)
                    step = std::max(step, std::abs(samples[i] - samples[i - 1]));
            }

            return step;
        }
    } // namespace

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, culled_after_half_a_second)
    {
    public:
        void Run() override
        {
            Channel channel;
            std::vector<Channel> others;
            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(45 * kFrame),
                { { kFrame, "play",
                    [&]()
                    {
                        channel = PlayAttenuated();
                    } },
                  { kLeaves, "leave",
                    [&]()
                    {
                        channel.SetLocation(At(kFar));
                    } },
                  { kLeaves + 24 * kFrame, "after 0.4 s",
                    [&]()
                    {
                        AM_EXPECT(channel.GetState()->IsReal());
                    } },
                  { kLeaves + 36 * kFrame, "after 0.6 s",
                    [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                        others = FillRealChannels(1.0f);
                    } },
                  { kLeaves + 38 * kFrame, "its real channel is free", [&]()
                    {
                        for (const Channel& other : others)
                            AM_EXPECT(other.GetState()->IsReal());

                        AM_EXPECT(IsVirtual(channel));
                    } } });
            AM_EXPECT(outcome.error.empty());
        }
    };

    AM_REGISTER_TEST(fidelity_engine, culled_after_half_a_second);

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, restored_within_the_margin)
    {
    public:
        void Run() override
        {
            // The streams of these renders are filled as they are read: a streamed sound does not come back later than another.
            const AmUInt64 inMemory = Check(kAttenuatedSoundName);
            const AmUInt64 streamed = Check(kStreamedAttenuatedSoundName);
            AM_EXPECT(inMemory > 0);
            AM_EXPECT_EQ(inMemory, streamed);
        }

    private:
        /// Returns the source frame the voice is at in the end.
        AmUInt64 Check(const char* sound)
        {
            Channel channel;
            AmUInt64 frame = 0;
            AmUInt64 start = 0;
            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(56 * kFrame),
                { { kFrame, "play",
                    [&]()
                    {
                        channel = PlayAttenuated(1.0f, sound);
                        start = amEngine->GetAudioClock();
                    } },
                  { kLeaves, "leave",
                    [&]()
                    {
                        channel.SetLocation(At(kFar));
                    } },
                  { kCulled, "come back, not close enough",
                    [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                        channel.SetLocation(At(120.0f));
                    } },
                  { kCulled + 5 * kFrame, "come close enough",
                    [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                        channel.SetLocation(At(109.0f));
                    } },
                  { kCulled + 10 * kFrame, "check", [&]()
                    {
                        AM_EXPECT(IsPromoted(channel));
                        const std::vector<AmUInt64> frames = VoiceFrames(channel);
                        AM_EXPECT_EQ(static_cast<std::size_t>(1), frames.size());
                        if (frames.size() == 1)
                            frame = frames[0];

                        AM_EXPECT(IsNear(frame, amEngine->GetAudioClock() - start));
                    } } });
            AM_EXPECT(outcome.error.empty());
            return frame;
        }
    };

    AM_REGISTER_TEST(fidelity_engine, restored_within_the_margin);

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, boundary_jitter_never_culls)
    {
    public:
        void Run() override
        {
            Channel channel;
            std::vector<AmUInt32> voices;
            bool isFar = false;

            std::vector<TimedAction> actions{ { kFrame, "play",
                                                [&]()
                                                {
                                                    channel = PlayAttenuated();
                                                } },
                                              { 3 * kFrame, "note its voice", [&]()
                                                {
                                                    voices = channel.GetState()->GetRealChannel().GetMixerLayerIds();
                                                } } };
            for (int i = 0; i < 10; ++i)
                actions.push_back(
                    { kLeaves + i * 18 * kFrame, "cross the boundary", [&]()
                      {
                          isFar = !isFar;
                          channel.SetLocation(At(isFar ? kFar : kNear));
                      } });

            // The same voice all along: it did not restart either.
            OnEachFrame(
                actions, kLeaves, kLeaves + 180 * kFrame,
                [&]()
                {
                    AM_EXPECT(channel.GetState()->IsReal());
                    AM_EXPECT(channel.GetState()->GetRealChannel().GetMixerLayerIds() == voices);
                });

            const RenderOutcome outcome = Render(kDefaultAssetsPath, SmallBlocks(kLeaves + 182 * kFrame), actions);
            AM_EXPECT(outcome.error.empty());
            AM_EXPECT_EQ(static_cast<std::size_t>(1), voices.size());
        }
    };

    AM_REGISTER_TEST(fidelity_engine, boundary_jitter_never_culls);

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, culled_channel_takes_no_free_real_channel)
    {
    public:
        void Run() override
        {
            Channel channel;
            std::vector<TimedAction> actions{ { kFrame, "play",
                                                [&]()
                                                {
                                                    channel = PlayAttenuated();
                                                } },
                                              { kLeaves, "leave", [&]()
                                                {
                                                    channel.SetLocation(At(kFar));
                                                } } };
            OnEachFrame(
                actions, kCulled, kCulled + 30 * kFrame,
                [&]()
                {
                    AM_EXPECT(IsVirtual(channel));
                });

            const RenderOutcome outcome = Render(kDefaultAssetsPath, SmallBlocks(kCulled + 32 * kFrame), actions);
            AM_EXPECT(outcome.error.empty());
        }
    };

    AM_REGISTER_TEST(fidelity_engine, culled_channel_takes_no_free_real_channel);

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, one_instance_in_range_keeps_the_channel_real)
    {
    public:
        void Run() override
        {
            Check(eChannelInstanceMode_Blended);
            Check(eChannelInstanceMode_Separate);
        }

    private:
        void Check(eChannelInstanceMode mode)
        {
            Channel channel;
            ChannelInstance moving;
            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(kCulled + 45 * kFrame),
                { { kFrame, "play",
                    [&]()
                    {
                        channel = PlayAttenuated();
                        channel.EnableInstancing(mode);
                        moving = channel.AddInstance(At(kNear));
                        AM_UNUSED(channel.AddInstance(At(kFar)));

                        // Its own location does not count.
                        channel.SetLocation(At(kFar));
                    } },
                  { kCulled, "move the last one away",
                    [&]()
                    {
                        AM_EXPECT(channel.GetState()->IsReal());
                        moving.SetLocation(At(kFar));
                    } },
                  { kCulled + 36 * kFrame, "bring it back",
                    [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                        moving.SetLocation(At(kNear));
                    } },
                  { kCulled + 40 * kFrame, "check", [&]()
                    {
                        AM_EXPECT(IsPromoted(channel));
                    } } });
            AM_EXPECT(outcome.error.empty());
        }
    };

    AM_REGISTER_TEST(fidelity_engine, one_instance_in_range_keeps_the_channel_real);

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, paused_fading_and_full_virtual_pool_stay_real)
    {
    public:
        void Run() override
        {
            CheckPausedAndFading();
            CheckFullPool();
        }

    private:
        void CheckPausedAndFading()
        {
            Channel paused;
            Channel fadingIn;
            Channel fadingOut;
            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(kCulled + 3 * kFrame),
                { { kFrame, "play",
                    [&]()
                    {
                        paused = PlayAttenuated();
                        fadingIn = PlayAttenuated();
                        fadingOut = PlayAttenuated();
                    } },
                  { 3 * kFrame, "pause",
                    [&]()
                    {
                        paused.Pause(0.0);
                        fadingIn.Pause(0.0);
                    } },
                  { kLeaves, "fade and leave",
                    [&]()
                    {
                        fadingIn.Resume(3000.0);
                        fadingOut.Stop(3000.0);
                        for (const Channel& channel : { paused, fadingIn, fadingOut })
                            channel.SetLocation(At(kFar));
                    } },
                  { kCulled, "check", [&]()
                    {
                        AM_EXPECT(paused.GetPlaybackState() == eChannelPlaybackState_Paused);
                        AM_EXPECT(fadingIn.GetPlaybackState() == eChannelPlaybackState_FadingIn);
                        AM_EXPECT(fadingOut.GetPlaybackState() == eChannelPlaybackState_FadingOut);
                        for (const Channel& channel : { paused, fadingIn, fadingOut })
                            AM_EXPECT(channel.GetState()->IsReal());
                    } } });
            AM_EXPECT(outcome.error.empty());
        }

        void CheckFullPool()
        {
            Channel channel;
            std::vector<Channel> others;
            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(kCulled + 6 * kFrame),
                { { kFrame, "play, and take every other channel",
                    [&]()
                    {
                        channel = PlayAttenuated();

                        // Played after it, and as quiet as it will be: none of them takes its real channel.
                        others = PlayMany(kRealChannelCount - 1 + kVirtualChannelCount, 0.0f);
                        AM_EXPECT(others.back().Valid());
                        AM_EXPECT_NOT(others.back().GetState()->IsReal());
                    } },
                  { kLeaves, "leave",
                    [&]()
                    {
                        channel.SetLocation(At(kFar));
                    } },
                  { kCulled, "free a virtual channel",
                    [&]()
                    {
                        AM_EXPECT(channel.GetState()->IsReal());
                        others.back().Stop(0.0);
                    } },
                  { kCulled + 4 * kFrame, "check", [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                    } } });
            AM_EXPECT(outcome.error.empty());
        }
    };

    AM_REGISTER_TEST(fidelity_engine, paused_fading_and_full_virtual_pool_stay_real);

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, stop_and_pause_on_the_cull_frame_win)
    {
    public:
        void Run() override
        {
            // Around the frame of the cull, before the engine updates it.
            for (std::uint64_t frame = 28; frame <= 33; ++frame)
            {
                for (const bool pauses : { false, true })
                {
                    Check(kLeaves + frame * kFrame, pauses, false, false);
                    Check(kLeaves + frame * kFrame, pauses, false, true);
                }
            }

            for (const bool pauses : { false, true })
            {
                Check(kCulled, pauses, true, false);
                Check(kCulled, pauses, true, true);
            }
        }

    private:
        /// A scheduled command is given when the sound leaves, for the clock to reach it at @p commandSample.
        void Check(std::uint64_t commandSample, bool pauses, bool comesBack, bool isScheduled)
        {
            Channel channel;
            const auto command = [&](AmUInt64 clock)
            {
                if (pauses)
                    channel.Pause(0.0, clock);
                else
                    channel.Stop(0.0, clock);
            };

            StopRecord ends;
            StopRecord stops;
            StopRecord pausedEvents;
            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(commandSample + 20 * kFrame),
                { { kFrame, "play",
                    [&]()
                    {
                        channel = PlayAttenuated();
                        ListenTo(channel, ends, stops);
                        channel.On(eChannelEvent_Pause, &RecordStop, &pausedEvents);
                    } },
                  { kLeaves, "leave",
                    [&]()
                    {
                        channel.SetLocation(At(kFar));
                        if (isScheduled)
                            command(amEngine->GetAudioClock() + commandSample - kLeaves);
                    } },
                  { commandSample, "command",
                    [&]()
                    {
                        if (comesBack)
                        {
                            AM_EXPECT(IsVirtual(channel));
                            channel.SetLocation(At(kNear));
                        }

                        if (!isScheduled)
                            command(kVoiceAsap);
                    } },
                  { commandSample + 15 * kFrame, "check", [&]()
                    {
                        if (pauses)
                            AM_EXPECT(channel.GetPlaybackState() == eChannelPlaybackState_Paused);

                        AM_EXPECT_EQ(0, ends.count);
                        AM_EXPECT_EQ(pauses ? 0 : 1, stops.count);
                        AM_EXPECT_EQ(pauses ? 1 : 0, pausedEvents.count);
                    } } });
            AM_EXPECT(outcome.error.empty());
        }
    };

    AM_REGISTER_TEST(fidelity_engine, stop_and_pause_on_the_cull_frame_win);

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, culled_collection_and_switch_container_resume)
    {
    public:
        void Run() override
        {
            Check(true, 1);
            Check(false, 2);
        }

    private:
        void Check(bool isCollection, std::size_t layers)
        {
            Channel channel;
            StopRecord ends;
            StopRecord stops;
            AmUInt64 start = 0;
            std::vector<AmSoundID> sounds;

            const auto checkFrames = [&](const std::vector<AmUInt64>& frames)
            {
                AM_EXPECT_EQ(layers, frames.size());
                for (const AmUInt64 frame : frames)
                    AM_EXPECT(IsNear(frame, (amEngine->GetAudioClock() - start) % kLoopFrames));
            };

            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(kCulled + 12 * kFrame),
                { { kFrame, "play",
                    [&]()
                    {
                        amEngine->GetSwitchHandle(kSwitchName)->SetState(AmString(kFirstSwitchStateName));
                        channel = isCollection
                            ? amEngine->Play(amEngine->GetCollectionHandle(kAttenuatedCollectionName), At(kNear))
                            : amEngine->Play(amEngine->GetSwitchContainerHandle(kAttenuatedSwitchContainerName), At(kNear));
                        ListenTo(channel, ends, stops);
                        start = amEngine->GetAudioClock();
                    } },
                  { kLeaves, "leave",
                    [&]()
                    {
                        sounds = VoiceSounds(channel);
                        channel.SetLocation(At(kFar));
                    } },
                  { kCulled, "check, then come back",
                    [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                        checkFrames(VirtualFrames(channel));
                        channel.SetLocation(At(kNear));
                    } },
                  { kCulled + 6 * kFrame, "check once restored", [&]()
                    {
                        AM_EXPECT(IsPromoted(channel));
                        checkFrames(VoiceFrames(channel));

                        std::vector<AmSoundID> restored = VoiceSounds(channel);
                        std::ranges::sort(restored);
                        std::ranges::sort(sounds);
                        AM_EXPECT_EQ(layers, sounds.size());
                        AM_EXPECT(restored == sounds);
                        AM_EXPECT_EQ(0, ends.count);
                        AM_EXPECT_EQ(0, stops.count);
                    } } });
            AM_EXPECT(outcome.error.empty());
        }
    };

    AM_REGISTER_TEST(fidelity_engine, culled_collection_and_switch_container_resume);

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, promotion_adds_no_click)
    {
    public:
        void Run() override
        {
            Check(kAttenuatedSoundName);
            Check(kStreamedAttenuatedSoundName);
        }

    private:
        void Check(const char* sound)
        {
            Channel channel;
            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(kCulled + 15 * kFrame),
                { { kFrame, "play",
                    [&]()
                    {
                        channel = PlayAttenuated(1.0f, sound);
                    } },
                  { kLeaves, "leave",
                    [&]()
                    {
                        channel.SetLocation(At(kFar));
                    } },
                  { kCulled, "come back",
                    [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                        channel.SetLocation(At(kNear));
                    } },
                  { kCulled + 10 * kFrame, "check", [&]()
                    {
                        AM_EXPECT(IsPromoted(channel));
                    } } });
            AM_EXPECT(outcome.error.empty());

            const float steady = MaxStep(outcome, 3 * kFrame, 5 * kFrame);
            AM_EXPECT(steady > 0.0f);
            AM_EXPECT_EQ(0.0f, PeakBetween(outcome, kCulled - 10 * kFrame, kCulled));
            AM_EXPECT(PeakBetween(outcome, kCulled + 5 * kFrame, kCulled + 15 * kFrame) > 0.0f);
            AM_EXPECT(MaxStep(outcome, kCulled, kCulled + 15 * kFrame) <= 2.0f * steady);
        }
    };

    AM_REGISTER_TEST(fidelity_engine, promotion_adds_no_click);

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, promotion_allocates_nothing_on_the_audio_thread)
    {
    public:
        void Run() override
        {
#if !defined(AM_NO_MEMORY_STATS)
            const auto allocations = []()
            {
                AmUInt64 total = 0;
                for (AmUInt32 k = 0; k < eMemoryPoolKind_COUNT; ++k)
                    total += amMemory->GetStats(static_cast<eMemoryPoolKind>(k)).allocCount.load();
                return total;
            };

            Channel channel;
            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(kCulled + 3 * kFrame),
                { { kFrame, "play",
                    [&]()
                    {
                        channel = PlayAttenuated();
                    } },
                  { kLeaves, "leave",
                    [&]()
                    {
                        channel.SetLocation(At(kFar));
                    } },
                  { kCulled,
                    "come back",
                    [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                        channel.SetLocation(At(kNear));
                        amEngine->AdvanceFrame(1000.0 / 60.0);
                        AM_EXPECT(IsPromoted(channel));

                        // Only what the audio thread does: the first blocks of the voice, its fade-in included.
                        const AmUInt64 before = allocations();
                        for (int i = 0; i < 20; ++i)
                        {
                            AudioBuffer* out = nullptr;
                            AM_UNUSED(amEngine->GetMixer()->Mix(&out, 256));
                        }

                        AM_EXPECT_EQ(before, allocations());
                    } } });
            AM_EXPECT(outcome.error.empty());
#else
            AM_EXPECT(false);
#endif
        }
    };

    AM_REGISTER_TEST(fidelity_engine, promotion_allocates_nothing_on_the_audio_thread);

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, culled_channel_keeps_ducking)
    {
    public:
        void Run() override
        {
            Channel channel;
            const auto duckedGain = []()
            {
                return amEngine->FindBus("ducked").GetFinalGain();
            };

            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(kCulled + 25 * kFrame),
                { { kFrame, "play",
                    [&]()
                    {
                        AM_EXPECT_EQ(1.0f, duckedGain());
                        channel = PlayAttenuated();
                    } },
                  { kLeaves, "leave",
                    [&]()
                    {
                        AM_EXPECT_EQ(0.25f, duckedGain());
                        channel.SetLocation(At(kFar));
                    } },
                  { kCulled + 10 * kFrame, "check, then stop",
                    [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                        AM_EXPECT_EQ(0.25f, duckedGain());
                        channel.Stop(0.0);
                    } },
                  { kCulled + 20 * kFrame, "check once stopped", [&]()
                    {
                        AM_EXPECT_EQ(1.0f, duckedGain());
                    } } });
            AM_EXPECT(outcome.error.empty());
        }
    };

    AM_REGISTER_TEST(fidelity_engine, culled_channel_keeps_ducking);

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, virtual_out_of_range_channel_is_marked_culled)
    {
    public:
        void Run() override
        {
            Channel channel;
            std::vector<Channel> fillers;
            std::vector<TimedAction> actions{ { kFrame, "play",
                                                [&]()
                                                {
                                                    channel = PlayAttenuated(0.5f);
                                                } },
                                              { 3 * kFrame, "steal its real channel",
                                                [&]()
                                                {
                                                    fillers = FillRealChannels(1.0f);
                                                } },
                                              { 6 * kFrame, "leave, and free the real channels at once",
                                                [&]()
                                                {
                                                    AM_EXPECT(IsVirtual(channel));
                                                    channel.SetLocation(At(kFar));
                                                    StopAll(fillers);
                                                } },
                                              { 38 * kFrame, "come back",
                                                [&]()
                                                {
                                                    channel.SetLocation(At(kNear));
                                                } },
                                              { 42 * kFrame, "check", [&]()
                                                {
                                                    AM_EXPECT(IsPromoted(channel));
                                                } } };
            OnEachFrame(
                actions, 7 * kFrame, 37 * kFrame,
                [&]()
                {
                    AM_EXPECT(IsVirtual(channel));
                });

            const RenderOutcome outcome = Render(kDefaultAssetsPath, SmallBlocks(44 * kFrame), actions);
            AM_EXPECT(outcome.error.empty());
        }
    };

    AM_REGISTER_TEST(fidelity_engine, virtual_out_of_range_channel_is_marked_culled);

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, pipeline_with_a_dry_path_never_culls)
    {
    public:
        void Run() override
        {
            Channel channel;
            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(kCulled + 3 * kFrame),
                { { kFrame, "play",
                    [&]()
                    {
                        // Only what the engine knows about the pipeline changes: the voices still render the one of the assets.
                        auto* pipeline = static_cast<PipelineImpl*>(amEngine->GetPipelineHandle());
                        AM_EXPECT(pipeline->AttenuatesEveryPath());

                        flatbuffers::FlatBufferBuilder builder;
                        const std::vector<uint32_t> noInput;
                        const std::vector<uint32_t> dryInput{ 1 };
                        const std::vector<flatbuffers::Offset<PipelineNodeDefinition>> nodes{
                            CreatePipelineNodeDefinitionDirect(builder, 1, "Input", &noInput),
                            CreatePipelineNodeDefinitionDirect(builder, 2, "Output", &dryInput)
                        };
                        builder.Finish(CreatePipelineDefinitionDirect(builder, 1, "dry", &nodes));
                        AM_EXPECT(pipeline->LoadDefinition(GetPipelineDefinition(builder.GetBufferPointer()), nullptr));
                        AM_EXPECT_NOT(pipeline->AttenuatesEveryPath());

                        channel = PlayAttenuated();
                    } },
                  { kLeaves, "leave",
                    [&]()
                    {
                        channel.SetLocation(At(kFar));
                    } },
                  { kCulled, "check", [&]()
                    {
                        AM_EXPECT(channel.GetState()->IsReal());
                    } } });
            AM_EXPECT(outcome.error.empty());
        }
    };

    AM_REGISTER_TEST(fidelity_engine, pipeline_with_a_dry_path_never_culls);

    // A channel that did not start yet looks at every sound it may play, and picks none.
    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, only_loaded_sounds_can_start_virtual)
    {
    public:
        void Run() override
        {
            Check(kDefaultAssetsPath, true);

            const AssetsWithout assets("amplitude_only_loaded_sounds_can_start_virtual", { "tone_b.wav" });
            Check(assets.path, false);
        }

    private:
        void Check(const std::filesystem::path& assets, bool isLoaded)
        {
            Channel playAll;
            const RenderOutcome outcome = Render(
                assets, SmallBlocks(6 * kFrame),
                { { kFrame, "play",
                    [&]()
                    {
                        amEngine->GetSwitchHandle(kSwitchName)->SetState(AmString(kFirstSwitchStateName));
                        playAll = PlayCollection(kPlayAllCollectionName);
                        const Channel second = amEngine->Play(amEngine->GetSoundHandle(kSecondToneName));
                        const Channel container = amEngine->Play(amEngine->GetSwitchContainerHandle(kCollectionSwitchContainerName));

                        for (int i = 0; i < 3; ++i)
                            AM_EXPECT_EQ(isLoaded, playAll.GetState()->CanVirtualize());

                        AM_EXPECT_EQ(isLoaded, second.GetState()->CanVirtualize());

                        // It does not play the missing sound.
                        AM_EXPECT(container.GetState()->CanVirtualize());
                    } },
                  { 4 * kFrame, "check", [&]()
                    {
                        // Still the first sound of the sequence, which can keep its place.
                        AM_EXPECT(VoiceSounds(playAll) == std::vector<AmSoundID>{ amEngine->GetSoundHandle(kFirstToneName)->GetId() });
                        AM_EXPECT(playAll.GetState()->CanVirtualize());
                    } } });
            AM_EXPECT(outcome.error.empty());
        }
    };

    AM_REGISTER_TEST(fidelity_engine, only_loaded_sounds_can_start_virtual);
} // namespace SparkyStudios::Audio::Amplitude::Tests
