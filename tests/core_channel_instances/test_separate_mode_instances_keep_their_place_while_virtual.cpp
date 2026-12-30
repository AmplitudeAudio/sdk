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
#include <functional>
#include <vector>

#include <Core/Playback/ChannelInstanceInternalState.h>

#include "../fidelity_engine/VirtualLayerTestUtils.h"
#include "PureUnitTestCase.h"
#include "TestRegistry.h"

namespace SparkyStudios::Audio::Amplitude::Tests
{
    using namespace SparkyStudios::Audio::Amplitude::Fidelity;

    namespace
    {
        /// The source frame an instance is at in the given layer of a virtual channel. A layer without a cursor for it is far from
        /// any place.
        AmUInt64 VirtualFrame(const Channel& channel, const ChannelInstance& instance, std::size_t layer = 0)
        {
            const std::vector<VirtualLayer>& layers = channel.GetState()->GetVirtualLayers();
            if (!IsVirtual(channel) || layers.size() <= layer || !layers[layer].instances.contains(instance.GetId()))
                return VirtualCursor::kUnbounded;

            return layers[layer].instances.at(instance.GetId()).PositionAt(amEngine->GetAudioClock());
        }

        /// The source frame the audio thread last rendered of an instance.
        AmUInt64 VoiceFrame(const Channel& channel, const ChannelInstance& instance)
        {
            if (!IsPromoted(channel))
                return VirtualCursor::kUnbounded;

            channel.GetState()->PublishInstanceSnapshot();
            return instance.GetState()->GetCursor();
        }

        /// Whether an event is the one of a sound that ended at the given clock: the game sees it on the next frame, and a virtual
        /// channel fires it on the one after. The clock moves by whole blocks.
        bool IsReportedOnTime(AmUInt64 clock, AmUInt64 end)
        {
            return clock >= end && clock - end <= 2 * kFrame + 512;
        }

        /// A sound played with separate instances, and what the tests need to know about it.
        struct InstancedPlay
        {
            Channel channel;
            std::vector<Channel> fillers;
            StopRecord ends;
            StopRecord stops;
            StopRecord begins;

            /// An instance, and the clock it was added at.
            struct Added
            {
                ChannelInstance instance;
                AmUInt64 clock = 0;

                [[nodiscard]] AmUInt64 Elapsed() const
                {
                    return amEngine->GetAudioClock() - clock;
                }
            };

            void Play(const char* sound)
            {
                channel = amEngine->Play(amEngine->GetSoundHandle(sound), kVector3Zero, 0.5f);
                ListenTo(channel, ends, stops);
                channel.On(eChannelEvent_Begin, &RecordStop, &begins);
                channel.EnableInstancing(eChannelInstanceMode_Separate);
            }

            void Demote()
            {
                fillers = FillRealChannels(1.0f);
            }

            void Promote()
            {
                StopAll(fillers);
                fillers.clear();
            }

            [[nodiscard]] Added Add()
            {
                return { channel.AddInstance({ 0.0f, 1.0f, 0.0f }), amEngine->GetAudioClock() };
            }

            [[nodiscard]] bool EndedOnceAt(AmUInt64 clock) const
            {
                return ends.count == 1 && stops.count == 1 && IsReportedOnTime(ends.clock, clock);
            }
        };
    } // namespace

    AM_TEST_CASE(PureUnitTestCase, core_channel_instances, separate_mode_instances_keep_their_place_while_virtual)
    {
    public:
        void Run() override
        {
            InstancedPlay play;
            InstancedPlay::Added a;
            InstancedPlay::Added b;
            InstancedPlay::Added c;

            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(65 * kFrame),
                { { 2 * kFrame, "play",
                    [&]()
                    {
                        play.Play(kPositionalSineName);
                        a = play.Add();
                    } },
                  { 8 * kFrame, "add another instance",
                    [&]()
                    {
                        b = play.Add();
                    } },
                  { 14 * kFrame, "demote",
                    [&]()
                    {
                        AM_EXPECT(IsNear(VoiceFrame(play.channel, a.instance), a.Elapsed()));
                        AM_EXPECT(IsNear(VoiceFrame(play.channel, b.instance), b.Elapsed()));
                        play.Demote();
                    } },
                  { 34 * kFrame, "add one while virtual",
                    [&]()
                    {
                        AM_EXPECT(IsNear(VirtualFrame(play.channel, a.instance), a.Elapsed()));
                        AM_EXPECT(IsNear(VirtualFrame(play.channel, b.instance), b.Elapsed()));
                        c = play.Add();
                        AM_EXPECT_EQ(static_cast<AmUInt64>(0), VirtualFrame(play.channel, c.instance));
                    } },
                  { 44 * kFrame, "promote",
                    [&]()
                    {
                        play.Promote();
                    } },
                  { 48 * kFrame, "check, and demote again",
                    [&]()
                    {
                        AM_EXPECT(IsNear(VoiceFrame(play.channel, a.instance), a.Elapsed()));
                        AM_EXPECT(IsNear(VoiceFrame(play.channel, b.instance), b.Elapsed()));
                        AM_EXPECT(IsNear(VoiceFrame(play.channel, c.instance), c.Elapsed()));
                        play.Demote();
                    } },
                  { 54 * kFrame, "check", [&]()
                    {
                        AM_EXPECT(IsNear(VirtualFrame(play.channel, a.instance), a.Elapsed()));
                        AM_EXPECT(IsNear(VirtualFrame(play.channel, b.instance), b.Elapsed()));
                        AM_EXPECT(IsNear(VirtualFrame(play.channel, c.instance), c.Elapsed()));
                    } } });
            AM_EXPECT(outcome.error.empty());
        }
    };

    AM_REGISTER_TEST(core_channel_instances, separate_mode_instances_keep_their_place_while_virtual);

    AM_TEST_CASE(PureUnitTestCase, core_channel_instances, virtual_channel_ends_with_its_last_instance)
    {
    public:
        void Run() override
        {
            // The first instance starts at frame 2, and ends at frame 17. The other one, at 8 and 23.
            for (const bool addedWhileVirtual : { false, true })
                for (const bool promoted : { false, true })
                {
                    InstancedPlay play;
                    InstancedPlay::Added a;
                    InstancedPlay::Added b;

                    const RenderOutcome outcome = Render(
                        kDefaultAssetsPath, SmallBlocks(40 * kFrame),
                        { { 2 * kFrame, "play",
                            [&]()
                            {
                                play.Play(kFirstToneName);
                                a = play.Add();
                            } },
                          { (addedWhileVirtual ? 4 : 10) * kFrame, "demote",
                            [&]()
                            {
                                play.Demote();
                            } },
                          { 8 * kFrame, "add another instance",
                            [&]()
                            {
                                AM_EXPECT_EQ(addedWhileVirtual, IsVirtual(play.channel));
                                b = play.Add();
                            } },
                          { 19 * kFrame, "the first one ended",
                            [&]()
                            {
                                AM_EXPECT(IsVirtual(play.channel));
                                AM_EXPECT_EQ(kToneFrames, VirtualFrame(play.channel, a.instance));
                                AM_EXPECT(IsNear(VirtualFrame(play.channel, b.instance), b.Elapsed()));
                                AM_EXPECT_EQ(0, play.ends.count);
                                if (promoted)
                                    play.Promote();
                            } },
                          { 22 * kFrame, "check", [&]()
                            {
                                AM_EXPECT_EQ(promoted, IsPromoted(play.channel));
                                AM_EXPECT_EQ(0, play.ends.count);
                            } } });
                    AM_EXPECT(outcome.error.empty());
                    AM_EXPECT(play.EndedOnceAt(b.clock + kToneFrames));
                }
        }
    };

    AM_REGISTER_TEST(core_channel_instances, virtual_channel_ends_with_its_last_instance);

    AM_TEST_CASE(PureUnitTestCase, core_channel_instances, removed_instance_does_not_keep_a_virtual_channel_alive)
    {
    public:
        void Run() override
        {
            // The sound lasts 45 frames: the first instance ends at frame 47, the other one would at 65.
            InstancedPlay play;
            InstancedPlay::Added a;
            InstancedPlay::Added b;

            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(75 * kFrame),
                { { 2 * kFrame, "play",
                    [&]()
                    {
                        play.Play(kLoopedToneName);
                        a = play.Add();
                    } },
                  { 4 * kFrame, "demote",
                    [&]()
                    {
                        play.Demote();
                    } },
                  { 20 * kFrame, "add another instance",
                    [&]()
                    {
                        b = play.Add();
                    } },
                  { 30 * kFrame, "remove it", [&]()
                    {
                        AM_EXPECT(IsNear(VirtualFrame(play.channel, b.instance), b.Elapsed()));
                        const AmChannelInstanceID id = b.instance.GetId();
                        play.channel.RemoveInstance(id);
                    } } });
            AM_EXPECT(outcome.error.empty());
            AM_EXPECT(play.EndedOnceAt(a.clock + 3 * kToneFrames));
        }
    };

    AM_REGISTER_TEST(core_channel_instances, removed_instance_does_not_keep_a_virtual_channel_alive);

    AM_TEST_CASE(PureUnitTestCase, core_channel_instances, separate_mode_instances_keep_the_passes_they_have_left)
    {
    public:
        void Run() override
        {
            // The first instance plays its three passes from frame 2 to 47, the other one from 40 to 85.
            InstancedPlay play;
            InstancedPlay::Added a;
            InstancedPlay::Added b;

            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(95 * kFrame),
                { { 2 * kFrame, "play",
                    [&]()
                    {
                        play.Play(kLoopedToneName);
                        a = play.Add();
                    } },
                  { 4 * kFrame, "demote",
                    [&]()
                    {
                        play.Demote();
                    } },
                  { 40 * kFrame, "add another instance",
                    [&]()
                    {
                        b = play.Add();
                    } },
                  { 60 * kFrame, "promote",
                    [&]()
                    {
                        AM_EXPECT_EQ(kToneFrames, VirtualFrame(play.channel, a.instance));
                        play.Promote();
                    } },
                  { 65 * kFrame, "the first one does not play again",
                    [&]()
                    {
                        AM_EXPECT_EQ(kToneFrames, VoiceFrame(play.channel, a.instance));
                        AM_EXPECT(IsNear(VoiceFrame(play.channel, b.instance), b.Elapsed() - kToneFrames));
                        play.Demote();
                    } },
                  { 68 * kFrame, "nor once virtual again", [&]()
                    {
                        AM_EXPECT_EQ(kToneFrames, VirtualFrame(play.channel, a.instance));
                        AM_EXPECT(IsNear(VirtualFrame(play.channel, b.instance), b.Elapsed() - kToneFrames));
                        play.Promote();
                    } } });
            AM_EXPECT(outcome.error.empty());
            AM_EXPECT(play.EndedOnceAt(b.clock + 3 * kToneFrames));
        }
    };

    AM_REGISTER_TEST(core_channel_instances, separate_mode_instances_keep_the_passes_they_have_left);

    // The sound of the channel itself does not advance while instances play.
    AM_TEST_CASE(PureUnitTestCase, core_channel_instances, virtual_channel_without_instances_goes_on_from_its_own_place)
    {
    public:
        void Run() override
        {
            const std::vector<std::function<void(const Channel&, const ChannelInstance&)>> removals = {
                [](const Channel& channel, const ChannelInstance& instance)
                {
                    channel.RemoveInstance(instance.GetId());
                },
                [](const Channel& channel, const ChannelInstance&)
                {
                    channel.ClearInstances();
                },
                [](const Channel& channel, const ChannelInstance&)
                {
                    channel.DisableInstancing();
                }
            };

            for (const auto& remove : removals)
                for (const bool addedWhileVirtual : { false, true })
                {
                    InstancedPlay play;
                    InstancedPlay::Added a;
                    AmUInt64 place = 0;
                    AmUInt64 removal = 0;

                    const RenderOutcome outcome = Render(
                        kDefaultAssetsPath, SmallBlocks(50 * kFrame),
                        { { 2 * kFrame, "play",
                            [&]()
                            {
                                play.Play(kPositionalSineName);
                                place = amEngine->GetAudioClock();
                            } },
                          { (addedWhileVirtual ? 5 : 16) * kFrame, "demote",
                            [&]()
                            {
                                play.Demote();
                            } },
                          { 12 * kFrame, "add an instance",
                            [&]()
                            {
                                AM_EXPECT_EQ(addedWhileVirtual, IsVirtual(play.channel));
                                a = play.Add();
                                place = a.clock - place;
                            } },
                          { 30 * kFrame, "remove it",
                            [&]()
                            {
                                AM_EXPECT(IsNear(VirtualFrame(play.channel, a.instance), a.Elapsed()));
                                remove(play.channel, a.instance);
                                removal = amEngine->GetAudioClock();
                            } },
                          { 36 * kFrame, "check, and promote",
                            [&]()
                            {
                                const std::vector<AmUInt64> frames = VirtualFrames(play.channel);
                                AM_EXPECT_EQ(static_cast<std::size_t>(1), frames.size());
                                AM_EXPECT(!frames.empty() && IsNear(frames[0], place + amEngine->GetAudioClock() - removal));
                                play.Promote();
                            } },
                          { 42 * kFrame, "check", [&]()
                            {
                                const std::vector<AmUInt64> frames = VoiceFrames(play.channel);
                                AM_EXPECT_EQ(static_cast<std::size_t>(1), frames.size());
                                AM_EXPECT(!frames.empty() && IsNear(frames[0], place + amEngine->GetAudioClock() - removal));
                            } } });
                    AM_EXPECT(outcome.error.empty());
                    AM_EXPECT_EQ(1, play.begins.count);
                }
        }
    };

    AM_REGISTER_TEST(core_channel_instances, virtual_channel_without_instances_goes_on_from_its_own_place);

    AM_TEST_CASE(PureUnitTestCase, core_channel_instances, separate_mode_instances_do_not_advance_while_paused)
    {
    public:
        void Run() override
        {
            // Paused while virtual, or before the demotion.
            for (const bool pausedWhileReal : { false, true })
            {
                InstancedPlay play;
                InstancedPlay::Added a;
                InstancedPlay::Added b;
                AmUInt64 place = 0;
                AmUInt64 resumed = 0;

                const auto elapsed = [&]()
                {
                    return amEngine->GetAudioClock() - resumed;
                };

                const RenderOutcome outcome = Render(
                    kDefaultAssetsPath, SmallBlocks(60 * kFrame),
                    { { 2 * kFrame, "play",
                        [&]()
                        {
                            play.Play(kPositionalSineName);
                            a = play.Add();
                        } },
                      { (pausedWhileReal ? 14 : 5) * kFrame, "demote",
                        [&]()
                        {
                            play.Demote();
                        } },
                      { 10 * kFrame, "pause",
                        [&]()
                        {
                            play.channel.Pause();
                            place = a.Elapsed();
                        } },
                      { 20 * kFrame, "add an instance",
                        [&]()
                        {
                            AM_EXPECT(play.channel.GetState()->Paused());
                            b = play.Add();
                        } },
                      { 30 * kFrame, "resume",
                        [&]()
                        {
                            play.channel.Resume();
                            resumed = amEngine->GetAudioClock();
                        } },
                      { 38 * kFrame, "check, and promote",
                        [&]()
                        {
                            AM_EXPECT(IsNear(VirtualFrame(play.channel, a.instance), place + elapsed()));
                            AM_EXPECT(IsNear(VirtualFrame(play.channel, b.instance), elapsed()));
                            play.Promote();
                        } },
                      { 44 * kFrame, "check", [&]()
                        {
                            AM_EXPECT(IsNear(VoiceFrame(play.channel, a.instance), place + elapsed()));
                            AM_EXPECT(IsNear(VoiceFrame(play.channel, b.instance), elapsed()));
                        } } });
                AM_EXPECT(outcome.error.empty());
            }
        }
    };

    AM_REGISTER_TEST(core_channel_instances, separate_mode_instances_do_not_advance_while_paused);

    // Each sound of a collection starts once every instance played the one before.
    AM_TEST_CASE(PureUnitTestCase, core_channel_instances, separate_mode_instances_play_all_the_sounds_while_virtual)
    {
    public:
        void Run() override
        {
            InstancedPlay play;
            InstancedPlay::Added a;
            InstancedPlay::Added b;

            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(55 * kFrame),
                { { 2 * kFrame, "play",
                    [&]()
                    {
                        play.channel = PlayCollection(kPlayAllCollectionName);
                        ListenTo(play.channel, play.ends, play.stops);
                        play.channel.EnableInstancing(eChannelInstanceMode_Separate);
                        a = play.Add();
                    } },
                  { 4 * kFrame, "demote",
                    [&]()
                    {
                        play.Demote();
                    } },
                  { 8 * kFrame, "add another instance",
                    [&]()
                    {
                        b = play.Add();
                    } },
                  { 20 * kFrame, "still the first sound",
                    [&]()
                    {
                        AM_EXPECT_EQ(kToneFrames, VirtualFrame(play.channel, a.instance));
                        AM_EXPECT(IsNear(VirtualFrame(play.channel, b.instance), b.Elapsed()));
                    } },
                  { 28 * kFrame, "the second one",
                    [&]()
                    {
                        const AmUInt64 expected = b.Elapsed() - kToneFrames;
                        AM_EXPECT(IsNear(VirtualFrame(play.channel, a.instance), expected));
                        AM_EXPECT(IsNear(VirtualFrame(play.channel, b.instance), expected));
                        play.Promote();
                    } },
                  { 32 * kFrame, "check", [&]()
                    {
                        const AmUInt64 expected = b.Elapsed() - kToneFrames;
                        AM_EXPECT(IsNear(VoiceFrame(play.channel, a.instance), expected));
                        AM_EXPECT(IsNear(VoiceFrame(play.channel, b.instance), expected));
                    } } });
            AM_EXPECT(outcome.error.empty());
            AM_EXPECT(play.EndedOnceAt(b.clock + 2 * kToneFrames));
        }
    };

    AM_REGISTER_TEST(core_channel_instances, separate_mode_instances_play_all_the_sounds_while_virtual);

    // The sounds of a container are not at the same place: an instance has one in each of them.
    AM_TEST_CASE(PureUnitTestCase, core_channel_instances, separate_mode_instances_have_a_place_in_each_sound_of_a_container)
    {
    public:
        void Run() override
        {
            InstancedPlay play;
            InstancedPlay::Added a;
            AmUInt64 secondState = 0;
            AmUInt64 thirdState = 0;

            const auto setSwitch = [](const char* state)
            {
                amEngine->GetSwitchHandle(kSwitchName)->SetState(AmString(state));
            };

            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(80 * kFrame),
                { { kFrame, "play",
                    [&]()
                    {
                        setSwitch(kSecondSwitchStateName);
                        play.Demote();
                        play.channel =
                            amEngine->Play(amEngine->GetSwitchContainerHandle(kSharedSoundSwitchContainerName), kVector3Zero, 0.5f);
                        play.channel.EnableInstancing(eChannelInstanceMode_Separate);
                        a = play.Add();
                        secondState = a.clock;
                    } },
                  { 21 * kFrame, "the loop goes on, and two tones start",
                    [&]()
                    {
                        AM_EXPECT(IsNear(VirtualFrame(play.channel, a.instance), amEngine->GetAudioClock() - secondState));
                        setSwitch(kThirdSwitchStateName);
                        thirdState = amEngine->GetAudioClock();
                    } },
                  { 24 * kFrame, "promote",
                    [&]()
                    {
                        const AmUInt64 now = amEngine->GetAudioClock();
                        AM_EXPECT_EQ(static_cast<std::size_t>(3), play.channel.GetState()->GetVirtualLayers().size());
                        AM_EXPECT(IsNear(VirtualFrame(play.channel, a.instance, 0), now - secondState));
                        AM_EXPECT(IsNear(VirtualFrame(play.channel, a.instance, 1), now - thirdState));
                        AM_EXPECT(IsNear(VirtualFrame(play.channel, a.instance, 2), now - thirdState));
                        play.Promote();
                    } },
                  { 62 * kFrame, "the tones last 45 frames",
                    [&]()
                    {
                        AM_EXPECT_EQ(static_cast<std::size_t>(3), VoiceSounds(play.channel).size());
                    } },
                  { 70 * kFrame, "only the loop is left", [&]()
                    {
                        AM_EXPECT_EQ(static_cast<std::size_t>(1), VoiceSounds(play.channel).size());
                    } } });
            AM_EXPECT(outcome.error.empty());
        }
    };

    AM_REGISTER_TEST(core_channel_instances, separate_mode_instances_have_a_place_in_each_sound_of_a_container);

    AM_TEST_CASE(PureUnitTestCase, core_channel_instances, endless_instance_goes_on_after_a_promotion)
    {
    public:
        void Run() override
        {
            // A pass lasts 60 frames.
            for (const char* sound : { kPositionalSineName, kStreamedPositionalSineName })
            {
                InstancedPlay play;
                InstancedPlay::Added a;

                const RenderOutcome outcome = Render(
                    kDefaultAssetsPath, SmallBlocks(145 * kFrame),
                    { { 2 * kFrame, "play",
                        [&]()
                        {
                            play.Play(sound);
                            a = play.Add();
                        } },
                      { 5 * kFrame, "demote",
                        [&]()
                        {
                            play.Demote();
                        } },
                      { 10 * kFrame, "promote",
                        [&]()
                        {
                            AM_EXPECT(IsVirtual(play.channel));
                            play.Promote();
                        } },
                      { 140 * kFrame, "in the third pass", [&]()
                        {
                            AM_EXPECT(IsNear(VoiceFrame(play.channel, a.instance), a.Elapsed() - 2 * 48000));
                            AM_EXPECT_EQ(0, play.ends.count);
                            AM_EXPECT_EQ(0, play.stops.count);
                        } } });
                AM_EXPECT(outcome.error.empty());
            }
        }
    };

    AM_REGISTER_TEST(core_channel_instances, endless_instance_goes_on_after_a_promotion);

    AM_TEST_CASE(PureUnitTestCase, core_channel_instances, instance_that_wrapped_keeps_the_passes_it_has_left)
    {
    public:
        void Run() override
        {
            // The passes start at frames 2, 17 and 32. Around the seams, the voice reads ahead of what it plays.
            for (const std::uint64_t demotion : { 4, 16, 17, 18, 20, 31, 32, 33, 35, 45 })
            {
                InstancedPlay play;
                InstancedPlay::Added a;

                const RenderOutcome outcome = Render(
                    kDefaultAssetsPath, SmallBlocks(75 * kFrame),
                    { { 2 * kFrame, "play",
                        [&]()
                        {
                            play.Play(kLoopedToneName);
                            a = play.Add();
                        } },
                      { demotion * kFrame, "demote", [&]()
                        {
                            play.Demote();
                        } } });
                AM_EXPECT(outcome.error.empty());
                AM_EXPECT(play.EndedOnceAt(a.clock + 3 * kToneFrames));
            }
        }
    };

    AM_REGISTER_TEST(core_channel_instances, instance_that_wrapped_keeps_the_passes_it_has_left);

    AM_TEST_CASE(PureUnitTestCase, core_channel_instances, demoted_instances_have_a_place_in_each_sound_of_a_container)
    {
    public:
        void Run() override
        {
            InstancedPlay play;
            InstancedPlay::Added a;
            AmUInt64 thirdState = 0;

            const auto setSwitch = [](const char* state)
            {
                amEngine->GetSwitchHandle(kSwitchName)->SetState(AmString(state));
            };

            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(55 * kFrame),
                { { kFrame, "play",
                    [&]()
                    {
                        setSwitch(kSecondSwitchStateName);
                        play.channel =
                            amEngine->Play(amEngine->GetSwitchContainerHandle(kSharedSoundSwitchContainerName), kVector3Zero, 0.5f);
                        play.channel.EnableInstancing(eChannelInstanceMode_Separate);
                        a = play.Add();
                    } },
                  { 31 * kFrame, "the loop goes on, and two tones start",
                    [&]()
                    {
                        setSwitch(kThirdSwitchStateName);
                        thirdState = amEngine->GetAudioClock();
                    } },
                  { 40 * kFrame, "demote",
                    [&]()
                    {
                        AM_EXPECT(IsPromoted(play.channel));
                        play.Demote();
                    } },
                  { 44 * kFrame, "check", [&]()
                    {
                        std::size_t tones = 0;
                        const std::vector<VirtualLayer>& layers = play.channel.GetState()->GetVirtualLayers();
                        AM_EXPECT_EQ(static_cast<std::size_t>(3), layers.size());
                        for (std::size_t i = 0; i < layers.size(); ++i)
                        {
                            const bool isTone = layers[i].GetSound()->GetName() == AmString(kLoopedToneName);
                            tones += isTone ? 1 : 0;
                            AM_EXPECT(IsNear(
                                VirtualFrame(play.channel, a.instance, i), isTone ? amEngine->GetAudioClock() - thirdState : a.Elapsed()));
                        }

                        AM_EXPECT_EQ(static_cast<std::size_t>(2), tones);
                    } } });
            AM_EXPECT(outcome.error.empty());
        }
    };

    AM_REGISTER_TEST(core_channel_instances, demoted_instances_have_a_place_in_each_sound_of_a_container);

    AM_TEST_CASE(PureUnitTestCase, core_channel_instances, instances_start_over_in_each_sound_of_a_real_collection)
    {
    public:
        void Run() override
        {
            // Demoted in the frame that starts the second sound, before anything of it is rendered, or never.
            for (const char* collection : { kPlayAllCollectionName, kStreamedPlayAllCollectionName })
                for (const bool demoted : { false, true })
                {
                    InstancedPlay play;
                    InstancedPlay::Added a;

                    const RenderOutcome outcome = Render(
                        kDefaultAssetsPath, SmallBlocks(45 * kFrame),
                        { { 2 * kFrame, "play",
                            [&]()
                            {
                                play.channel = PlayCollection(collection);
                                ListenTo(play.channel, play.ends, play.stops);
                                play.channel.EnableInstancing(eChannelInstanceMode_Separate);
                                a = play.Add();
                            } },
                          { 16 * kFrame, "near the end of the first sound",
                            [&]()
                            {
                                AM_EXPECT(IsNear(VoiceFrame(play.channel, a.instance), a.Elapsed()));
                                while (a.Elapsed() < kToneFrames + 512)
                                {
                                    AudioBuffer* out = nullptr;
                                    amEngine->GetMixer()->Mix(&out, 256);
                                }

                                // Published with the place of the first sound, for the second one to find.
                                play.channel.GetState()->PublishInstanceSnapshot();
                                AM_EXPECT_EQ(kToneFrames, a.instance.GetState()->GetCursor());
                                if (demoted)
                                    play.Demote();
                            } },
                          { 24 * kFrame, "check", [&]()
                            {
                                const AmUInt64 frame =
                                    demoted ? VirtualFrame(play.channel, a.instance) : VoiceFrame(play.channel, a.instance);
                                AM_EXPECT(IsNear(frame, a.Elapsed() - kToneFrames));
                                AM_EXPECT_EQ(0, play.ends.count);
                            } } });
                    AM_EXPECT(outcome.error.empty());
                    AM_EXPECT_EQ(1, play.ends.count);
                    AM_EXPECT_EQ(1, play.stops.count);
                }
        }
    };

    AM_REGISTER_TEST(core_channel_instances, instances_start_over_in_each_sound_of_a_real_collection);
} // namespace SparkyStudios::Audio::Amplitude::Tests
