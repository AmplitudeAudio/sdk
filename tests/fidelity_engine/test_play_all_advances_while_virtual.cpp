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
#include <filesystem>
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
        namespace fs = std::filesystem;

        /// Renders blocks without any frame of the game, until the clock gets there.
        void HitchUntil(AmUInt64 clock)
        {
            while (amEngine->GetAudioClock() < clock)
            {
                AudioBuffer* out = nullptr;
                amEngine->GetMixer()->Mix(&out, 256);
            }
        }

        /// Whether an event is the one of a virtual channel that ended at the given clock: the next frame sees it, and the event
        /// fires on the one after. The clock moves by whole blocks.
        bool IsReportedOnTime(AmUInt64 clock, AmUInt64 end)
        {
            return clock >= end && clock - end <= 2 * kFrame + 256;
        }

        /// Whether the only virtual layer of a channel plays the given sound, near the given frame.
        bool IsVirtuallyAt(const Channel& channel, const char* sound, AmUInt64 frame)
        {
            const std::vector<VirtualLayer>& layers = channel.GetState()->GetVirtualLayers();
            return IsVirtual(channel) && layers.size() == 1 && layers[0].GetSound()->GetName() == AmString(sound) &&
                IsNear(layers[0].cursor.PositionAt(amEngine->GetAudioClock()), frame);
        }

        /// Whether the only voice of a channel plays the given sound, near the given frame.
        bool IsHeardAt(const Channel& channel, const char* sound, AmUInt64 frame)
        {
            const std::vector<AmSoundID> sounds = VoiceSounds(channel);
            const std::vector<AmUInt64> frames = VoiceFrames(channel);
            return IsPromoted(channel) && sounds.size() == 1 && sounds[0] == amEngine->GetSoundHandle(sound)->GetId() &&
                frames.size() == 1 && IsNear(frames[0], frame);
        }

        bool HasEndedLayer(const Channel& channel)
        {
            const std::vector<VirtualLayer>& layers = channel.GetState()->GetVirtualLayers();
            return IsVirtual(channel) && layers.size() == 1 && layers[0].cursor.HasEnded(amEngine->GetAudioClock());
        }

        /// A copy of the assets without some of the files of the sounds.
        class AssetsWithout
        {
        public:
            AssetsWithout(const char* name, const std::vector<const char*>& files)
                : path(fs::temp_directory_path() / name)
            {
                fs::remove_all(path);
                fs::copy(kDefaultAssetsPath, path, fs::copy_options::recursive);
                for (const char* file : files)
                    AM_UNUSED(fs::remove(path / "data" / "fidelity" / file));
            }

            ~AssetsWithout()
            {
                std::error_code error;
                fs::remove_all(path, error);
            }

            fs::path path;
        };

        /// A channel that plays a collection, and loses its real channel two frames later.
        struct VirtualPlay
        {
            Channel channel;
            std::vector<Channel> fillers;
            StopRecord ends;
            StopRecord stops;
            AmUInt64 start = 0;

            std::vector<TimedAction> Actions(const char* name)
            {
                return { { kFrame, "play",
                           [this, name]()
                           {
                               channel = PlayCollection(name);
                               ListenTo(channel, ends, stops);
                               start = amEngine->GetAudioClock();
                           } },
                         { 3 * kFrame, "demote", [this]()
                           {
                               fillers = FillRealChannels(1.0f);
                           } } };
            }

            [[nodiscard]] AmUInt64 Elapsed() const
            {
                return amEngine->GetAudioClock() - start;
            }
        };
    } // namespace

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, play_all_moves_to_the_next_sound_on_time)
    {
    public:
        void Run() override
        {
            VirtualPlay play;
            AmUInt64 firstEnd = 0;

            std::vector<TimedAction> actions = play.Actions(kPlayAllCollectionName);
            actions.push_back(
                { 10 * kFrame, "check the first tone", [&]()
                  {
                      AM_EXPECT(IsVirtuallyAt(play.channel, kFirstToneName, play.Elapsed()));
                      if (!play.channel.GetState()->GetVirtualLayers().empty())
                          firstEnd = play.channel.GetState()->GetVirtualLayers()[0].cursor.EndClock();
                  } });
            actions.push_back(
                { 20 * kFrame, "check the second tone, then promote", [&]()
                  {
                      AM_EXPECT(IsVirtuallyAt(play.channel, kSecondToneName, play.Elapsed() - kToneFrames));

                      // No frame is lost between the two.
                      if (!play.channel.GetState()->GetVirtualLayers().empty())
                          AM_EXPECT_EQ(firstEnd, play.channel.GetState()->GetVirtualLayers()[0].cursor.GetAnchorClock());

                      StopAll(play.fillers);
                  } });
            actions.push_back(
                { 24 * kFrame, "check once promoted", [&]()
                  {
                      AM_EXPECT(IsHeardAt(play.channel, kSecondToneName, play.Elapsed() - kToneFrames));
                      AM_EXPECT_EQ(0, play.ends.count);
                  } });

            const RenderOutcome outcome = Render(kDefaultAssetsPath, SmallBlocks(40 * kFrame), std::move(actions));
            AM_EXPECT(outcome.error.empty());
            AM_EXPECT(ZeroCrossings(outcome, 23 * kFrame, 28 * kFrame) > 300);
            AM_EXPECT_EQ(1, play.ends.count);
            AM_EXPECT_EQ(1, play.stops.count);
            AM_EXPECT(IsNear(play.stops.clock, play.start + 2 * kToneFrames));
        }
    };

    AM_REGISTER_TEST(fidelity_engine, play_all_moves_to_the_next_sound_on_time);

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, play_all_ends_once_while_virtual)
    {
    public:
        void Run() override
        {
            VirtualPlay play;
            const RenderOutcome outcome = Render(kDefaultAssetsPath, SmallBlocks(45 * kFrame), play.Actions(kPlayAllCollectionName));
            AM_EXPECT(outcome.error.empty());
            AM_EXPECT_EQ(1, play.ends.count);
            AM_EXPECT_EQ(1, play.stops.count);
            AM_EXPECT(IsReportedOnTime(play.ends.clock, play.start + 2 * kToneFrames));
            AM_EXPECT(IsReportedOnTime(play.stops.clock, play.start + 2 * kToneFrames));
        }
    };

    AM_REGISTER_TEST(fidelity_engine, play_all_ends_once_while_virtual);

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, play_all_skips_an_unloaded_sound)
    {
    public:
        void Run() override
        {
            const AssetsWithout assets("amplitude_play_all_unloaded_sound", { "tone_three_channels.wav" });

            VirtualPlay play;
            std::vector<TimedAction> actions = play.Actions(kPlayAllWithBrokenSoundName);
            actions.push_back(
                { 20 * kFrame, "check the last tone", [&]()
                  {
                      AM_EXPECT(IsVirtuallyAt(play.channel, kSecondToneName, play.Elapsed() - kToneFrames));
                  } });

            const RenderOutcome outcome = Render(assets.path, SmallBlocks(45 * kFrame), std::move(actions));
            AM_EXPECT(outcome.error.empty());
            AM_EXPECT_EQ(1, play.ends.count);
            AM_EXPECT_EQ(1, play.stops.count);
            AM_EXPECT(IsReportedOnTime(play.stops.clock, play.start + 2 * kToneFrames));
        }
    };

    AM_REGISTER_TEST(fidelity_engine, play_all_skips_an_unloaded_sound);

    // The sound with 3 channels keeps its place like any other: only its voice cannot start.
    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, play_all_promoted_on_a_broken_sound_skips_it)
    {
    public:
        void Run() override
        {
            {
                VirtualPlay play;
                AmUInt64 promotion = 0;

                std::vector<TimedAction> actions = play.Actions(kPlayAllWithBrokenSoundName);
                actions.push_back(
                    { 20 * kFrame, "promote", [&]()
                      {
                          AM_EXPECT(IsVirtuallyAt(play.channel, "fidelity.tone_three_channels", play.Elapsed() - kToneFrames));
                          StopAll(play.fillers);
                          promotion = amEngine->GetAudioClock();
                      } });
                actions.push_back(
                    { 25 * kFrame, "check once promoted", [&]()
                      {
                          AM_EXPECT(IsHeardAt(play.channel, kSecondToneName, amEngine->GetAudioClock() - promotion));
                          AM_EXPECT_EQ(0, play.stops.count);
                      } });

                const RenderOutcome outcome = Render(kDefaultAssetsPath, SmallBlocks(50 * kFrame), std::move(actions));
                AM_EXPECT(outcome.error.empty());
                AM_EXPECT(ZeroCrossings(outcome, 24 * kFrame, 29 * kFrame) > 300);
                AM_EXPECT_EQ(1, play.ends.count);
                AM_EXPECT_EQ(1, play.stops.count);
                AM_EXPECT(IsNear(play.stops.clock, promotion + kToneFrames));
            }

            // Nothing left to play after it: the collection is over.
            {
                const AssetsWithout assets("amplitude_play_all_broken_to_the_end", { "tone_b.wav" });

                VirtualPlay play;
                AmUInt64 promotion = 0;

                std::vector<TimedAction> actions = play.Actions(kPlayAllWithBrokenSoundName);
                actions.push_back(
                    { 20 * kFrame, "promote", [&]()
                      {
                          AM_EXPECT(IsVirtual(play.channel));
                          StopAll(play.fillers);
                          promotion = amEngine->GetAudioClock();
                      } });

                const RenderOutcome outcome = Render(assets.path, SmallBlocks(40 * kFrame), std::move(actions));
                AM_EXPECT(outcome.error.empty());
                AM_EXPECT_EQ(1, play.ends.count);
                AM_EXPECT_EQ(1, play.stops.count);
                AM_EXPECT(promotion != 0 && play.stops.clock >= promotion && IsNear(play.stops.clock, promotion));
            }
        }
    };

    AM_REGISTER_TEST(fidelity_engine, play_all_promoted_on_a_broken_sound_skips_it);

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, several_items_elapse_in_one_frame)
    {
    public:
        void Run() override
        {
            // Both tones.
            {
                VirtualPlay play;
                std::vector<TimedAction> actions = play.Actions(kPlayAllCollectionName);
                actions.push_back(
                    { 6 * kFrame, "hitch", [&]()
                      {
                          AM_EXPECT(IsVirtual(play.channel));
                          HitchUntil(play.start + 2 * kToneFrames + kTolerance);
                      } });
                actions.push_back(
                    { 7 * kFrame, "check", [&]()
                      {
                          AM_EXPECT(play.channel.GetState()->Stopped());
                          AM_EXPECT(play.channel.GetState()->GetVirtualLayers().empty());
                      } });

                const RenderOutcome outcome = Render(kDefaultAssetsPath, SmallBlocks(20 * kFrame), std::move(actions));
                AM_EXPECT(outcome.error.empty());
                AM_EXPECT_EQ(1, play.ends.count);
                AM_EXPECT_EQ(1, play.stops.count);
            }

            // The first two sounds of three.
            {
                VirtualPlay play;
                std::vector<TimedAction> actions = play.Actions(kPlayAllWithBrokenSoundName);
                actions.push_back(
                    { 6 * kFrame, "hitch", [&]()
                      {
                          HitchUntil(play.start + 2 * kToneFrames + 4000);
                      } });
                actions.push_back(
                    { 7 * kFrame, "check", [&]()
                      {
                          AM_EXPECT(IsVirtuallyAt(play.channel, kSecondToneName, play.Elapsed() - 2 * kToneFrames));
                          AM_EXPECT_EQ(0, play.ends.count);
                      } });

                const RenderOutcome outcome = Render(kDefaultAssetsPath, SmallBlocks(25 * kFrame), std::move(actions));
                AM_EXPECT(outcome.error.empty());
                AM_EXPECT_EQ(1, play.ends.count);
                AM_EXPECT_EQ(1, play.stops.count);
                AM_EXPECT(IsReportedOnTime(play.stops.clock, play.start + 3 * kToneFrames));
            }
        }
    };

    AM_REGISTER_TEST(fidelity_engine, several_items_elapse_in_one_frame);

    // The clock may go past the end of a sound after the state of the channel was updated, and before its promotion.
    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, play_all_promoted_past_the_end_of_a_sound_plays_the_next_one)
    {
    public:
        void Run() override
        {
            VirtualPlay play;
            std::vector<TimedAction> actions = play.Actions(kPlayAllCollectionName);
            actions.push_back(
                { 6 * kFrame, "promote past the end", [&]()
                  {
                      HitchUntil(play.start + kToneFrames + 4000);
                      AM_EXPECT(HasEndedLayer(play.channel));
                      play.channel.GetState()->Devirtualize(play.fillers.back().GetState());

                      // The louder one takes its real channel back in this frame.
                      AM_EXPECT(IsHeardAt(play.channel, kSecondToneName, play.Elapsed() - kToneFrames));
                      AM_EXPECT_EQ(0, play.ends.count);
                  } });

            const RenderOutcome outcome = Render(kDefaultAssetsPath, SmallBlocks(25 * kFrame), std::move(actions));
            AM_EXPECT(outcome.error.empty());
            AM_EXPECT_EQ(1, play.ends.count);
            AM_EXPECT_EQ(1, play.stops.count);
        }
    };

    AM_REGISTER_TEST(fidelity_engine, play_all_promoted_past_the_end_of_a_sound_plays_the_next_one);

    // Its layer is then anchored on its last frame, and has no end clock of its own.
    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, play_all_paused_on_the_end_of_a_sound_resumes_with_the_next_one)
    {
    public:
        void Run() override
        {
            VirtualPlay play;
            AmUInt64 resumed = 0;

            std::vector<TimedAction> actions = play.Actions(kPlayAllCollectionName);
            actions.push_back(
                { 6 * kFrame, "pause past the end", [&]()
                  {
                      HitchUntil(play.start + kToneFrames + 256);
                      AM_EXPECT(HasEndedLayer(play.channel));
                      play.channel.Pause(0.0);
                  } });
            actions.push_back(
                { 12 * kFrame, "resume", [&]()
                  {
                      play.channel.Resume(0.0);
                      resumed = amEngine->GetAudioClock();
                  } });
            actions.push_back(
                { 16 * kFrame, "check", [&]()
                  {
                      AM_EXPECT(IsVirtuallyAt(play.channel, kSecondToneName, amEngine->GetAudioClock() - resumed));
                  } });

            const RenderOutcome outcome = Render(kDefaultAssetsPath, SmallBlocks(35 * kFrame), std::move(actions));
            AM_EXPECT(outcome.error.empty());
            AM_EXPECT_EQ(1, play.ends.count);
            AM_EXPECT_EQ(1, play.stops.count);
            AM_EXPECT(IsReportedOnTime(play.stops.clock, resumed + kToneFrames));
        }
    };

    AM_REGISTER_TEST(fidelity_engine, play_all_paused_on_the_end_of_a_sound_resumes_with_the_next_one);

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, play_all_fades_only_its_first_sound_in)
    {
    public:
        void Run() override
        {
            const float expected = PeakOfSecondTone(0.0);
            AM_EXPECT(expected > 0.1f);
            AM_EXPECT(PeakOfSecondTone(2000.0) > 0.9f * expected);
        }

    private:
        /// Peak of the second tone, promoted while it plays, when the game faded the collection in.
        float PeakOfSecondTone(AmTime fadeIn)
        {
            Channel channel;
            std::vector<Channel> fillers;

            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(35 * kFrame),
                { { kFrame, "fill the real channels",
                    [&]()
                    {
                        fillers = FillRealChannels(1.0f);
                    } },
                  { 3 * kFrame, "play",
                    [&, fadeIn]()
                    {
                        channel = PlayCollection(kPlayAllCollectionName);
                        channel.Pause(0.0);
                        channel.Resume(fadeIn);
                    } },
                  { 20 * kFrame, "promote", [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                        StopAll(fillers);
                    } } });
            AM_EXPECT(outcome.error.empty());
            return PeakBetween(outcome, 24 * kFrame, 30 * kFrame);
        }
    };

    AM_REGISTER_TEST(fidelity_engine, play_all_fades_only_its_first_sound_in);

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, finite_loop_over_at_its_promotion_ends)
    {
    public:
        void Run() override
        {
            Channel channel;
            std::vector<Channel> fillers;
            StopRecord ends;
            StopRecord stops;

            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(20 * kFrame),
                { { kFrame, "play",
                    [&]()
                    {
                        channel = amEngine->Play(amEngine->GetSoundHandle(kLoopedToneName), kVector3Zero, 0.5f);
                        ListenTo(channel, ends, stops);
                    } },
                  { 3 * kFrame, "demote",
                    [&]()
                    {
                        fillers = FillRealChannels(1.0f);
                    } },
                  { 6 * kFrame, "promote past the end", [&]()
                    {
                        HitchUntil(amEngine->GetAudioClock() + 3 * kToneFrames);
                        AM_EXPECT(HasEndedLayer(channel));
                        channel.GetState()->Devirtualize(fillers.back().GetState());
                        AM_EXPECT(channel.GetState()->GetRealChannel().GetMixerLayerIds().size() <= 1);
                        AM_EXPECT(VoiceFrames(channel).empty());
                        AM_EXPECT(channel.GetState()->Stopped());
                    } } });
            AM_EXPECT(outcome.error.empty());
            AM_EXPECT_EQ(1, ends.count);
            AM_EXPECT_EQ(1, stops.count);
        }
    };

    AM_REGISTER_TEST(fidelity_engine, finite_loop_over_at_its_promotion_ends);

    // It stays in the list of the engine until its events fire.
    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, virtual_channel_that_just_ended_takes_no_real_channel)
    {
    public:
        void Run() override
        {
            VirtualPlay play;
            bool ended = false;

            std::vector<TimedAction> actions = play.Actions(kPlayOneCollectionName);
            actions.push_back(
                { 6 * kFrame, "make the others quieter in the frame where it ends", [&]()
                  {
                      HitchUntil(play.start + kToneFrames + 256);
                      AM_EXPECT(HasEndedLayer(play.channel));
                      for (const Channel& filler : play.fillers)
                          filler.SetGain(0.1f);
                  } });
            actions.push_back(
                { 7 * kFrame, "check", [&]()
                  {
                      ended = play.channel.GetState()->Stopped();
                      AM_EXPECT_NOT(play.channel.GetState()->IsReal());
                      AM_EXPECT(
                          std::ranges::all_of(
                              play.fillers,
                              [](const Channel& filler)
                              {
                                  return filler.GetState()->IsReal();
                              }));
                  } });

            const RenderOutcome outcome = Render(kDefaultAssetsPath, SmallBlocks(15 * kFrame), std::move(actions));
            AM_EXPECT(outcome.error.empty());
            AM_EXPECT(ended);
            AM_EXPECT_EQ(1, play.ends.count);
            AM_EXPECT_EQ(1, play.stops.count);
        }
    };

    AM_REGISTER_TEST(fidelity_engine, virtual_channel_that_just_ended_takes_no_real_channel);
} // namespace SparkyStudios::Audio::Amplitude::Tests
