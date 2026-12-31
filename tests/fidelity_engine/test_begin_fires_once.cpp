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

#include <string>
#include <utility>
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
        /// The frame a scheduled channel starts at.
        constexpr AmUInt64 kStartClock = 10000;

        /// The channels of the engine, real or not.
        constexpr int kChannelCount = kRealChannelCount + 100;

        /// The events of a channel, in the order they fired: B(egin), P(ause), E(nd), S(top).
        struct EventLog
        {
            std::string events;
            AmUInt64 beginClock = 0;

            void Listen(const Channel& channel)
            {
                channel.On(
                    eChannelEvent_Begin,
                    [](ChannelEventInfo info)
                    {
                        auto* log = static_cast<EventLog*>(info.m_userData);
                        log->events += 'B';
                        log->beginClock = amEngine->GetAudioClock();
                    },
                    this);
                channel.On(
                    eChannelEvent_Pause,
                    [](ChannelEventInfo info)
                    {
                        static_cast<EventLog*>(info.m_userData)->events += 'P';
                    },
                    this);
                channel.On(
                    eChannelEvent_End,
                    [](ChannelEventInfo info)
                    {
                        static_cast<EventLog*>(info.m_userData)->events += 'E';
                    },
                    this);
                channel.On(
                    eChannelEvent_Stop,
                    [](ChannelEventInfo info)
                    {
                        static_cast<EventLog*>(info.m_userData)->events += 'S';
                    },
                    this);
            }
        };

        /// Renders blocks without any frame of the game, until the clock gets there.
        void MixUntil(AmUInt64 clock)
        {
            while (amEngine->GetAudioClock() < clock)
            {
                AudioBuffer* out = nullptr;
                amEngine->GetMixer()->Mix(&out, 256);
            }
        }

        Channel PlayLoop(float gain)
        {
            return amEngine->Play(amEngine->GetSoundHandle(kPositionalSineName), AmVector3{ 0.0f, 1.0f, 0.0f }, gain);
        }

        Channel PlayTone(float gain = 0.5f)
        {
            return amEngine->Play(amEngine->GetSoundHandle(kFirstToneName), kVector3Zero, gain);
        }

        void SetSwitch(const char* state)
        {
            amEngine->GetSwitchHandle(kSwitchName)->SetState(AmString(state));
        }

        TimedAction Fill(std::uint64_t sample)
        {
            return { sample, "fill the real channels", []()
                     {
                         AM_UNUSED(FillRealChannels(1.0f));
                     } };
        }
    } // namespace

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, begin_fires_once_across_promotions)
    {
    public:
        void Run() override
        {
            for (const bool isSwitch : { false, true })
            {
                std::vector<Channel> fillers;
                Channel channel;
                EventLog log;

                std::vector<TimedAction> actions = { { kFrame, "play", [&]()
                                                       {
                                                           SetSwitch(kFirstSwitchStateName);
                                                           channel = isSwitch
                                                               ? amEngine->Play(
                                                                     amEngine->GetSwitchContainerHandle(kSwitchContainerName), kVector3Zero,
                                                                     0.5f)
                                                               : PlayLoop(0.5f);
                                                           log.Listen(channel);
                                                       } } };
                for (std::uint64_t round = 0; round < 3; ++round)
                {
                    const std::uint64_t start = (5 + 12 * round) * kFrame;
                    actions.push_back(
                        { start, "demote", [&]()
                          {
                              AM_EXPECT(IsPromoted(channel));
                              AM_EXPECT(log.events == "B");
                              fillers = FillRealChannels(1.0f);
                          } });
                    actions.push_back(
                        { start + 5 * kFrame, "promote", [&]()
                          {
                              AM_EXPECT(IsVirtual(channel));
                              AM_EXPECT(log.events == "B");
                              StopAll(fillers);
                          } });
                }
                actions.push_back(
                    { 45 * kFrame, "check", [&]()
                      {
                          AM_EXPECT(IsPromoted(channel));
                          AM_EXPECT(log.events == "B");
                      } });

                const RenderOutcome outcome = Render(kDefaultAssetsPath, SmallBlocks(50 * kFrame), std::move(actions));
                AM_EXPECT(outcome.error.empty());
            }
        }
    };

    AM_REGISTER_TEST(fidelity_engine, begin_fires_once_across_promotions);

    // Each sound of a PlayAll collection and each item of a new switch state has a voice of its own.
    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, begin_fires_once_for_all_the_sounds_of_a_container)
    {
    public:
        void Run() override
        {
            for (const bool startsVirtual : { false, true })
            {
                std::vector<Channel> fillers;
                EventLog collection;
                EventLog switchContainer;

                const RenderOutcome outcome = Render(
                    kDefaultAssetsPath, SmallBlocks(45 * kFrame),
                    { { kFrame, "fill the real channels",
                        [&]()
                        {
                            SetSwitch(kFirstSwitchStateName);
                            if (startsVirtual)
                                fillers = FillRealChannels(1.0f);
                        } },
                      { 3 * kFrame, "play",
                        [&]()
                        {
                            collection.Listen(PlayCollection(kPlayAllCollectionName));
                            switchContainer.Listen(
                                amEngine->Play(amEngine->GetSwitchContainerHandle(kSwitchContainerName), kVector3Zero, 0.5f));
                        } },
                      { 10 * kFrame, "switch",
                        [&]()
                        {
                            AM_EXPECT(collection.events == "B");
                            AM_EXPECT(switchContainer.events == "B");
                            SetSwitch(kSecondSwitchStateName);
                        } },
                      { 25 * kFrame, "the second sound of the collection plays",
                        [&]()
                        {
                            AM_EXPECT(collection.events == "B");
                            AM_EXPECT(switchContainer.events == "B");
                        } },
                      { 40 * kFrame, "check", [&]()
                        {
                            AM_EXPECT(collection.events == "BES");
                            AM_EXPECT(switchContainer.events[0] == 'B' && switchContainer.events.find('B', 1) == std::string::npos);
                        } } });
                AM_EXPECT(outcome.error.empty());
            }
        }
    };

    AM_REGISTER_TEST(fidelity_engine, begin_fires_once_for_all_the_sounds_of_a_container);

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, begin_fires_for_a_sound_that_starts_virtual)
    {
    public:
        void Run() override
        {
            std::vector<Channel> fillers;
            Channel channel;
            EventLog log;

            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(30 * kFrame),
                { { kFrame, "fill the real channels",
                    [&]()
                    {
                        fillers = FillRealChannels(1.0f);
                    } },
                  { 3 * kFrame, "play",
                    [&]()
                    {
                        channel = PlayLoop(0.5f);
                        log.Listen(channel);
                    } },
                  { 6 * kFrame, "check while virtual",
                    [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                        AM_EXPECT(log.events == "B");
                    } },
                  { 10 * kFrame, "promote",
                    [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                        StopAll(fillers);
                    } },
                  { 20 * kFrame, "check once promoted", [&]()
                    {
                        AM_EXPECT(IsPromoted(channel));
                        AM_EXPECT(log.events == "B");
                    } } });
            AM_EXPECT(outcome.error.empty());
        }
    };

    AM_REGISTER_TEST(fidelity_engine, begin_fires_for_a_sound_that_starts_virtual);

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, scheduled_virtual_start_begins_on_its_frame)
    {
    public:
        void Run() override
        {
            // Virtual from the start, or demoted while it waits for its frame.
            for (const bool startsVirtual : { true, false })
            {
                Channel channel;
                EventLog log;

                std::vector<TimedAction> actions = { Fill(startsVirtual ? kFrame : 5 * kFrame),
                                                     { 3 * kFrame, "play", [&]()
                                                       {
                                                           channel = PlayLoop(0.5f);
                                                           log.Listen(channel);
                                                           AM_EXPECT(channel.ScheduleStart(kStartClock));
                                                       } } };
                if (!startsVirtual)
                    std::swap(actions[0], actions[1]);

                for (std::uint64_t frame = 7; frame < 20; ++frame)
                    actions.push_back(
                        { frame * kFrame, "check", [&]()
                          {
                              AM_EXPECT(IsVirtual(channel));
                              AM_EXPECT(log.events.empty() || log.beginClock >= kStartClock);
                          } });

                const RenderOutcome outcome = Render(kDefaultAssetsPath, SmallBlocks(20 * kFrame), std::move(actions));
                AM_EXPECT(outcome.error.empty());
                AM_EXPECT(log.events[0] == 'B' && log.events.find('B', 1) == std::string::npos);

                // Seen on the next frame of the game, fired on the one after, and the clock moves by blocks.
                AM_EXPECT(log.beginClock >= kStartClock && log.beginClock <= kStartClock + 2 * kFrame + 256);
            }
        }
    };

    AM_REGISTER_TEST(fidelity_engine, scheduled_virtual_start_begins_on_its_frame);

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, virtual_channel_stopped_before_its_start_never_begins)
    {
    public:
        void Run() override
        {
            enum class Case
            {
                Stop,
                PauseThenStop,
                ScheduledStop,
                ScheduledStopInAHitch,
                ScheduledStopInAHitchOfTheUpdate,
            };

            for (const Case current : { Case::Stop, Case::PauseThenStop, Case::ScheduledStop, Case::ScheduledStopInAHitch,
                                        Case::ScheduledStopInAHitchOfTheUpdate })
            {
                Channel channel;
                EventLog log;

                const RenderOutcome outcome = Render(
                    kDefaultAssetsPath, SmallBlocks(25 * kFrame),
                    { Fill(kFrame),
                      { 3 * kFrame, "play",
                        [&]()
                        {
                            channel = PlayLoop(0.5f);
                            log.Listen(channel);
                            AM_EXPECT(channel.ScheduleStart(kStartClock));
                        } },
                      { 8 * kFrame, "act",
                        [&]()
                        {
                            AM_EXPECT(IsVirtual(channel));
                            if (current == Case::Stop)
                                channel.Stop(0.0);
                            else if (current == Case::PauseThenStop)
                                channel.Pause(0.0);
                            else
                                channel.GetState()->FadeOut(0.0, eChannelPlaybackState_Stopped, kStartClock - 1000);

                            if (current == Case::ScheduledStopInAHitch)
                                MixUntil(kStartClock + 1000);

                            // The frame callbacks run before the channels are updated.
                            if (current == Case::ScheduledStopInAHitchOfTheUpdate)
                                AM_EXPECT(amEngine->OnNextFrame(
                                    [](AmTime)
                                    {
                                        MixUntil(kStartClock + 1000);
                                    }));
                        } },
                      { 20 * kFrame, "stop", [&]()
                        {
                            if (current == Case::PauseThenStop)
                                channel.Stop(0.0);
                        } } });
                AM_EXPECT(outcome.error.empty());
                AM_EXPECT(log.events == (current == Case::PauseThenStop ? "PS" : "S"));
            }
        }
    };

    AM_REGISTER_TEST(fidelity_engine, virtual_channel_stopped_before_its_start_never_begins);

    // Begin comes first, whatever happens before the frame it would fire on.
    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, begin_fires_before_the_other_events)
    {
    public:
        void Run() override
        {
            // Stopped or paused right after it started virtual.
            for (const bool isPaused : { false, true })
            {
                Channel channel;
                EventLog log;
                const RenderOutcome outcome = Render(
                    kDefaultAssetsPath, SmallBlocks(12 * kFrame),
                    { Fill(kFrame),
                      { 3 * kFrame, "play",
                        [&]()
                        {
                            channel = PlayTone();
                            log.Listen(channel);
                        } },
                      { 4 * kFrame, "stop",
                        [&]()
                        {
                            AM_EXPECT(IsVirtual(channel));
                            if (isPaused)
                                channel.Pause(0.0);
                            else
                                channel.Stop(0.0);
                        } },
                      { 10 * kFrame, "check", [&]()
                        {
                            AM_EXPECT(log.events == (isPaused ? "BP" : "BS"));
                        } } });
                AM_EXPECT(outcome.error.empty());
            }

            // Started and ended in the same hitch, right before its promotion.
            {
                std::vector<Channel> fillers;
                Channel channel;
                EventLog log;
                const RenderOutcome outcome = Render(
                    kDefaultAssetsPath, SmallBlocks(20 * kFrame),
                    { { kFrame, "fill the real channels",
                        [&]()
                        {
                            fillers = FillRealChannels(1.0f);
                        } },
                      { 3 * kFrame, "play",
                        [&]()
                        {
                            channel = PlayTone();
                            log.Listen(channel);
                            AM_EXPECT(channel.ScheduleStart(kStartClock));
                        } },
                      { 8 * kFrame, "promote past the end", [&]()
                        {
                            AM_EXPECT(IsVirtual(channel));
                            MixUntil(kStartClock + 2 * kToneFrames);
                            AM_EXPECT(log.events.empty());
                            channel.GetState()->Devirtualize(fillers.back().GetState());
                            AM_EXPECT(channel.GetState()->Stopped());
                        } } });
                AM_EXPECT(outcome.error.empty());
                AM_EXPECT(log.events == "BES");
            }

            // Ended in a hitch, while virtual or once promoted.
            for (const bool isPromoted : { false, true })
            {
                std::vector<Channel> fillers;
                Channel channel;
                EventLog log;
                const RenderOutcome outcome = Render(
                    kDefaultAssetsPath, SmallBlocks(12 * kFrame),
                    { { kFrame, "fill the real channels",
                        [&]()
                        {
                            fillers = FillRealChannels(1.0f);
                        } },
                      { 3 * kFrame, "play",
                        [&]()
                        {
                            channel = PlayTone();
                            log.Listen(channel);
                        } },
                      { 5 * kFrame, "hitch", [&]()
                        {
                            AM_EXPECT(IsVirtual(channel));
                            AM_EXPECT(log.events.empty());
                            if (isPromoted)
                            {
                                channel.GetState()->Devirtualize(fillers.back().GetState());
                                amEngine->GetMixer()->FlushVoiceCommands();
                            }

                            MixUntil(5 * kFrame + 2 * kToneFrames);
                        } } });
                AM_EXPECT(outcome.error.empty());
                AM_EXPECT(log.events == "BES");
            }
        }
    };

    AM_REGISTER_TEST(fidelity_engine, begin_fires_before_the_other_events);

    // Playing from the callback evicts the last channel of the list: the next one, or the very one that begins.
    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, begin_callback_may_play_with_full_pools)
    {
    public:
        void Run() override
        {
            struct Player
            {
                int begins = 0;
                Channel played;
            };

            for (const bool isLast : { false, true })
            {
                std::vector<Channel> others;
                Channel channel;
                Player player;
                StopRecord stops;

                const RenderOutcome outcome = Render(
                    kDefaultAssetsPath, SmallBlocks(20 * kFrame),
                    { Fill(kFrame),
                      { 3 * kFrame, "play",
                        [&]()
                        {
                            const int otherCount = kChannelCount - kRealChannelCount - 1;
                            for (int i = 0; i < otherCount; ++i)
                                others.push_back(PlayLoop(!isLast && i == otherCount - 1 ? 0.2f : 0.5f));

                            channel = PlayLoop(0.3f);
                            AM_EXPECT(channel.Valid());
                            channel.On(
                                eChannelEvent_Begin,
                                [](ChannelEventInfo info)
                                {
                                    auto* data = static_cast<Player*>(info.m_userData);
                                    ++data->begins;
                                    data->played = PlayLoop(0.7f);
                                },
                                &player);
                            channel.On(eChannelEvent_Stop, &RecordStop, &stops);

                            // Every channel is taken.
                            AM_EXPECT_NOT(PlayLoop(0.1f).Valid());
                        } },
                      { 10 * kFrame, "check", [&]()
                        {
                            AM_EXPECT_EQ(1, player.begins);
                            AM_EXPECT(player.played.Playing());
                            AM_EXPECT_EQ(isLast ? 1 : 0, stops.count);
                            AM_EXPECT_EQ(!isLast, channel.Valid() && channel.Playing());
                        } } });
                AM_EXPECT(outcome.error.empty());
                AM_EXPECT_EQ(1, player.begins);
            }
        }
    };

    AM_REGISTER_TEST(fidelity_engine, begin_callback_may_play_with_full_pools);
    // The audio thread only starts a voice on its next block, which can be several frames of the game after the play.
    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, begin_never_fires_after_stop)
    {
    public:
        void Run() override
        {
            constexpr std::uint64_t kShortFrame = 400;

            for (const std::uint32_t blockSize : { 1024U, 4096U })
            {
                int neverBegan = 0;
                int began = 0;

                for (std::uint64_t frame = 3; frame < 14; ++frame)
                {
                    Channel channel;
                    EventLog log;

                    RenderSettings settings;
                    settings.configFile = ConfigName("isolated", blockSize, 48000, ".config.amconfig");
                    settings.blockSize = blockSize;
                    settings.durationSamples = 16384;
                    settings.fps = 48000.0 / kShortFrame;

                    const RenderOutcome outcome = Render(
                        kDefaultAssetsPath, settings,
                        { { frame * kShortFrame, "play",
                            [&]()
                            {
                                channel = PlayTone();
                                log.Listen(channel);
                            } },
                          { (frame + 1) * kShortFrame, "stop", [&]()
                            {
                                channel.Stop(0.0);
                            } } });
                    AM_EXPECT(outcome.error.empty());
                    AM_EXPECT(log.events == "S" || log.events == "BS");

                    neverBegan += log.events == "S" ? 1 : 0;
                    began += log.events == "BS" ? 1 : 0;
                }

                // Stopped before and after the block its voice starts on.
                AM_EXPECT(neverBegan > 0);
                AM_EXPECT(began > 0);
            }
        }
    };

    AM_REGISTER_TEST(fidelity_engine, begin_never_fires_after_stop);
} // namespace SparkyStudios::Audio::Amplitude::Tests
