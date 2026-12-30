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

#include <cmath>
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
        /// Two frames of the game.
        constexpr AmTime kPositionTolerance = 34.0;

        AmTime ToMilliseconds(AmUInt64 frames)
        {
            return static_cast<AmTime>(frames) * kAmSecond /
                static_cast<AmTime>(static_cast<EngineImpl*>(amEngine)->GetMixer()->GetOutputSampleRate());
        }

        /// How long ago a frame of the audio clock was.
        AmTime Since(AmUInt64 clock)
        {
            return ToMilliseconds(amEngine->GetAudioClock() - clock);
        }

        bool IsAt(const Channel& channel, AmTime expected)
        {
            return std::abs(channel.GetPlaybackPosition() - expected) < kPositionTolerance;
        }

        /// A loop of one second, which never ends.
        Channel PlayLoop(const char* name = kPositionalSineName)
        {
            return amEngine->Play(amEngine->GetSoundHandle(name), AmVector3{ 0.0f, 1.0f, 0.0f }, 0.5f);
        }

        void SetSwitch(const char* state)
        {
            amEngine->GetSwitchHandle(kSwitchName)->SetState(AmString(state));
        }

        class PlaybackPositionTestCase : public PureUnitTestCase
        {
        protected:
            void RunActions(std::uint64_t frames, std::vector<TimedAction> actions)
            {
                const RenderOutcome outcome = Render(kDefaultAssetsPath, SmallBlocks(frames * kFrame), std::move(actions));
                AM_EXPECT(outcome.error.empty());
            }
        };
    } // namespace

    AM_TEST_CASE(PlaybackPositionTestCase, fidelity_engine, virtual_channel_reports_its_playback_position)
    {
    public:
        void Run() override
        {
            for (const bool demoted : { false, true })
            {
                std::vector<Channel> fillers;
                Channel channel;
                AmUInt64 start = 0;
                AmTime paused = 0.0;

                const auto play = [&]()
                {
                    channel = PlayLoop();
                    start = amEngine->GetAudioClock();
                };
                const auto check = [&]()
                {
                    AM_EXPECT(IsVirtual(channel));
                    AM_EXPECT(IsAt(channel, Since(start)));
                };

                RunActions(
                    40,
                    { { kFrame, "play",
                        [&]()
                        {
                            if (demoted)
                                play();
                        } },
                      { 4 * kFrame, "fill the real channels",
                        [&]()
                        {
                            fillers = FillRealChannels(1.0f);
                        } },
                      { 6 * kFrame, "play",
                        [&]()
                        {
                            if (!demoted)
                                play();
                        } },
                      { 12 * kFrame, "check", check },
                      { 20 * kFrame, "check, then pause",
                        [&]()
                        {
                            check();
                            paused = Since(start);
                            channel.Pause(0.0);
                        } },
                      { 28 * kFrame, "check", [&]()
                        {
                            AM_EXPECT(IsVirtual(channel));
                            AM_EXPECT(IsAt(channel, paused));
                        } } });
            }
        }
    };

    AM_REGISTER_TEST(fidelity_engine, virtual_channel_reports_its_playback_position);

    AM_TEST_CASE(PlaybackPositionTestCase, fidelity_engine, seek_on_a_virtual_channel_is_kept_by_its_promotion)
    {
    public:
        void Run() override
        {
            for (const char* sound : { kPositionalSineName, kStreamedPositionalSineName })
            {
                std::vector<Channel> fillers;
                Channel channel;
                AmUInt64 seek = 0;

                RunActions(
                    40,
                    { { kFrame, "play",
                        [&]()
                        {
                            channel = PlayLoop(sound);
                        } },
                      { 4 * kFrame, "demote",
                        [&]()
                        {
                            fillers = FillRealChannels(1.0f);
                        } },
                      { 8 * kFrame, "seek",
                        [&]()
                        {
                            AM_EXPECT(IsVirtual(channel));
                            AM_EXPECT(channel.SetPlaybackPosition(500.0));
                            seek = amEngine->GetAudioClock();
                            AM_EXPECT(std::abs(channel.GetPlaybackPosition() - 500.0) < 1.0);
                        } },
                      { 12 * kFrame, "check, then promote",
                        [&]()
                        {
                            AM_EXPECT(IsVirtual(channel));
                            AM_EXPECT(IsAt(channel, 500.0 + Since(seek)));
                            StopAll(fillers);
                        } },
                      { 17 * kFrame, "check once promoted", [&]()
                        {
                            AM_EXPECT(IsPromoted(channel));
                            AM_EXPECT(IsAt(channel, 500.0 + Since(seek)));
                        } } });
            }
        }
    };

    AM_REGISTER_TEST(fidelity_engine, seek_on_a_virtual_channel_is_kept_by_its_promotion);

    AM_TEST_CASE(PlaybackPositionTestCase, fidelity_engine, scheduled_seek_lands_at_its_clock)
    {
    public:
        void Run() override
        {
            for (const char* sound : { kPositionalSineName, kStreamedPositionalSineName })
            {
                // Never promoted, promoted before the clock, and also demoted again before it.
                for (int swaps = 0; swaps < 3; ++swaps)
                    Check(sound, true, swaps);

                // Asked for while real, and demoted before the clock.
                Check(sound, false, 0);
            }
        }

    private:
        void Check(const char* sound, bool seekWhileVirtual, int swaps)
        {
            std::vector<Channel> fillers;
            Channel channel;
            AmUInt64 start = 0;
            AmUInt64 landing = 0;

            const auto seek = [&]()
            {
                landing = amEngine->GetAudioClock() + 12 * kFrame;
                AM_EXPECT(channel.SetPlaybackPosition(600.0, landing));
                AM_EXPECT(IsAt(channel, Since(start)));
            };
            const auto check = [&]()
            {
                AM_EXPECT(swaps == 1 ? IsPromoted(channel) : IsVirtual(channel));
                AM_EXPECT(IsAt(channel, amEngine->GetAudioClock() < landing ? Since(start) : 600.0 + Since(landing)));
            };

            RunActions(
                45,
                { { kFrame, "play",
                    [&]()
                    {
                        channel = PlayLoop(sound);
                        start = amEngine->GetAudioClock();
                    } },
                  { 5 * kFrame, "seek, then demote",
                    [&]()
                    {
                        AM_EXPECT(IsPromoted(channel));
                        if (!seekWhileVirtual)
                            seek();

                        fillers = FillRealChannels(1.0f);
                    } },
                  { 8 * kFrame, "seek, then promote",
                    [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                        if (seekWhileVirtual)
                            seek();

                        if (swaps > 0)
                            StopAll(fillers);
                    } },
                  { 12 * kFrame, "demote again",
                    [&]()
                    {
                        if (swaps > 1)
                        {
                            AM_EXPECT(IsPromoted(channel));
                            fillers = FillRealChannels(1.0f);
                        }
                    } },
                  { 15 * kFrame, "check before the clock", check },
                  { 23 * kFrame, "check after the clock", check },
                  { 35 * kFrame, "check later", check } });
        }
    };

    AM_REGISTER_TEST(fidelity_engine, scheduled_seek_lands_at_its_clock);

    AM_TEST_CASE(PlaybackPositionTestCase, fidelity_engine, late_release_does_not_undo_a_seek)
    {
    public:
        void Run() override
        {
            Channel channel;
            AmUInt64 seek = 0;

            RunActions(
                20,
                { { kFrame, "play",
                    [&]()
                    {
                        channel = PlayLoop();
                    } },
                  { 5 * kFrame, "demote",
                    [&]()
                    {
                        AM_UNUSED(FillRealChannels(1.0f));
                    } },
                  { 6 * kFrame, "seek before the voice reports its end",
                    [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                        const std::vector<VirtualLayer>& layers = channel.GetState()->GetVirtualLayers();
                        AM_EXPECT(layers.size() == 1 && layers[0].releasedLayerId != kAmInvalidObjectId);
                        AM_EXPECT(channel.SetPlaybackPosition(600.0));
                        seek = amEngine->GetAudioClock();
                    } },
                  { 12 * kFrame, "check", [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                        AM_EXPECT(IsAt(channel, 600.0 + Since(seek)));
                    } } });
        }
    };

    AM_REGISTER_TEST(fidelity_engine, late_release_does_not_undo_a_seek);

    AM_TEST_CASE(PlaybackPositionTestCase, fidelity_engine, virtual_channel_without_a_single_place_has_no_playback_position)
    {
    public:
        void Run() override
        {
            Channel layered;
            Channel separate;

            const auto check = [this](const Channel& channel)
            {
                AM_EXPECT(IsVirtual(channel));
                AM_EXPECT_EQ(0.0, channel.GetPlaybackPosition());
                AM_EXPECT_NOT(channel.SetPlaybackPosition(100.0));
                AM_EXPECT_NOT(channel.SetPlaybackPosition(100.0, amEngine->GetAudioClock() + kFrame));
            };

            RunActions(
                14,
                { { kFrame, "play",
                    [&]()
                    {
                        AM_UNUSED(FillRealChannels(1.0f));
                        SetSwitch(kFirstSwitchStateName);
                        layered = amEngine->Play(amEngine->GetSwitchContainerHandle(kLayeredSwitchContainerName), kVector3Zero, 0.5f);
                        separate = PlayLoop();
                        separate.EnableInstancing(eChannelInstanceMode_Separate);
                        AM_UNUSED(separate.AddInstance({ 0.0f, 1.0f, 0.0f }));
                    } },
                  { 6 * kFrame, "check",
                    [&]()
                    {
                        check(layered);
                        check(separate);
                    } },
                  { 10 * kFrame, "check that the instance did not move", [&]()
                    {
                        const std::vector<VirtualLayer>& layers = separate.GetState()->GetVirtualLayers();
                        AM_EXPECT(layers.size() == 1 && layers[0].instances.size() == 1);
                        if (layers.size() == 1 && layers[0].instances.size() == 1)
                            AM_EXPECT(IsNear(layers[0].instances.begin()->second.PositionAt(amEngine->GetAudioClock()), 9 * kFrame));
                    } } });
        }
    };

    AM_REGISTER_TEST(fidelity_engine, virtual_channel_without_a_single_place_has_no_playback_position);

    AM_TEST_CASE(PlaybackPositionTestCase, fidelity_engine, seek_on_a_virtual_channel_keeps_the_passes_left)
    {
    public:
        void Run() override
        {
            // At once, or 5 frames later.
            for (const AmUInt64 delay : { AmUInt64{ 0 }, 5 * kFrame })
            {
                Channel channel;
                StopRecord ends;
                StopRecord stops;
                AmUInt64 landing = 0;

                RunActions(
                    65,
                    { { kFrame, "play",
                        [&]()
                        {
                            AM_UNUSED(FillRealChannels(1.0f));
                            channel = amEngine->Play(amEngine->GetSoundHandle(kLoopedToneName), kVector3Zero, 0.5f);
                            ListenTo(channel, ends, stops);
                        } },
                      { 20 * kFrame, "seek in the second pass of three", [&]()
                        {
                            AM_EXPECT(IsVirtual(channel));
                            landing = amEngine->GetAudioClock() + delay;
                            AM_EXPECT(channel.SetPlaybackPosition(0.0, delay == 0 ? kVoiceAsap : landing));
                        } } });

                // The second pass starts over. The end is seen on the next frame, and Stop fires one frame later.
                AM_EXPECT_EQ(1, ends.count);
                AM_EXPECT_EQ(1, stops.count);
                AM_EXPECT(stops.clock >= landing + 2 * kToneFrames);
                AM_EXPECT(stops.clock < landing + 2 * kToneFrames + 3 * kFrame);
            }
        }
    };

    AM_REGISTER_TEST(fidelity_engine, seek_on_a_virtual_channel_keeps_the_passes_left);

    AM_TEST_CASE(PlaybackPositionTestCase, fidelity_engine, seek_past_the_end_of_a_virtual_sound_ends_it)
    {
    public:
        void Run() override
        {
            Channel channel;
            StopRecord ends;
            StopRecord stops;
            AmUInt64 seek = 0;

            RunActions(
                20,
                { { kFrame, "play",
                    [&]()
                    {
                        AM_UNUSED(FillRealChannels(1.0f));
                        channel = amEngine->Play(amEngine->GetSoundHandle(kFirstToneName), kVector3Zero, 0.5f);
                        ListenTo(channel, ends, stops);
                    } },
                  { 5 * kFrame, "seek", [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                        AM_EXPECT(channel.SetPlaybackPosition(-10.0));
                        AM_EXPECT(channel.GetPlaybackPosition() < 1.0);
                        AM_EXPECT(channel.SetPlaybackPosition(5000.0));
                        seek = amEngine->GetAudioClock();
                    } } });

            AM_EXPECT_EQ(1, ends.count);
            AM_EXPECT_EQ(1, stops.count);
            AM_EXPECT(stops.clock < seek + 3 * kFrame);
        }
    };

    AM_REGISTER_TEST(fidelity_engine, seek_past_the_end_of_a_virtual_sound_ends_it);

    AM_TEST_CASE(PlaybackPositionTestCase, fidelity_engine, scheduled_seek_does_not_reach_the_next_sound)
    {
    public:
        void Run() override
        {
            Channel channel;
            Channel single;
            StopRecord ends;
            StopRecord stops;
            AmUInt64 start = 0;

            RunActions(
                30,
                { { kFrame, "play",
                    [&]()
                    {
                        AM_UNUSED(FillRealChannels(1.0f));
                        channel = PlayCollection(kPlayAllCollectionName);
                        single = amEngine->Play(amEngine->GetSoundHandle(kFirstToneName), kVector3Zero, 0.5f);
                        ListenTo(single, ends, stops);
                        start = amEngine->GetAudioClock();
                    } },
                  { 5 * kFrame, "seek after the end",
                    [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                        AM_EXPECT(IsVirtual(single));

                        // In the frame that also sees the end of the sound.
                        AM_EXPECT(channel.SetPlaybackPosition(200.0, start + kToneFrames + kFrame));
                        AM_EXPECT(single.SetPlaybackPosition(0.0, start + kToneFrames + kFrame));
                    } },
                  { 22 * kFrame, "check the second sound", [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                        AM_EXPECT(IsAt(channel, Since(start + kToneFrames)));
                    } } });

            AM_EXPECT_EQ(1, ends.count);
            AM_EXPECT(IsNear(stops.clock, start + kToneFrames));
        }
    };

    AM_REGISTER_TEST(fidelity_engine, scheduled_seek_does_not_reach_the_next_sound);

    AM_TEST_CASE(PlaybackPositionTestCase, fidelity_engine, seek_on_a_paused_virtual_channel_holds_until_it_resumes)
    {
    public:
        void Run() override
        {
            for (const bool scheduled : { false, true })
            {
                std::vector<Channel> fillers;
                Channel channel;
                AmTime paused = 0.0;
                AmUInt64 resume = 0;

                RunActions(
                    40,
                    { { kFrame, "play",
                        [&]()
                        {
                            fillers = FillRealChannels(1.0f);
                            channel = PlayLoop();
                        } },
                      { 6 * kFrame, "pause",
                        [&]()
                        {
                            AM_EXPECT(IsVirtual(channel));
                            paused = channel.GetPlaybackPosition();
                            channel.Pause(0.0);
                        } },
                      { 10 * kFrame, "seek",
                        [&]()
                        {
                            AM_EXPECT(channel.SetPlaybackPosition(
                                400.0, scheduled ? amEngine->GetAudioClock() + 4 * kFrame : static_cast<AmUInt64>(kVoiceAsap)));
                            AM_EXPECT(IsAt(channel, scheduled ? paused : 400.0));
                        } },
                      { 20 * kFrame, "resume",
                        [&]()
                        {
                            AM_EXPECT(IsVirtual(channel));
                            AM_EXPECT(std::abs(channel.GetPlaybackPosition() - 400.0) < 1.0);
                            channel.Resume(0.0);
                            resume = amEngine->GetAudioClock();
                        } },
                      { 25 * kFrame, "check, then promote",
                        [&]()
                        {
                            AM_EXPECT(IsVirtual(channel));
                            AM_EXPECT(IsAt(channel, 400.0 + Since(resume)));
                            StopAll(fillers);
                        } },
                      { 32 * kFrame, "check once promoted", [&]()
                        {
                            AM_EXPECT(IsPromoted(channel));
                            AM_EXPECT(IsAt(channel, 400.0 + Since(resume)));
                        } } });
            }
        }
    };

    AM_REGISTER_TEST(fidelity_engine, seek_on_a_paused_virtual_channel_holds_until_it_resumes);

    AM_TEST_CASE(PlaybackPositionTestCase, fidelity_engine, seek_does_not_move_the_scheduled_start_of_a_virtual_channel)
    {
    public:
        void Run() override
        {
            Channel channel;
            StopRecord begins;
            AmUInt64 start = 0;

            RunActions(
                30,
                { { kFrame, "play",
                    [&]()
                    {
                        AM_UNUSED(FillRealChannels(1.0f));
                        channel = PlayLoop();
                        channel.On(eChannelEvent_Begin, &RecordStop, &begins);
                        start = amEngine->GetAudioClock() + 14 * kFrame;
                        AM_EXPECT(channel.ScheduleStart(start));
                    } },
                  { 6 * kFrame, "seek",
                    [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                        AM_EXPECT(channel.SetPlaybackPosition(300.0));
                    } },
                  { 12 * kFrame, "check before the start",
                    [&]()
                    {
                        AM_EXPECT_EQ(0, begins.count);
                        AM_EXPECT(std::abs(channel.GetPlaybackPosition() - 300.0) < 1.0);
                    } },
                  { 25 * kFrame, "check after the start", [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                        AM_EXPECT_EQ(1, begins.count);
                        AM_EXPECT(IsAt(channel, 300.0 + Since(start)));
                    } } });
        }
    };

    AM_REGISTER_TEST(fidelity_engine, seek_does_not_move_the_scheduled_start_of_a_virtual_channel);

    AM_TEST_CASE(PlaybackPositionTestCase, fidelity_engine, seek_does_not_restart_the_fade_of_a_virtual_channel)
    {
    public:
        void Run() override
        {
            std::vector<Channel> fillers;
            Channel channel;

            // The fade is over when the channel is promoted: it would be at a third of its gain if the seek restarted it.
            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(70 * kFrame),
                { { kFrame, "play",
                    [&]()
                    {
                        fillers = FillRealChannels(1.0f);
                        channel = PlayLoop();
                    } },
                  { 4 * kFrame, "pause",
                    [&]()
                    {
                        channel.Pause(0.0);
                    } },
                  { 6 * kFrame, "resume with a fade",
                    [&]()
                    {
                        channel.Resume(ToMilliseconds(30 * kFrame));
                    } },
                  { 30 * kFrame, "seek",
                    [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                        AM_EXPECT(channel.SetPlaybackPosition(100.0));
                    } },
                  { 40 * kFrame, "promote", [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                        StopAll(fillers);
                    } } });
            AM_EXPECT(outcome.error.empty());

            const float early = PeakBetween(outcome, 44 * kFrame, 46 * kFrame);
            const float steady = PeakBetween(outcome, 66 * kFrame, 68 * kFrame);
            AM_EXPECT(steady > 0.0f);
            AM_EXPECT(std::abs(early - steady) < 0.05f * steady);
        }
    };

    AM_REGISTER_TEST(fidelity_engine, seek_does_not_restart_the_fade_of_a_virtual_channel);

    AM_TEST_CASE(PlaybackPositionTestCase, fidelity_engine, seek_during_the_release_fade_lands_on_time)
    {
    public:
        void Run() override
        {
            // The seek has to be asked for before the frame of the demotion: a first render tells its clock.
            const AmUInt64 demotion = Check(0, false);

            // At the frame of the demotion, and in the middle of the fade.
            AM_UNUSED(Check(demotion, true));
            AM_UNUSED(Check(demotion + 240, true));
        }

    private:
        AmUInt64 Check(AmUInt64 landing, bool seeks)
        {
            Channel channel;
            AmUInt64 demotion = 0;

            const auto check = [&]()
            {
                AM_EXPECT(IsVirtual(channel));
                if (seeks)
                    AM_EXPECT(std::abs(channel.GetPlaybackPosition() - 600.0 - Since(landing)) < 0.1);
            };

            RunActions(
                20,
                { { kFrame, "play",
                    [&]()
                    {
                        channel = PlayLoop();
                    } },
                  { 4 * kFrame, "seek",
                    [&]()
                    {
                        if (seeks)
                            AM_EXPECT(channel.SetPlaybackPosition(600.0, landing));
                    } },
                  { 6 * kFrame, "demote",
                    [&]()
                    {
                        AM_EXPECT(IsPromoted(channel));
                        AM_UNUSED(FillRealChannels(1.0f));
                        demotion = amEngine->GetAudioClock();
                    } },
                  { 7 * kFrame, "check before the voice reports its end", check },
                  { 12 * kFrame, "check", check } });

            return demotion;
        }
    };

    AM_REGISTER_TEST(fidelity_engine, seek_during_the_release_fade_lands_on_time);

    AM_TEST_CASE(PlaybackPositionTestCase, fidelity_engine, virtual_playback_position_follows_the_rate_of_the_sound)
    {
    public:
        void Run() override
        {
            // Twice as fast, and with another sample rate than the output.
            Check(kGlideSoundName, 48000, 2.0);
            Check("fidelity.loop_sine_44100", 44100, 1.0);
        }

    private:
        void Check(const char* sound, AmUInt32 sampleRate, AmReal64 speed)
        {
            std::vector<Channel> fillers;
            Channel channel;
            AmUInt64 start = 0;
            AmTime from = 0.0;

            const auto check = [&]()
            {
                AM_EXPECT(IsAt(channel, from + speed * Since(start)));
            };

            RunActions(
                25,
                { { kFrame, "play",
                    [&]()
                    {
                        amEngine->SetRtpcValue(AmString(kGlideRtpcName), speed);
                        fillers = FillRealChannels(1.0f);
                        channel = PlayLoop(sound);
                        start = amEngine->GetAudioClock();
                        AM_EXPECT_EQ(sampleRate, channel.GetState()->GetSound()->GetFormat().GetSampleRate());
                    } },
                  { 10 * kFrame, "check, then seek",
                    [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                        check();
                        from = 200.0;
                        AM_EXPECT(channel.SetPlaybackPosition(from));
                        start = amEngine->GetAudioClock();
                    } },
                  { 16 * kFrame, "check, then promote",
                    [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                        check();
                        StopAll(fillers);
                    } },
                  { 21 * kFrame, "check once promoted", [&]()
                    {
                        AM_EXPECT(IsPromoted(channel));
                        check();
                    } } });
        }
    };

    AM_REGISTER_TEST(fidelity_engine, virtual_playback_position_follows_the_rate_of_the_sound);
} // namespace SparkyStudios::Audio::Amplitude::Tests
