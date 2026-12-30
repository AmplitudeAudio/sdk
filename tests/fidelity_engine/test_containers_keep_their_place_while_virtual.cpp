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
#include <filesystem>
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
        /// Output samples between two frames of the game.
        constexpr std::uint64_t kFrame = 800;

        /// Frames of each of the two tones, and of a pass of the looped one.
        constexpr AmUInt64 kToneFrames = 12000;

        /// How far from its expected place a layer can be: a voice starts, and publishes its position, block by block.
        constexpr AmUInt64 kTolerance = 1600;

        RenderSettings SmallBlocks(std::uint64_t duration)
        {
            RenderSettings settings;
            settings.configFile = ConfigName("isolated", 256, 48000, ".config.amconfig");
            settings.blockSize = 256;
            settings.durationSamples = duration;
            return settings;
        }

        bool IsNear(AmUInt64 value, AmUInt64 expected)
        {
            return (value > expected ? value - expected : expected - value) < kTolerance;
        }

        void SetSwitch(const char* state)
        {
            amEngine->GetSwitchHandle(kSwitchName)->SetState(AmString(state));
        }

        Channel PlaySwitch(const char* name, float gain = 0.5f)
        {
            return amEngine->Play(amEngine->GetSwitchContainerHandle(name), kVector3Zero, gain);
        }

        Channel PlayCollection(const char* name, float gain = 0.5f)
        {
            return amEngine->Play(amEngine->GetCollectionHandle(name), kVector3Zero, gain);
        }

        void StopAll(const std::vector<Channel>& channels)
        {
            for (const Channel& channel : channels)
                channel.Stop(0.0);
        }

        /// The sounds played by the voices of a real channel. Voices on their way out are left out.
        std::vector<AmSoundID> VoiceSounds(const Channel& channel)
        {
            const RealChannel& real = channel.GetState()->GetRealChannel();

            std::vector<AmSoundID> sounds;
            for (const AmUInt32 layer : real.GetMixerLayerIds())
                if (!real.IsLayerStopping(layer))
                    sounds.push_back(real.GetSoundInstance(layer)->GetSound()->GetId());

            return sounds;
        }

        bool IsVirtual(const Channel& channel)
        {
            return channel.GetState()->IsVirtual() && !channel.GetState()->IsReal();
        }

        bool IsPromoted(const Channel& channel)
        {
            return !channel.GetState()->IsVirtual() && channel.GetState()->IsReal();
        }

        void ListenTo(const Channel& channel, StopRecord& ends, StopRecord& stops)
        {
            channel.On(eChannelEvent_End, &RecordStop, &ends);
            channel.On(eChannelEvent_Stop, &RecordStop, &stops);
        }
    } // namespace

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, play_one_resumes_the_same_sound)
    {
    public:
        void Run() override
        {
            std::vector<Channel> fillers;
            Channel channel;
            StopRecord ends;
            StopRecord stops;
            AmUInt64 start = 0;
            std::vector<AmSoundID> sounds;

            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(25 * kFrame),
                { { 2 * kFrame, "play",
                    [&]()
                    {
                        channel = PlayCollection(kPlayOneCollectionName);
                        ListenTo(channel, ends, stops);
                        start = amEngine->GetAudioClock();
                    } },
                  { 5 * kFrame, "demote",
                    [&]()
                    {
                        sounds = VoiceSounds(channel);
                        AM_EXPECT_EQ(static_cast<std::size_t>(1), sounds.size());
                        fillers = FillRealChannels(1.0f);
                    } },
                  { 8 * kFrame, "check while virtual, then promote",
                    [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                        const std::vector<AmUInt64> frames = VirtualFrames(channel);
                        AM_EXPECT_EQ(static_cast<std::size_t>(1), frames.size());
                        if (frames.size() == 1)
                            AM_EXPECT(IsNear(frames[0], amEngine->GetAudioClock() - start));

                        StopAll(fillers);
                    } },
                  { 13 * kFrame, "check once promoted", [&]()
                    {
                        AM_EXPECT(IsPromoted(channel));
                        AM_EXPECT(!sounds.empty() && sounds == VoiceSounds(channel));
                        const std::vector<AmUInt64> frames = VoiceFrames(channel);
                        AM_EXPECT_EQ(static_cast<std::size_t>(1), frames.size());
                        if (frames.size() == 1)
                            AM_EXPECT(IsNear(frames[0], amEngine->GetAudioClock() - start));
                    } } });
            AM_EXPECT(outcome.error.empty());
            AM_EXPECT_EQ(1, ends.count);
            AM_EXPECT_EQ(1, stops.count);
            AM_EXPECT(IsNear(stops.clock, start + kToneFrames));
        }
    };

    AM_REGISTER_TEST(fidelity_engine, play_one_resumes_the_same_sound);

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, layered_switch_resumes_each_item)
    {
    public:
        void Run() override
        {
            std::vector<Channel> fillers;
            Channel channel;
            StopRecord ends;
            StopRecord stops;
            AmUInt64 start = 0;

            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(55 * kFrame),
                { { kFrame, "play",
                    [&]()
                    {
                        SetSwitch(kFirstSwitchStateName);
                        channel = PlaySwitch(kLayeredSwitchContainerName);
                        ListenTo(channel, ends, stops);
                        start = amEngine->GetAudioClock();
                    } },
                  { 3 * kFrame, "demote",
                    [&]()
                    {
                        fillers = FillRealChannels(1.0f);
                    } },
                  { 10 * kFrame, "promote",
                    [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                        AM_EXPECT_EQ(static_cast<std::size_t>(2), channel.GetState()->GetVirtualLayers().size());
                        StopAll(fillers);
                    } },
                  { 14 * kFrame, "check once promoted",
                    [&]()
                    {
                        AM_EXPECT(IsPromoted(channel));
                        const std::vector<AmUInt64> frames = VoiceFrames(channel);
                        AM_EXPECT_EQ(static_cast<std::size_t>(2), frames.size());
                        for (const AmUInt64 frame : frames)
                            AM_EXPECT(IsNear(frame, amEngine->GetAudioClock() - start));
                    } },
                  { 25 * kFrame, "check the looped one", [&]()
                    {
                        AM_EXPECT_EQ(static_cast<std::size_t>(1), VoiceFrames(channel).size());
                        AM_EXPECT_EQ(0, stops.count);
                    } } });
            AM_EXPECT(outcome.error.empty());
            AM_EXPECT_EQ(1, ends.count);
            AM_EXPECT_EQ(1, stops.count);
            AM_EXPECT(IsNear(stops.clock, start + 3 * kToneFrames));
        }
    };

    AM_REGISTER_TEST(fidelity_engine, layered_switch_resumes_each_item);

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, collection_starting_virtual_starts_at_once)
    {
    public:
        void Run() override
        {
            Channel channel;
            StopRecord ends;
            StopRecord stops;
            AmUInt64 start = 0;

            const auto check = [&]()
            {
                AM_EXPECT(IsVirtual(channel));
                const std::vector<AmUInt64> frames = VirtualFrames(channel);
                AM_EXPECT_EQ(static_cast<std::size_t>(1), frames.size());
                if (frames.size() == 1)
                    AM_EXPECT(IsNear(frames[0], amEngine->GetAudioClock() - start));
            };

            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(25 * kFrame),
                { { kFrame, "fill the real channels",
                    [&]()
                    {
                        AM_UNUSED(FillRealChannels(1.0f));
                    } },
                  { 3 * kFrame, "play",
                    [&]()
                    {
                        channel = PlayCollection(kPlayOneCollectionName);
                        ListenTo(channel, ends, stops);
                        start = amEngine->GetAudioClock();
                    } },
                  { 5 * kFrame, "check", check },
                  { 12 * kFrame, "check", check } });
            AM_EXPECT(outcome.error.empty());

            // It ended while virtual, on time.
            AM_EXPECT_EQ(1, ends.count);
            AM_EXPECT_EQ(1, stops.count);
            AM_EXPECT(IsNear(stops.clock, start + kToneFrames));
        }
    };

    AM_REGISTER_TEST(fidelity_engine, collection_starting_virtual_starts_at_once);

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, switch_container_starting_virtual_keeps_its_live_items)
    {
    public:
        void Run() override
        {
            std::vector<Channel> fillers;
            Channel channel;
            StopRecord ends;
            StopRecord stops;
            AmUInt64 start = 0;

            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(55 * kFrame),
                { { kFrame, "fill the real channels",
                    [&]()
                    {
                        SetSwitch(kFirstSwitchStateName);
                        fillers = FillRealChannels(1.0f);
                    } },
                  { 3 * kFrame, "play",
                    [&]()
                    {
                        channel = PlaySwitch(kLayeredSwitchContainerName);
                        ListenTo(channel, ends, stops);
                        start = amEngine->GetAudioClock();
                    } },
                  { 8 * kFrame, "check both items",
                    [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                        AM_EXPECT_EQ(static_cast<std::size_t>(2), VirtualFrames(channel).size());
                    } },
                  { 22 * kFrame, "check the looped one, then promote",
                    [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                        AM_EXPECT_EQ(static_cast<std::size_t>(1), VirtualFrames(channel).size());
                        StopAll(fillers);
                    } },
                  { 27 * kFrame, "check once promoted", [&]()
                    {
                        AM_EXPECT(IsPromoted(channel));
                        const std::vector<AmUInt64> frames = VoiceFrames(channel);
                        AM_EXPECT_EQ(static_cast<std::size_t>(1), frames.size());
                        if (frames.size() == 1)
                            AM_EXPECT(IsNear(frames[0], amEngine->GetAudioClock() - start - kToneFrames));
                    } } });
            AM_EXPECT(outcome.error.empty());
            AM_EXPECT_EQ(1, ends.count);
            AM_EXPECT_EQ(1, stops.count);
            AM_EXPECT(IsNear(stops.clock, start + 3 * kToneFrames));
        }
    };

    AM_REGISTER_TEST(fidelity_engine, switch_container_starting_virtual_keeps_its_live_items);

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, entry_pitch_counts_while_virtual)
    {
    public:
        void Run() override
        {
            Channel channel;
            AmUInt64 start = 0;

            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(12 * kFrame),
                { { kFrame, "fill the real channels",
                    [&]()
                    {
                        AM_UNUSED(FillRealChannels(1.0f));
                    } },
                  { 3 * kFrame, "play",
                    [&]()
                    {
                        channel = PlayCollection(kCollectionEntryName);
                        start = amEngine->GetAudioClock();
                    } },
                  { 8 * kFrame, "check", [&]()
                    {
                        const std::vector<AmUInt64> frames = VirtualFrames(channel);
                        AM_EXPECT_EQ(static_cast<std::size_t>(1), frames.size());
                        if (frames.size() == 1)
                            AM_EXPECT(IsNear(frames[0], 2 * (amEngine->GetAudioClock() - start)));
                    } } });
            AM_EXPECT(outcome.error.empty());
        }
    };

    AM_REGISTER_TEST(fidelity_engine, entry_pitch_counts_while_virtual);

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, layers_fading_out_are_not_captured)
    {
    public:
        void Run() override
        {
            Channel channel;
            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(14 * kFrame),
                { { kFrame, "play",
                    [&]()
                    {
                        SetSwitch(kFirstSwitchStateName);
                        channel = PlaySwitch(kSwitchContainerName);
                    } },
                  { 5 * kFrame, "switch",
                    [&]()
                    {
                        SetSwitch(kSecondSwitchStateName);
                    } },
                  { 7 * kFrame, "demote during the fade",
                    [&]()
                    {
                        AM_EXPECT_EQ(static_cast<std::size_t>(2), channel.GetState()->GetRealChannel().GetMixerLayerIds().size());
                        AM_UNUSED(FillRealChannels(1.0f));
                    } },
                  { 11 * kFrame, "check", [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                        const std::vector<VirtualLayer>& layers = channel.GetState()->GetVirtualLayers();
                        AM_EXPECT_EQ(static_cast<std::size_t>(1), layers.size());
                        if (layers.size() == 1)
                            AM_EXPECT(layers[0].GetSound()->GetName() == AmString(kGlideSoundName));
                    } } });
            AM_EXPECT(outcome.error.empty());
        }
    };

    AM_REGISTER_TEST(fidelity_engine, layers_fading_out_are_not_captured);

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, late_release_refines_its_own_layer)
    {
    public:
        void Run() override
        {
            Channel channel;
            AmUInt64 start = 0;
            AmUInt64 demotion = 0;

            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(28 * kFrame),
                { { kFrame, "play",
                    [&]()
                    {
                        SetSwitch(kFirstSwitchStateName);
                        channel = PlaySwitch(kEntryFadesSwitchContainerName);
                        start = amEngine->GetAudioClock();
                    } },
                  { 20 * kFrame, "demote",
                    [&]()
                    {
                        AM_UNUSED(FillRealChannels(1.0f));
                        demotion = amEngine->GetAudioClock();
                    } },
                  { 24 * kFrame, "check", [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                        AM_EXPECT_EQ(static_cast<std::size_t>(2), channel.GetState()->GetVirtualLayers().size());

                        const AmUInt64 now = amEngine->GetAudioClock();
                        for (const VirtualLayer& layer : channel.GetState()->GetVirtualLayers())
                        {
                            // Refined: the voice was heard until the end of its fade.
                            AM_EXPECT(layer.cursor.GetAnchorClock() > demotion);
                            AM_EXPECT_EQ(static_cast<AmUInt32>(kAmInvalidObjectId), layer.releasedLayerId);

                            // The looped tone is in its second pass, the other loop in its first one.
                            const bool isTone = layer.GetSound()->GetName() == AmString(kLoopedToneName);
                            AM_EXPECT(IsNear(layer.cursor.PositionAt(now), now - start - (isTone ? kToneFrames : 0)));
                            AM_EXPECT(layer.passesLeft == (isTone ? 2U : layer.GetSound()->GetLoopCount()));
                        }
                    } } });
            AM_EXPECT(outcome.error.empty());
        }
    };

    AM_REGISTER_TEST(fidelity_engine, late_release_refines_its_own_layer);

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, unloading_the_bank_of_a_virtual_container_stops_it_once)
    {
    public:
        void Run() override
        {
            for (const bool isCollection : { true, false })
                for (const bool demoted : { true, false })
                    Check(isCollection, demoted);
        }

    private:
        void Check(bool isCollection, bool demoted)
        {
            std::vector<Channel> fillers;
            Channel channel;
            StopRecord stops;

            const auto play = [&]()
            {
                channel = isCollection ? PlayCollection(kPlayOneCollectionName) : PlaySwitch(kLayeredSwitchContainerName);
                channel.On(eChannelEvent_Stop, &RecordStop, &stops);
            };

            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(30 * kFrame),
                { { kFrame, "play",
                    [&]()
                    {
                        SetSwitch(kFirstSwitchStateName);
                        if (demoted)
                            play();
                    } },
                  { 3 * kFrame, "fill the real channels",
                    [&]()
                    {
                        fillers = FillRealChannels(1.0f);
                    } },
                  { 5 * kFrame, "play",
                    [&]()
                    {
                        if (!demoted)
                            play();
                    } },
                  { 9 * kFrame, "unload",
                    [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                        AM_EXPECT_EQ(static_cast<std::size_t>(isCollection ? 1 : 2), channel.GetState()->GetVirtualLayers().size());
                        AM_EXPECT_EQ(0, stops.count);

                        // A sound on a real channel outlives its bank.
                        StopAll(fillers);
                        amEngine->UnloadSoundBank(AM_OS_STRING("fidelity.ambank"));
                        AM_EXPECT(amEngine->GetCollectionHandle(kPlayOneCollectionName) == nullptr);
                        AM_EXPECT(amEngine->GetSwitchContainerHandle(kLayeredSwitchContainerName) == nullptr);
                    } },
                  { 14 * kFrame, "reload and play", [&]()
                    {
                        AM_EXPECT_EQ(1, stops.count);

                        AM_EXPECT(amEngine->LoadSoundBank(AM_OS_STRING("fidelity.ambank")));
                        amEngine->StartLoadSoundFiles();
                        while (!amEngine->TryFinalizeLoadSoundFiles())
                            Thread::Sleep(1);

                        SetSwitch(kFirstSwitchStateName);
                        AM_UNUSED(isCollection ? PlayCollection(kPlayOneCollectionName) : PlaySwitch(kLayeredSwitchContainerName));
                    } } });
            AM_EXPECT(outcome.error.empty());
            AM_EXPECT_EQ(1, stops.count);
            AM_EXPECT_EQ(0.0f, PeakBetween(outcome, 11 * kFrame, 14 * kFrame));
            AM_EXPECT(PeakBetween(outcome, 17 * kFrame, 25 * kFrame) > 0.05f);
        }
    };

    AM_REGISTER_TEST(fidelity_engine, unloading_the_bank_of_a_virtual_container_stops_it_once);

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, promotion_that_cannot_open_its_file_stops_once)
    {
    public:
        void Run() override
        {
            namespace fs = std::filesystem;

            const fs::path assets = fs::temp_directory_path() / "amplitude_promotion_without_file";
            fs::remove_all(assets);
            fs::copy(kDefaultAssetsPath, assets, fs::copy_options::recursive);

            std::vector<Channel> fillers;
            Channel channel;
            StopRecord stops;

            const RenderOutcome outcome = Render(
                assets, SmallBlocks(50 * kFrame),
                { { kFrame, "play",
                    [&]()
                    {
                        channel = amEngine->Play(amEngine->GetSoundHandle("fidelity.loop_sine_48000_stream"), kVector3Zero, 0.5f);
                        channel.On(eChannelEvent_Stop, &RecordStop, &stops);
                    } },
                  { 5 * kFrame, "demote",
                    [&]()
                    {
                        AM_EXPECT(channel.GetState()->IsReal());
                        fillers = FillRealChannels(1.0f);
                    } },
                  { 10 * kFrame, "remove the file, then promote",
                    [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                        AM_EXPECT_EQ(0, stops.count);
                        AM_EXPECT(fs::remove(assets / "data" / "fidelity" / "loop_sine_48000.wav"));
                        StopAll(fillers);
                    } },
                  { 40 * kFrame, "check", [&]()
                    {
                        AM_EXPECT_EQ(1, stops.count);
                        AM_EXPECT_NOT(channel.Playing());
                    } } });
            AM_EXPECT(outcome.error.empty());
            AM_EXPECT_EQ(1, stops.count);

            fs::remove_all(assets);
        }
    };

    AM_REGISTER_TEST(fidelity_engine, promotion_that_cannot_open_its_file_stops_once);

    // The clock may go past the end of the last layer after the state of the channel was updated, and before its promotion.
    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, promotion_of_an_ended_container_does_not_restart_it)
    {
    public:
        void Run() override
        {
            for (const bool isCollection : { true, false })
            {
                std::vector<Channel> fillers;
                Channel channel;
                StopRecord ends;
                StopRecord stops;
                StopRecord begins;
                StopRecord resumes;

                std::vector<TimedAction> actions = { { kFrame, "fill the real channels",
                                                       [&]()
                                                       {
                                                           SetSwitch(kFirstSwitchStateName);
                                                           fillers = FillRealChannels(1.0f);
                                                       } },
                                                     { 3 * kFrame, "play", [&]()
                                                       {
                                                           channel = isCollection ? PlayCollection(kPlayOneCollectionName)
                                                                                  : PlaySwitch(kOneShotSwitchContainerName);
                                                           ListenTo(channel, ends, stops);
                                                           channel.On(eChannelEvent_Begin, &RecordStop, &begins);
                                                           channel.On(eChannelEvent_Resume, &RecordStop, &resumes);
                                                       } } };

                bool promoted = false;
                for (std::uint64_t frame = 10; frame < 25; ++frame)
                    actions.push_back(
                        { frame * kFrame, "promote once ended", [&]()
                          {
                              if (promoted || !IsVirtual(channel) || channel.GetState()->GetVirtualLayers().empty() ||
                                  !channel.GetState()->GetVirtualLayers()[0].cursor.HasEnded(amEngine->GetAudioClock()))
                                  return;

                              promoted = true;
                              AM_EXPECT_EQ(0, stops.count);
                              channel.GetState()->Devirtualize(fillers.back().GetState());
                              AM_EXPECT(channel.GetState()->GetRealChannel().GetMixerLayerIds().empty());
                              AM_EXPECT(channel.GetState()->Stopped());
                          } });

                const RenderOutcome outcome = Render(kDefaultAssetsPath, SmallBlocks(35 * kFrame), std::move(actions));
                AM_EXPECT(outcome.error.empty());
                AM_EXPECT(promoted);
                AM_EXPECT_EQ(0, begins.count);
                AM_EXPECT_EQ(0, resumes.count);
                AM_EXPECT_EQ(1, ends.count);
                AM_EXPECT_EQ(1, stops.count);
            }
        }
    };

    AM_REGISTER_TEST(fidelity_engine, promotion_of_an_ended_container_does_not_restart_it);

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, container_waiting_for_its_switch_waits_while_virtual)
    {
    public:
        void Run() override
        {
            std::vector<Channel> fillers;
            Channel channel;
            StopRecord ends;
            StopRecord stops;

            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(45 * kFrame),
                { { kFrame, "fill the real channels",
                    [&]()
                    {
                        SetSwitch(kSecondSwitchStateName);
                        fillers = FillRealChannels(1.0f);
                    } },
                  { 3 * kFrame, "play",
                    [&]()
                    {
                        channel = PlaySwitch(kLayeredSwitchContainerName);
                        ListenTo(channel, ends, stops);
                    } },
                  { 10 * kFrame, "pause and resume",
                    [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                        AM_EXPECT(channel.GetState()->GetVirtualLayers().empty());
                        channel.Pause(0.0);
                        AM_EXPECT(channel.GetPlaybackState() == eChannelPlaybackState_Paused);
                    } },
                  { 14 * kFrame, "resume",
                    [&]()
                    {
                        channel.Resume(0.0);
                        AM_EXPECT(channel.Playing());
                    } },
                  { 18 * kFrame, "promote",
                    [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                        StopAll(fillers);
                    } },
                  { 25 * kFrame, "switch to a state with sounds",
                    [&]()
                    {
                        AM_EXPECT(IsPromoted(channel));
                        AM_EXPECT(channel.Playing());
                        AM_EXPECT_EQ(0, ends.count);
                        AM_EXPECT_EQ(0, stops.count);
                        SetSwitch(kFirstSwitchStateName);
                    } },
                  { 40 * kFrame, "check", [&]()
                    {
                        AM_EXPECT_EQ(0, stops.count);
                    } } });
            AM_EXPECT(outcome.error.empty());
            AM_EXPECT_EQ(0.0f, PeakBetween(outcome, 21 * kFrame, 25 * kFrame));
            AM_EXPECT(PeakBetween(outcome, 32 * kFrame, 38 * kFrame) > 0.05f);
        }
    };

    AM_REGISTER_TEST(fidelity_engine, container_waiting_for_its_switch_waits_while_virtual);

    // The old voice still fades out when the new one starts: both belong to the channel, and only the new one counts.
    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, promotion_keeps_the_voice_still_releasing)
    {
    public:
        void Run() override
        {
            Channel channel;
            StopRecord stops;
            AmTime position = 0.0;

            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(12 * kFrame),
                { { kFrame, "play",
                    [&]()
                    {
                        channel = amEngine->Play(amEngine->GetSoundHandle(kPositionalSineName), AmVector3{ 0.0f, 1.0f, 0.0f }, 0.5f);
                        channel.On(eChannelEvent_Stop, &RecordStop, &stops);
                    } },
                  { 5 * kFrame, "demote and promote at once",
                    [&]()
                    {
                        ChannelInternalState* state = channel.GetState();
                        const std::vector<AmUInt32> released = state->GetRealChannel().GetMixerLayerIds();
                        position = channel.GetPlaybackPosition();
                        AM_EXPECT(position > 0.0);

                        state->Demote();
                        AM_EXPECT(state->IsVirtual());
                        AM_EXPECT(state->Promote());

                        AM_EXPECT_EQ(static_cast<std::size_t>(1), released.size());
                        AM_EXPECT_EQ(static_cast<std::size_t>(2), state->GetRealChannel().GetMixerLayerIds().size());
                        AM_EXPECT(!released.empty() && state->GetRealChannel().IsLayerStopping(released[0]));

                        // Still a channel with a single sound.
                        AM_EXPECT(std::abs(channel.GetPlaybackPosition() - position) < 20.0);
                        AM_EXPECT(channel.SetPlaybackPosition(500.0));
                    } },
                  { 9 * kFrame, "check", [&]()
                    {
                        AM_EXPECT_EQ(static_cast<std::size_t>(1), channel.GetState()->GetRealChannel().GetMixerLayerIds().size());
                        AM_EXPECT(channel.Playing());
                        AM_EXPECT(channel.GetPlaybackPosition() > 500.0);
                        AM_EXPECT_EQ(0, stops.count);
                    } } });
            AM_EXPECT(outcome.error.empty());
        }
    };

    AM_REGISTER_TEST(fidelity_engine, promotion_keeps_the_voice_still_releasing);

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, promotion_during_a_fade_in_goes_on_with_the_fade)
    {
    public:
        void Run() override
        {
            // Long enough to still be running when the channel is promoted. In milliseconds.
            constexpr AmTime kFade = 800.0;

            std::vector<Channel> fillers;
            Channel channel;
            StopRecord stops;
            StopRecord resumes;

            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(80 * kFrame),
                { { kFrame, "play",
                    [&]()
                    {
                        channel = amEngine->Play(amEngine->GetSoundHandle(kPositionalSineName), AmVector3{ 0.0f, 1.0f, 0.0f }, 0.5f);
                        channel.On(eChannelEvent_Stop, &RecordStop, &stops);
                        channel.On(eChannelEvent_Resume, &RecordStop, &resumes);
                    } },
                  { 4 * kFrame, "pause",
                    [&]()
                    {
                        channel.Pause(0.0);
                    } },
                  { 8 * kFrame, "fade in",
                    [&]()
                    {
                        channel.Resume(kFade);
                        AM_EXPECT(channel.GetPlaybackState() == eChannelPlaybackState_FadingIn);
                    } },
                  { 10 * kFrame, "demote",
                    [&]()
                    {
                        fillers = FillRealChannels(1.0f);
                    } },
                  { 14 * kFrame, "promote",
                    [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                        AM_EXPECT(channel.GetPlaybackState() == eChannelPlaybackState_FadingIn);
                        StopAll(fillers);
                    } },
                  { 20 * kFrame, "check once promoted",
                    [&]()
                    {
                        AM_EXPECT(IsPromoted(channel));
                        AM_EXPECT_EQ(static_cast<std::size_t>(1), VoiceFrames(channel).size());
                        AM_EXPECT(channel.GetPlaybackState() == eChannelPlaybackState_FadingIn);
                    } },
                  { 70 * kFrame, "check once faded in", [&]()
                    {
                        AM_EXPECT(channel.GetPlaybackState() == eChannelPlaybackState_Playing);
                        AM_EXPECT_EQ(0, stops.count);
                    } } });
            AM_EXPECT(outcome.error.empty());
            AM_EXPECT_EQ(1, resumes.count);

            // Quiet at first, and at its full gain once the fade of the game would have ended (56 frames).
            const float full = PeakBetween(outcome, 65 * kFrame, 75 * kFrame);
            AM_EXPECT(full > 0.0f);
            AM_EXPECT(PeakBetween(outcome, 18 * kFrame, 22 * kFrame) > 0.0f);
            AM_EXPECT(PeakBetween(outcome, 18 * kFrame, 22 * kFrame) < 0.5f * full);
            AM_EXPECT(PeakBetween(outcome, 58 * kFrame, 60 * kFrame) > 0.95f * full);
        }
    };

    AM_REGISTER_TEST(fidelity_engine, promotion_during_a_fade_in_goes_on_with_the_fade);

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, first_voice_ignores_the_occlusion_of_its_mixer_layer)
    {
    public:
        void Run() override
        {
            const std::vector<std::function<Channel()>> plays = {
                []()
                {
                    return amEngine->Play(amEngine->GetSoundHandle(kPositionalSineName), AmVector3{ 0.0f, 1.0f, 0.0f }, 0.5f);
                },
                []()
                {
                    return PlayCollection(kPlayAllCollectionName);
                },
                []()
                {
                    SetSwitch(kFirstSwitchStateName);
                    return PlaySwitch(kSwitchContainerName);
                },
            };

            for (const std::function<Channel()>& play : plays)
            {
                const float expected = PeakAfter(0.0f, play);
                AM_EXPECT(expected > 0.0f);
                AM_EXPECT(std::abs(PeakAfter(1.0f, play) - expected) < 0.05f * expected);
            }

            // Set before the first voice starts, it applies from there.
            const auto occluded = [&]()
            {
                const Channel channel = plays[0]();
                channel.GetState()->SetOcclusion(1.0f);
                return channel;
            };
            AM_EXPECT(PeakAfter(0.0f, occluded) < 0.05f * PeakAfter(0.0f, plays[0]));
        }

    private:
        /// Peak of a sound played once every mixer layer was used by a sound with the given occlusion and obstruction.
        float PeakAfter(float occlusion, const std::function<Channel()>& play)
        {
            constexpr std::uint64_t kRounds = kAmplimixLayersCount / kRealChannelCount + 1;
            constexpr std::uint64_t kRoundFrames = 5;
            constexpr std::uint64_t kStart = (kRounds + 1) * kRoundFrames * kFrame;

            std::vector<Channel> previous;
            std::vector<TimedAction> actions;
            for (std::uint64_t round = 0; round < kRounds; ++round)
            {
                const std::uint64_t at = (round * kRoundFrames + 1) * kFrame;
                actions.push_back(
                    { at, "play", [&]()
                      {
                          previous = FillRealChannels(0.01f);
                      } });
                actions.push_back(
                    { at + kFrame, "occlude and stop", [&, occlusion]()
                      {
                          for (const Channel& sound : previous)
                          {
                              sound.GetState()->SetOcclusion(occlusion);
                              sound.GetState()->SetObstruction(occlusion);
                              sound.Stop(0.0);
                          }
                      } });
            }

            actions.push_back(
                { kStart, "play", [&]()
                  {
                      AM_UNUSED(play());
                  } });

            const RenderOutcome outcome = Render(kDefaultAssetsPath, SmallBlocks(kStart + 14 * kFrame), std::move(actions));
            AM_EXPECT(outcome.error.empty());
            return PeakBetween(outcome, kStart + 2400, kStart + 8000);
        }
    };

    AM_REGISTER_TEST(fidelity_engine, first_voice_ignores_the_occlusion_of_its_mixer_layer);

    // With a full pool, a louder sound starts virtual and takes a real channel in the same frame: nobody should hear the detour.
    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, start_that_steals_a_real_channel_keeps_its_attack)
    {
    public:
        void Run() override
        {
            const std::vector<std::function<Channel()>> plays = {
                []()
                {
                    return amEngine->Play(amEngine->GetSoundHandle(kFirstToneName), kVector3Zero, 1.0f);
                },
                []()
                {
                    return amEngine->Play(amEngine->GetSoundHandle("fidelity.loop_sine_48000_stream"), kVector3Zero, 1.0f);
                },
                []()
                {
                    return PlayCollection(kPlayAllCollectionName, 1.0f);
                },
                []()
                {
                    SetSwitch(kFirstSwitchStateName);
                    return PlaySwitch(kLayeredSwitchContainerName, 1.0f);
                },
            };

            for (const std::function<Channel()>& play : plays)
            {
                const Attack expected = Record(false, false, play);
                AM_EXPECT(expected.Peak() > 0.1f);

                for (const bool clockMoves : { false, true })
                    AM_EXPECT(Record(true, clockMoves, play).IsLike(expected));
            }

            // A scheduled start is still heard at its frame.
            const auto scheduled = [&]()
            {
                const Channel channel = plays[2]();
                AM_EXPECT(channel.ScheduleStart(amEngine->GetAudioClock() + 3000));
                return channel;
            };
            const Attack expectedSchedule = Record(false, false, scheduled);
            const Attack schedule = Record(true, false, scheduled);
            AM_EXPECT(schedule.IsLike(expectedSchedule));
            AM_EXPECT_EQ(expectedSchedule.onset, schedule.onset);

            // So is the fade-in asked by the game.
            const auto fadedIn = [&]()
            {
                const Channel channel = plays[2]();
                channel.Pause(0.0);
                channel.Resume(50.0);
                return channel;
            };
            const Attack expectedFade = Record(false, false, fadedIn);
            AM_EXPECT(expectedFade.Peak() < 0.5f * Record(false, false, plays[2]).Peak());
            AM_EXPECT(Record(true, false, fadedIn).IsLike(expectedFade));
        }

    private:
        /// The first 10 ms of a sound.
        struct Attack
        {
            std::size_t onset = 0;
            std::vector<float> samples;

            [[nodiscard]] float Peak() const
            {
                float peak = 0.0f;
                for (const float sample : samples)
                    peak = std::max(peak, std::abs(sample));

                return peak;
            }

            [[nodiscard]] bool IsLike(const Attack& other) const
            {
                if (samples.empty() || samples.size() != other.samples.size())
                    return false;

                for (std::size_t i = 0; i < samples.size(); ++i)
                    if (std::abs(samples[i] - other.samples[i]) > 0.001f)
                        return false;

                return true;
            }
        };

        /// Plays a sound, over a pool filled with silent ones or not. The clock can move between its start and its promotion.
        Attack Record(bool fullPool, bool clockMoves, const std::function<Channel()>& play)
        {
            Channel channel;
            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(20 * kFrame),
                { { kFrame, "fill the real channels",
                    [&]()
                    {
                        if (fullPool)
                            AM_UNUSED(FillRealChannels(0.0f));
                    } },
                  { 4 * kFrame, "play",
                    [&]()
                    {
                        channel = play();
                        AM_EXPECT_EQ(!fullPool, channel.GetState()->IsReal());

                        if (clockMoves)
                            AM_EXPECT(amEngine->OnNextFrame(
                                [](AmTime)
                                {
                                    AudioBuffer* out = nullptr;
                                    amEngine->GetMixer()->Mix(&out, 256);
                                }));
                    } },
                  { 5 * kFrame, "check", [&]()
                    {
                        AM_EXPECT(channel.GetState()->IsReal());
                    } } });
            AM_EXPECT(outcome.error.empty());

            Attack attack;
            if (outcome.capture.channels.empty())
                return attack;

            const std::vector<float>& samples = outcome.capture.channels[0];
            const auto onset = std::ranges::find_if(
                samples,
                [](float sample)
                {
                    return sample != 0.0f;
                });

            attack.onset = static_cast<std::size_t>(onset - samples.begin());
            if (samples.end() - onset >= 480)
                attack.samples.assign(onset, onset + 480);

            return attack;
        }
    };

    AM_REGISTER_TEST(fidelity_engine, start_that_steals_a_real_channel_keeps_its_attack);

    // The voice of a demoted channel ends inside its last fade, in a block rendered after the voice events of the frame were
    // dispatched: the channel ends by itself in that frame, and hears about its voice in the next one.
    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, demotion_right_before_the_end_ends_once)
    {
    public:
        void Run() override
        {
            for (const bool isCollection : { true, false })
            {
                std::vector<Channel> fillers;
                Channel channel;
                StopRecord ends;
                StopRecord stops;

                const auto mix = []()
                {
                    AudioBuffer* out = nullptr;
                    amEngine->GetMixer()->Mix(&out, 256);
                };

                const RenderOutcome outcome = Render(
                    kDefaultAssetsPath, SmallBlocks(20 * kFrame),
                    { { kFrame, "play",
                        [&]()
                        {
                            channel = isCollection ? PlayCollection(kPlayOneCollectionName, 1.0f)
                                                   : amEngine->Play(amEngine->GetSoundHandle(kFirstToneName), kVector3Zero, 1.0f);
                            ListenTo(channel, ends, stops);
                            fillers = FillRealChannels(0.5f);
                        } },
                      { 4 * kFrame, "demote right before the end",
                        [&]()
                        {
                            const auto filler = std::ranges::find_if(fillers, IsVirtual);
                            AM_EXPECT(channel.GetState()->IsReal());
                            AM_EXPECT(filler != fillers.end());
                            if (filler == fillers.end())
                                return;

                            std::vector<AmUInt64> frames = VoiceFrames(channel);
                            for (int i = 0; i < 100 && frames.size() == 1 && frames[0] + 400 < kToneFrames; ++i)
                            {
                                mix();
                                frames = VoiceFrames(channel);
                            }
                            AM_EXPECT(frames.size() == 1 && frames[0] < kToneFrames);

                            filler->GetState()->Devirtualize(channel.GetState());
                            AM_EXPECT(IsVirtual(channel));

                            AM_EXPECT(amEngine->OnNextFrame(
                                [&](AmTime)
                                {
                                    AM_EXPECT_EQ(0, ends.count);
                                    mix();
                                    mix();
                                }));
                        } },
                      { 10 * kFrame, "check", [&]()
                        {
                            AM_EXPECT_EQ(1, ends.count);
                            AM_EXPECT_EQ(1, stops.count);
                        } } });
                AM_EXPECT(outcome.error.empty());
            }
        }
    };

    AM_REGISTER_TEST(fidelity_engine, demotion_right_before_the_end_ends_once);
} // namespace SparkyStudios::Audio::Amplitude::Tests
