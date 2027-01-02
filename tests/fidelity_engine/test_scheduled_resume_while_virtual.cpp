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
        /// When the channels are paused and resumed, and how much later, on the audio clock, they are heard again.
        constexpr std::uint64_t kPaused = 8 * kFrame;
        constexpr std::uint64_t kResumed = 14 * kFrame;
        constexpr AmUInt64 kDelay = 24 * kFrame;

        Channel PlayLoop(const char* name = kPositionalSineName)
        {
            return amEngine->Play(amEngine->GetSoundHandle(name), AmVector3{ 0.0f, 1.0f, 0.0f }, 0.5f);
        }

        /// Whether the only layer of the channel, virtual or not, is near the given source frame.
        bool IsAtFrame(const Channel& channel, AmUInt64 expected)
        {
            const std::vector<AmUInt64> frames = IsVirtual(channel) ? VirtualFrames(channel) : VoiceFrames(channel);
            return frames.size() == 1 && IsNear(frames[0], expected);
        }
    } // namespace

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, culled_sound_resumes_at_its_clock)
    {
    public:
        void Run() override
        {
            for (const char* sound : { kAttenuatedSoundName, kStreamedAttenuatedSoundName })
            {
                // It comes back before the clock, or after it.
                Check(sound, kResumed);
                Check(sound, kResumed + 6 * kFrame);
                Check(sound, kResumed + kDelay + 10 * kFrame);
            }
        }

    private:
        void Check(const char* sound, std::uint64_t returns)
        {
            Channel channel;
            AmUInt64 place = 0;
            AmUInt64 clock = 0;
            const std::uint64_t end = kResumed + kDelay + 20 * kFrame;

            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(end + kFrame),
                { { kFrame, "play out of range",
                    [&]()
                    {
                        channel = amEngine->Play(amEngine->GetSoundHandle(sound), At(kFar));
                    } },
                  { kPaused, "pause",
                    [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                        place = VirtualFrames(channel).at(0);
                        channel.Pause(0.0);
                    } },
                  { kResumed, "resume later",
                    [&]()
                    {
                        clock = amEngine->GetAudioClock() + kDelay;
                        channel.Resume(100.0, clock);
                    } },
                  { returns, "come close",
                    [&]()
                    {
                        channel.SetLocation(At(kNear));
                    } },
                  { kResumed + 20 * kFrame, "check before the clock",
                    [&]()
                    {
                        AM_EXPECT_EQ(returns < kResumed + kDelay, IsPromoted(channel));
                        AM_EXPECT(IsAtFrame(channel, place));
                        AM_EXPECT(channel.GetPlaybackState() == eChannelPlaybackState_FadingIn);
                    } },
                  { end, "check", [&]()
                    {
                        AM_EXPECT(channel.Playing());
                        AM_EXPECT(IsPromoted(channel));
                        AM_EXPECT(IsAtFrame(channel, place + amEngine->GetAudioClock() - clock));
                    } } });
            AM_EXPECT(outcome.error.empty());

            AM_EXPECT_EQ(0.0f, PeakBetween(outcome, 0, clock));
            AM_EXPECT(PeakBetween(outcome, end - 3 * kFrame, end) > 0.1f);
            if (returns >= clock)
                return;

            // The fade starts there, to the sample, and takes 100 ms.
            AM_EXPECT(PeakBetween(outcome, clock, clock + 512) > 0.0f);
            AM_EXPECT(PeakBetween(outcome, clock, clock + kFrame) < 0.5f * PeakBetween(outcome, clock + 7 * kFrame, end));
        }
    };

    AM_REGISTER_TEST(fidelity_engine, culled_sound_resumes_at_its_clock);

    // Without a fade, the voice still starts in the middle of the waveform: it gets the short fade of any resume.
    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, scheduled_resume_without_a_fade_adds_no_click)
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
            AmUInt64 clock = 0;
            const std::uint64_t end = kResumed + kDelay + 10 * kFrame;

            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(end),
                { { kFrame, "play out of range",
                    [&]()
                    {
                        channel = amEngine->Play(amEngine->GetSoundHandle(sound), At(kFar));
                    } },
                  { kPaused, "pause",
                    [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                        channel.Pause(0.0);
                    } },
                  { kResumed, "resume later",
                    [&]()
                    {
                        clock = amEngine->GetAudioClock() + kDelay;
                        channel.Resume(0.0, clock);
                        channel.SetLocation(At(kNear));
                    } },
                  { kResumed + 20 * kFrame, "check before the clock", [&]()
                    {
                        AM_EXPECT(IsPromoted(channel));
                    } } });
            AM_EXPECT(outcome.error.empty());

            const float steady = MaxStep(outcome, clock + 4 * kFrame, end);
            AM_EXPECT(steady > 0.0f);
            AM_EXPECT_EQ(0.0f, PeakBetween(outcome, 0, clock));
            AM_EXPECT(MaxStep(outcome, clock - kFrame, end) <= 2.0f * steady);
        }
    };

    AM_REGISTER_TEST(fidelity_engine, scheduled_resume_without_a_fade_adds_no_click);

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, scheduled_resume_keeps_its_fade_when_its_channel_is_stolen)
    {
    public:
        void Run() override
        {
            std::vector<Channel> fillers;
            Channel channel;
            AmUInt64 clock = 0;
            const std::uint64_t end = kResumed + kDelay + 20 * kFrame;

            // It gets a real channel, loses it, then gets another one, all before the clock.
            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(end),
                { { kFrame, "play",
                    [&]()
                    {
                        fillers = FillRealChannels(1.0f);
                        channel = PlayLoop();
                    } },
                  { kPaused, "pause",
                    [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                        channel.Pause(0.0);
                    } },
                  { kResumed, "resume later",
                    [&]()
                    {
                        clock = amEngine->GetAudioClock() + kDelay;
                        channel.Resume(100.0, clock);
                        StopAll(fillers);
                    } },
                  { kResumed + 5 * kFrame, "steal",
                    [&]()
                    {
                        AM_EXPECT(IsPromoted(channel));
                        fillers = FillRealChannels(1.0f);
                    } },
                  { kResumed + 10 * kFrame, "promote again",
                    [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                        StopAll(fillers);
                    } },
                  { kResumed + 20 * kFrame, "check before the clock", [&]()
                    {
                        AM_EXPECT(IsPromoted(channel));
                    } } });
            AM_EXPECT(outcome.error.empty());

            AM_EXPECT_EQ(0.0f, PeakBetween(outcome, kResumed + 18 * kFrame, clock));
            AM_EXPECT(PeakBetween(outcome, clock, clock + 512) > 0.0f);
            AM_EXPECT(PeakBetween(outcome, clock, clock + kFrame) < 0.5f * PeakBetween(outcome, clock + 7 * kFrame, end));
        }
    };

    AM_REGISTER_TEST(fidelity_engine, scheduled_resume_keeps_its_fade_when_its_channel_is_stolen);

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, scheduled_resume_fires_its_event_as_on_a_real_channel)
    {
    public:
        void Run() override
        {
            Channel real;
            Channel culled;
            StopRecord realEvents;
            StopRecord culledEvents;

            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(kResumed + kDelay + 10 * kFrame),
                { { kFrame, "play",
                    [&]()
                    {
                        real = amEngine->Play(amEngine->GetSoundHandle(kAttenuatedSoundName), At(kNear));
                        culled = amEngine->Play(amEngine->GetSoundHandle(kAttenuatedSoundName), At(kFar));
                        real.On(eChannelEvent_Resume, &RecordStop, &realEvents);
                        culled.On(eChannelEvent_Resume, &RecordStop, &culledEvents);
                    } },
                  { kPaused, "pause",
                    [&]()
                    {
                        for (const Channel& channel : { real, culled })
                            channel.Pause(0.0);
                    } },
                  { kResumed, "resume later", [&]()
                    {
                        AM_EXPECT(real.GetState()->IsReal());
                        AM_EXPECT(IsVirtual(culled));
                        for (const Channel& channel : { real, culled })
                            channel.Resume(100.0, amEngine->GetAudioClock() + kDelay);
                    } } });
            AM_EXPECT(outcome.error.empty());
            AM_EXPECT_EQ(1, realEvents.count);
            AM_EXPECT_EQ(1, culledEvents.count);
            AM_EXPECT_EQ(realEvents.clock, culledEvents.clock);
        }
    };

    AM_REGISTER_TEST(fidelity_engine, scheduled_resume_fires_its_event_as_on_a_real_channel);

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, scheduled_resume_of_a_virtual_play_all_collection)
    {
    public:
        void Run() override
        {
            // Promoted before the clock, after it, or never.
            Check(kResumed + 4 * kFrame);
            Check(kResumed + kDelay + 3 * kFrame);
            Check(0);
        }

    private:
        void Check(std::uint64_t promotion)
        {
            std::vector<Channel> fillers;
            Channel channel;
            StopRecord ends;
            StopRecord stops;
            AmUInt64 place = 0;
            AmUInt64 clock = 0;

            std::vector<TimedAction> actions{ { kFrame, "play",
                                                [&]()
                                                {
                                                    fillers = FillRealChannels(1.0f);
                                                    channel = PlayCollection(kPlayAllCollectionName);
                                                    ListenTo(channel, ends, stops);
                                                } },
                                              { kPaused, "pause",
                                                [&]()
                                                {
                                                    AM_EXPECT(IsVirtual(channel));
                                                    place = VirtualFrames(channel).at(0);
                                                    channel.Pause(0.0);
                                                } },
                                              { kResumed, "resume later",
                                                [&]()
                                                {
                                                    clock = amEngine->GetAudioClock() + kDelay;
                                                    channel.Resume(100.0, clock);
                                                } },
                                              { kResumed + 20 * kFrame, "check before the clock",
                                                [&]()
                                                {
                                                    AM_EXPECT(IsAtFrame(channel, place));
                                                } },
                                              { kResumed + kDelay + 6 * kFrame, "check after the clock", [&]()
                                                {
                                                    AM_EXPECT_EQ(promotion != 0, IsPromoted(channel));
                                                    AM_EXPECT(IsAtFrame(channel, place + amEngine->GetAudioClock() - clock));
                                                } } };
            if (promotion != 0)
                actions.push_back(
                    { promotion, "promote", [&]()
                      {
                          StopAll(fillers);
                      } });

            const RenderOutcome outcome = Render(kDefaultAssetsPath, SmallBlocks(kResumed + kDelay + 32 * kFrame), actions);
            AM_EXPECT(outcome.error.empty());

            // Both sounds were played whole.
            const AmUInt64 end = clock + 2 * kToneFrames - place;
            AM_EXPECT_EQ(1, ends.count);
            AM_EXPECT_EQ(1, stops.count);
            AM_EXPECT(ends.clock >= end);
            AM_EXPECT(ends.clock <= end + 2 * kFrame + 512);
        }
    };

    AM_REGISTER_TEST(fidelity_engine, scheduled_resume_of_a_virtual_play_all_collection);

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, scheduled_resume_of_virtual_separate_instances)
    {
    public:
        void Run() override
        {
            for (const char* sound : { kPositionalSineName, kStreamedPositionalSineName })
            {
                Check(sound, kResumed + 4 * kFrame);
                Check(sound, kResumed + kDelay + 3 * kFrame);
            }
        }

    private:
        void Check(const char* sound, std::uint64_t promotion)
        {
            std::vector<Channel> fillers;
            Channel channel;
            ChannelInstance first;
            ChannelInstance second;
            AmUInt64 firstPlace = 0;
            AmUInt64 secondPlace = 0;
            AmUInt64 clock = 0;

            const auto placeOf = [&](const ChannelInstance& instance)
            {
                if (IsVirtual(channel))
                    return channel.GetState()
                        ->GetVirtualLayers()
                        .at(0)
                        .instances.at(instance.GetId())
                        .PositionAt(amEngine->GetAudioClock());

                channel.GetState()->PublishInstanceSnapshot();
                return instance.GetState()->GetCursor();
            };

            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(kResumed + kDelay + 12 * kFrame),
                { { kFrame, "play",
                    [&]()
                    {
                        fillers = FillRealChannels(1.0f);
                        channel = PlayLoop(sound);
                        channel.EnableInstancing(eChannelInstanceMode_Separate);
                        first = channel.AddInstance({ 0.0f, 1.0f, 0.0f });
                    } },
                  { 5 * kFrame, "add an instance",
                    [&]()
                    {
                        second = channel.AddInstance({ 0.0f, 1.0f, 0.0f });
                    } },
                  { kPaused, "pause",
                    [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                        firstPlace = placeOf(first);
                        secondPlace = placeOf(second);
                        AM_EXPECT(firstPlace > secondPlace);
                        channel.Pause(0.0);
                    } },
                  { kResumed, "resume later",
                    [&]()
                    {
                        clock = amEngine->GetAudioClock() + kDelay;
                        channel.Resume(100.0, clock);
                    } },
                  { promotion, "promote",
                    [&]()
                    {
                        StopAll(fillers);
                    } },
                  { kResumed + 20 * kFrame, "check before the clock",
                    [&]()
                    {
                        AM_EXPECT_EQ(promotion < kResumed + kDelay, IsPromoted(channel));
                        AM_EXPECT(IsNear(placeOf(first), firstPlace));
                        AM_EXPECT(IsNear(placeOf(second), secondPlace));
                    } },
                  { kResumed + kDelay + 10 * kFrame, "check after the clock", [&]()
                    {
                        AM_EXPECT(IsPromoted(channel));
                        AM_EXPECT(IsNear(placeOf(first), firstPlace + amEngine->GetAudioClock() - clock));
                        AM_EXPECT(IsNear(placeOf(second), secondPlace + amEngine->GetAudioClock() - clock));
                    } } });
            AM_EXPECT(outcome.error.empty());
        }
    };

    AM_REGISTER_TEST(fidelity_engine, scheduled_resume_of_virtual_separate_instances);

    // As on a real channel, the switch is only followed once the fade is over: the sounds of the new state do not start early.
    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, switch_change_does_not_hasten_a_scheduled_resume)
    {
    public:
        void Run() override
        {
            for (const bool isVirtual : { false, true })
                Check(isVirtual);
        }

    private:
        void Check(bool isVirtual)
        {
            const auto setSwitch = [](const char* state)
            {
                amEngine->GetSwitchHandle(kSwitchName)->SetState(AmString(state));
            };

            Channel channel;
            AmUInt64 place = 0;
            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(kResumed + kDelay + 16 * kFrame),
                { { kFrame, "play",
                    [&]()
                    {
                        if (isVirtual)
                            AM_UNUSED(FillRealChannels(1.0f));

                        setSwitch(kFirstSwitchStateName);
                        channel = amEngine->Play(amEngine->GetSwitchContainerHandle(kSwitchContainerName), kVector3Zero, 0.5f);
                    } },
                  { kPaused, "pause",
                    [&]()
                    {
                        AM_EXPECT_EQ(isVirtual, IsVirtual(channel));
                        place = (isVirtual ? VirtualFrames(channel) : VoiceFrames(channel)).at(0);
                        channel.Pause(0.0);
                    } },
                  { kResumed, "resume later",
                    [&]()
                    {
                        channel.Resume(100.0, amEngine->GetAudioClock() + kDelay);
                    } },
                  { kResumed + 5 * kFrame, "change the switch",
                    [&]()
                    {
                        setSwitch(kSecondSwitchStateName);
                    } },
                  { kResumed + 20 * kFrame, "check before the clock",
                    [&]()
                    {
                        AM_EXPECT(IsAtFrame(channel, place));
                    } },
                  { kResumed + kDelay + 14 * kFrame, "check after the fade", [&]()
                    {
                        // The sound of the new state started from its beginning.
                        AM_EXPECT(channel.Playing());
                        AM_EXPECT(IsAtFrame(channel, 7 * kFrame));
                    } } });
            AM_EXPECT(outcome.error.empty());
        }
    };

    AM_REGISTER_TEST(fidelity_engine, switch_change_does_not_hasten_a_scheduled_resume);
} // namespace SparkyStudios::Audio::Amplitude::Tests
