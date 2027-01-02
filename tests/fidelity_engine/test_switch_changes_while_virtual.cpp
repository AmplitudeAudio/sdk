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
#include <limits>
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
        void SetSwitch(const char* state)
        {
            amEngine->GetSwitchHandle(kSwitchName)->SetState(AmString(state));
        }

        Channel PlaySwitch(const char* name, float gain = 0.5f)
        {
            return amEngine->Play(amEngine->GetSwitchContainerHandle(name), kVector3Zero, gain);
        }

        /// The frame the only layer of a virtual channel which plays the given sound is at. Far from any other when it is not alone.
        AmUInt64 FrameOf(const Channel& channel, const char* sound)
        {
            std::vector<AmUInt64> frames;
            for (const VirtualLayer& layer : channel.GetState()->GetVirtualLayers())
                if (layer.GetSound()->GetName() == AmString(sound))
                    frames.push_back(layer.cursor.PositionAt(amEngine->GetAudioClock()));

            return frames.size() == 1 ? frames[0] : std::numeric_limits<AmUInt64>::max();
        }

        /// The loop of kSharedSoundSwitchContainerName and kSwitchContainerName.
        constexpr const char* kLoopName = "fidelity.loop_sine_48000";
    } // namespace

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, switch_change_swaps_virtual_layers)
    {
    public:
        void Run() override
        {
            std::vector<Channel> fillers;
            Channel channel;
            StopRecord ends;
            StopRecord stops;
            AmUInt64 secondState = 0;
            AmUInt64 thirdState = 0;

            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(40 * kFrame),
                { { kFrame, "play",
                    [&]()
                    {
                        SetSwitch(kFirstSwitchStateName);
                        channel = PlaySwitch(kSharedSoundSwitchContainerName);
                        ListenTo(channel, ends, stops);
                    } },
                  { 4 * kFrame, "demote",
                    [&]()
                    {
                        fillers = FillRealChannels(1.0f);
                    } },
                  { 10 * kFrame, "second state",
                    [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                        AM_EXPECT(IsNear(FrameOf(channel, kLoopName), 9 * kFrame));
                        SetSwitch(kSecondSwitchStateName);
                        secondState = amEngine->GetAudioClock();
                    } },
                  { 16 * kFrame, "the loop has another entry there and starts over, then third state",
                    [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                        AM_EXPECT(IsNear(FrameOf(channel, kLoopName), amEngine->GetAudioClock() - secondState));
                        SetSwitch(kThirdSwitchStateName);
                        thirdState = amEngine->GetAudioClock();
                    } },
                  { 18 * kFrame, "the loop goes on, and two tones start",
                    [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                        const AmUInt64 now = amEngine->GetAudioClock();
                        AM_EXPECT(
                            std::abs(static_cast<double>(FrameOf(channel, kLoopName)) - static_cast<double>(now - secondState)) < 800.0);

                        const std::vector<AmUInt64> frames = VirtualFrames(channel);
                        AM_EXPECT_EQ(static_cast<std::size_t>(3), frames.size());
                        for (std::size_t i = 0; i + 1 < frames.size(); ++i)
                            AM_EXPECT(IsNear(frames[i], now - thirdState));

                        StopAll(fillers);
                    } },
                  { 23 * kFrame, "all of them resume",
                    [&]()
                    {
                        AM_EXPECT(IsPromoted(channel));
                        const AmUInt64 now = amEngine->GetAudioClock();
                        const std::vector<AmUInt64> frames = VoiceFrames(channel);
                        AM_EXPECT_EQ(static_cast<std::size_t>(3), frames.size());
                        for (std::size_t i = 0; i < frames.size(); ++i)
                            AM_EXPECT(IsNear(frames[i], now - (i == 2 ? secondState : thirdState)));

                        fillers = FillRealChannels(1.0f);
                    } },
                  { 27 * kFrame, "first state",
                    [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                        AM_EXPECT_EQ(static_cast<std::size_t>(3), VirtualFrames(channel).size());
                        SetSwitch(kFirstSwitchStateName);
                    } },
                  { 29 * kFrame, "only the loop is left, and goes on: entries are matched by their object", [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                        AM_EXPECT_EQ(static_cast<std::size_t>(1), VirtualFrames(channel).size());
                        AM_EXPECT(IsNear(FrameOf(channel, kLoopName), amEngine->GetAudioClock() - secondState));
                        AM_EXPECT_EQ(0, ends.count);
                        AM_EXPECT_EQ(0, stops.count);
                    } } });
            AM_EXPECT(outcome.error.empty());
        }
    };

    AM_REGISTER_TEST(fidelity_engine, switch_change_swaps_virtual_layers);

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, empty_state_keeps_a_virtual_container_alive)
    {
    public:
        void Run() override
        {
            Channel channel;
            StopRecord ends;
            StopRecord stops;

            const auto checkSilent = [&]()
            {
                AM_EXPECT(IsVirtual(channel));
                AM_EXPECT(channel.GetState()->GetVirtualLayers().empty());
                AM_EXPECT_EQ(0, ends.count);
                AM_EXPECT_EQ(0, stops.count);
            };

            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(40 * kFrame),
                { { kFrame, "fill the real channels",
                    [&]()
                    {
                        SetSwitch(kFirstSwitchStateName);
                        AM_UNUSED(FillRealChannels(1.0f));
                    } },
                  { 3 * kFrame, "play",
                    [&]()
                    {
                        channel = PlaySwitch(kLayeredSwitchContainerName);
                        ListenTo(channel, ends, stops);
                    } },
                  { 8 * kFrame, "silent state",
                    [&]()
                    {
                        AM_EXPECT_EQ(static_cast<std::size_t>(2), VirtualFrames(channel).size());
                        SetSwitch(kSecondSwitchStateName);
                    } },
                  { 12 * kFrame, "pause",
                    [&]()
                    {
                        checkSilent();
                        channel.Pause(0.0);
                        AM_EXPECT(channel.GetPlaybackState() == eChannelPlaybackState_Paused);
                    } },
                  { 16 * kFrame, "resume",
                    [&]()
                    {
                        checkSilent();
                        channel.Resume(0.0);
                        AM_EXPECT(channel.Playing());
                    } },
                  { 20 * kFrame, "first state",
                    [&]()
                    {
                        checkSilent();
                        SetSwitch(kFirstSwitchStateName);
                    } },
                  { 22 * kFrame, "both items start over, then pause",
                    [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                        const std::vector<AmUInt64> frames = VirtualFrames(channel);
                        AM_EXPECT_EQ(static_cast<std::size_t>(2), frames.size());
                        for (const AmUInt64 frame : frames)
                            AM_EXPECT(IsNear(frame, 2 * kFrame));

                        // Followed once it is resumed.
                        channel.Pause(0.0);
                        SetSwitch(kSecondSwitchStateName);
                    } },
                  { 25 * kFrame, "resume",
                    [&]()
                    {
                        AM_EXPECT_EQ(static_cast<std::size_t>(2), VirtualFrames(channel).size());
                        channel.Resume(0.0);
                    } },
                  { 27 * kFrame, "check", checkSilent } });
            AM_EXPECT(outcome.error.empty());
        }
    };

    AM_REGISTER_TEST(fidelity_engine, empty_state_keeps_a_virtual_container_alive);

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, one_shot_virtual_container_ends_once)
    {
    public:
        void Run() override
        {
            Channel channel;
            StopRecord ends;
            StopRecord stops;
            AmUInt64 start = 0;

            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(30 * kFrame),
                { { kFrame, "fill the real channels",
                    [&]()
                    {
                        SetSwitch(kFirstSwitchStateName);
                        AM_UNUSED(FillRealChannels(1.0f));
                    } },
                  { 3 * kFrame, "play",
                    [&]()
                    {
                        channel = PlaySwitch(kOneShotSwitchContainerName);
                        ListenTo(channel, ends, stops);
                        start = amEngine->GetAudioClock();
                    } },
                  { 10 * kFrame, "check",
                    [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                        AM_EXPECT_EQ(0, stops.count);
                    } },
                  { 28 * kFrame, "check", [&]()
                    {
                        AM_EXPECT_EQ(1, ends.count);
                        AM_EXPECT_EQ(1, stops.count);
                    } } });
            AM_EXPECT(outcome.error.empty());
            AM_EXPECT_EQ(1, ends.count);
            AM_EXPECT_EQ(1, stops.count);

            // Seen on the next frame of the game, fired on the one after, and the clock moves by blocks.
            AM_EXPECT(stops.clock >= start + kToneFrames && stops.clock <= start + kToneFrames + 2 * kFrame + 256);
        }
    };

    AM_REGISTER_TEST(fidelity_engine, one_shot_virtual_container_ends_once);

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, update_on_play_keeps_its_state)
    {
    public:
        void Run() override
        {
            std::vector<Channel> fillers;
            Channel channel;
            AmUInt64 start = 0;

            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(25 * kFrame),
                { { kFrame, "fill the real channels",
                    [&]()
                    {
                        SetSwitch(kFirstSwitchStateName);
                        fillers = FillRealChannels(1.0f);
                    } },
                  { 3 * kFrame, "play",
                    [&]()
                    {
                        channel = PlaySwitch(kOnPlaySwitchContainerName);
                        start = amEngine->GetAudioClock();
                    } },
                  { 6 * kFrame, "switch",
                    [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                        SetSwitch(kSecondSwitchStateName);
                    } },
                  { 12 * kFrame, "check while virtual, then promote",
                    [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                        AM_EXPECT(IsNear(FrameOf(channel, kLoopName), amEngine->GetAudioClock() - start));
                        StopAll(fillers);
                    } },
                  { 18 * kFrame, "check once promoted", [&]()
                    {
                        AM_EXPECT(IsPromoted(channel));
                        const std::vector<AmUInt64> frames = VoiceFrames(channel);
                        AM_EXPECT_EQ(static_cast<std::size_t>(1), frames.size());
                        if (frames.size() == 1)
                            AM_EXPECT(IsNear(frames[0], amEngine->GetAudioClock() - start));
                    } } });
            AM_EXPECT(outcome.error.empty());
        }
    };

    AM_REGISTER_TEST(fidelity_engine, update_on_play_keeps_its_state);

    // The last item ends in the frame that sees the new state: the container goes on with it.
    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, switch_change_comes_before_the_end_of_a_virtual_container)
    {
    public:
        void Run() override
        {
            Channel channel;
            StopRecord ends;
            StopRecord stops;

            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(20 * kFrame),
                { { kFrame, "fill the real channels",
                    [&]()
                    {
                        SetSwitch(kFirstSwitchStateName);
                        AM_UNUSED(FillRealChannels(1.0f));
                    } },
                  { 3 * kFrame, "play",
                    [&]()
                    {
                        channel = PlaySwitch(kOneShotSwitchContainerName);
                        ListenTo(channel, ends, stops);
                    } },
                  { 10 * kFrame, "switch once the clock is past the end",
                    [&]()
                    {
                        const std::vector<VirtualLayer>& layers = channel.GetState()->GetVirtualLayers();
                        AM_EXPECT_EQ(static_cast<std::size_t>(1), layers.size());
                        for (int i = 0; i < 100 && !layers.empty() && !layers[0].cursor.HasEnded(amEngine->GetAudioClock()); ++i)
                        {
                            AudioBuffer* out = nullptr;
                            amEngine->GetMixer()->Mix(&out, 256);
                        }

                        AM_EXPECT(!layers.empty() && layers[0].cursor.HasEnded(amEngine->GetAudioClock()));
                        SetSwitch(kSecondSwitchStateName);
                    } },
                  { 14 * kFrame, "check", [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                        AM_EXPECT(IsNear(FrameOf(channel, kLoopName), 4 * kFrame));
                        AM_EXPECT_EQ(0, ends.count);
                        AM_EXPECT_EQ(0, stops.count);
                    } } });
            AM_EXPECT(outcome.error.empty());
        }
    };

    AM_REGISTER_TEST(fidelity_engine, switch_change_comes_before_the_end_of_a_virtual_container);

    /// Compares the first 10 ms heard in two renders.
    class AttackTestCase : public PureUnitTestCase
    {
    protected:
        static constexpr std::size_t kAttack = 480;

        void Check(const std::vector<float>& samples, const std::vector<float>& expected, float minPeak = 0.1f)
        {
            AM_EXPECT_EQ(kAttack, samples.size());

            float peak = 0.0f;
            float difference = 0.0f;
            for (std::size_t i = 0; i < std::min(samples.size(), expected.size()); ++i)
            {
                peak = std::max(peak, std::abs(expected[i]));
                difference = std::max(difference, std::abs(samples[i] - expected[i]));
            }

            AM_EXPECT(peak > minPeak);
            AM_EXPECT(difference < std::min(0.001f, 0.01f * peak));
        }

        static std::vector<float> FirstSamples(const RenderOutcome& outcome)
        {
            if (outcome.capture.channels.empty())
                return {};

            const std::vector<float>& samples = outcome.capture.channels[0];
            const auto onset = std::ranges::find_if(
                samples,
                [](float sample)
                {
                    return sample != 0.0f;
                });

            return samples.end() - onset < static_cast<std::ptrdiff_t>(kAttack) ? std::vector<float>{}
                                                                                : std::vector<float>(onset, onset + kAttack);
        }
    };

    // A container that gets a real channel in the frame that sees the new state: its old item is not heard, and the new one is
    // heard from its attack.
    AM_TEST_CASE(AttackTestCase, fidelity_engine, switch_change_comes_before_the_promotion)
    {
    public:
        void Run() override
        {
            const std::vector<float> expected = Record(false);
            AM_EXPECT_EQ(kAttack, expected.size());

            // A fade-in the game asked for belonged to the old item.
            for (const AmTime fadeIn : { 0.0, 1000.0 })
                Check(Record(true, fadeIn), expected);
        }

    private:
        /// The first 10 ms heard from a container in its second state: played there, or already virtual when its switch changed.
        std::vector<float> Record(bool wasVirtual, AmTime fadeIn = 0.0)
        {
            Channel channel;
            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(20 * kFrame),
                { { kFrame, "fill the real channels",
                    [&]()
                    {
                        SetSwitch(kFirstSwitchStateName);
                        if (wasVirtual)
                            AM_UNUSED(FillRealChannels(0.0f));
                    } },
                  { 3 * kFrame, "play",
                    [&]()
                    {
                        if (wasVirtual)
                            channel = PlaySwitch(kOneShotSwitchContainerName, 0.0f);
                    } },
                  { 6 * kFrame, "restart with a fade",
                    [&]()
                    {
                        if (fadeIn > 0.0)
                        {
                            channel.Pause(0.0);
                            channel.Resume(fadeIn);
                        }
                    } },
                  { 8 * kFrame, "switch",
                    [&]()
                    {
                        SetSwitch(kSecondSwitchStateName);
                        if (wasVirtual)
                        {
                            AM_EXPECT(IsVirtual(channel));
                            channel.SetGain(1.0f); // Louder than the others from the next frame.
                        }
                        else
                        {
                            channel = PlaySwitch(kOneShotSwitchContainerName, 1.0f);
                        }
                    } },
                  { 9 * kFrame, "check", [&]()
                    {
                        AM_EXPECT(IsPromoted(channel));
                        AM_EXPECT_EQ(static_cast<std::size_t>(1), channel.GetState()->GetRealChannel().GetMixerLayerIds().size());
                    } } });
            AM_EXPECT(outcome.error.empty());
            return FirstSamples(outcome);
        }
    };

    AM_REGISTER_TEST(fidelity_engine, switch_change_comes_before_the_promotion);

    // The fade of a resumed channel is for what it played then: the items of a later state are heard as if it was never paused.
    AM_TEST_CASE(AttackTestCase, fidelity_engine, items_added_after_a_virtual_resume_do_not_take_its_fade)
    {
    public:
        void Run() override
        {
            for (const bool keepsItem : { true, false })
                for (const std::uint64_t promotionDelay : { 0, 2 })
                {
                    const std::vector<float> expected = Record(keepsItem, promotionDelay, -1.0);
                    AM_EXPECT_EQ(kAttack, expected.size());

                    for (const AmTime fadeIn : { 0.0, 500.0 })
                        Check(Record(keepsItem, promotionDelay, fadeIn), expected);
                }
        }

    private:
        /// Resumes a virtual container, with an item the next state keeps or in a silent state, and changes its switch 900 ms
        /// later. A negative fade means that it is not paused at all.
        std::vector<float> Record(bool keepsItem, std::uint64_t promotionDelay, AmTime fadeIn)
        {
            Channel channel;
            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(75 * kFrame),
                { { kFrame, "fill the real channels",
                    [&]()
                    {
                        SetSwitch(kSecondSwitchStateName);
                        AM_UNUSED(FillRealChannels(0.0f));
                    } },
                  { 3 * kFrame, "play",
                    [&]()
                    {
                        channel = PlaySwitch(keepsItem ? kSharedSoundSwitchContainerName : kLayeredSwitchContainerName, 0.0f);
                    } },
                  { 6 * kFrame, "pause and resume",
                    [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                        AM_EXPECT_EQ(static_cast<std::size_t>(keepsItem ? 1 : 0), channel.GetState()->GetVirtualLayers().size());
                        if (fadeIn >= 0.0)
                        {
                            channel.Pause(0.0);
                            channel.Resume(fadeIn);
                        }
                    } },
                  { 60 * kFrame, "switch",
                    [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                        SetSwitch(keepsItem ? kThirdSwitchStateName : kFirstSwitchStateName);
                    } },
                  { (60 + promotionDelay) * kFrame, "promote",
                    [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                        channel.SetGain(1.0f);
                    } },
                  { (61 + promotionDelay) * kFrame, "check", [&]()
                    {
                        AM_EXPECT(IsPromoted(channel));
                        AM_EXPECT_EQ(static_cast<std::size_t>(keepsItem ? 3 : 2), VoiceSounds(channel).size());
                    } } });
            AM_EXPECT(outcome.error.empty());
            return FirstSamples(outcome);
        }
    };

    AM_REGISTER_TEST(fidelity_engine, items_added_after_a_virtual_resume_do_not_take_its_fade);

    // A container that starts in a silent state did not use the fade-in of the game yet: its first items take it, as on a real
    // channel.
    AM_TEST_CASE(AttackTestCase, fidelity_engine, first_items_of_a_waiting_container_take_its_start_fade)
    {
    public:
        void Run() override
        {
            const std::vector<float> expected = Record(false, false);
            AM_EXPECT_EQ(kAttack, expected.size());

            for (const bool promotedFirst : { true, false })
                Check(Record(true, promotedFirst), expected, 0.001f);
        }

    private:
        std::vector<float> Record(bool startsVirtual, bool promotedFirst)
        {
            Channel channel;
            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(20 * kFrame),
                { { kFrame, "fill the real channels",
                    [&]()
                    {
                        SetSwitch(kSecondSwitchStateName);
                        if (startsVirtual)
                            AM_UNUSED(FillRealChannels(0.0f));
                    } },
                  { 3 * kFrame, "play with a fade",
                    [&]()
                    {
                        channel = PlaySwitch(kLayeredSwitchContainerName, startsVirtual ? 0.0f : 1.0f);
                        channel.Pause(0.0);
                        channel.Resume(500.0);
                    } },
                  { 6 * kFrame, "promote before the switch",
                    [&]()
                    {
                        AM_EXPECT_EQ(startsVirtual, IsVirtual(channel));
                        if (promotedFirst)
                            channel.SetGain(1.0f);
                    } },
                  { 8 * kFrame, "switch",
                    [&]()
                    {
                        AM_EXPECT_EQ(startsVirtual && !promotedFirst, IsVirtual(channel));
                        SetSwitch(kFirstSwitchStateName);
                        channel.SetGain(1.0f);
                    } },
                  { 9 * kFrame, "check", [&]()
                    {
                        AM_EXPECT(IsPromoted(channel));
                        AM_EXPECT_EQ(static_cast<std::size_t>(2), VoiceSounds(channel).size());
                    } } });
            AM_EXPECT(outcome.error.empty());
            return FirstSamples(outcome);
        }
    };

    AM_REGISTER_TEST(fidelity_engine, first_items_of_a_waiting_container_take_its_start_fade);

    // Resuming on a real channel starts the voices at once, before the frame update looks at the switch.
    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, frozen_container_resumes_in_the_current_state)
    {
    public:
        void Run() override
        {
            std::vector<Channel> fillers;
            Channel channel;

            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(15 * kFrame),
                { { kFrame, "fill the real channels",
                    [&]()
                    {
                        SetSwitch(kFirstSwitchStateName);
                        fillers = FillRealChannels(1.0f);
                    } },
                  { 3 * kFrame, "play",
                    [&]()
                    {
                        channel = PlaySwitch(kOneShotSwitchContainerName);
                    } },
                  { 8 * kFrame, "pause, switch, then resume on a real channel", [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                        channel.Pause(0.0);
                        SetSwitch(kSecondSwitchStateName);
                        channel.GetState()->Devirtualize(fillers.back().GetState());
                        AM_EXPECT(channel.GetState()->GetRealChannel().GetMixerLayerIds().empty());

                        channel.Resume(0.0);
                        const std::vector<AmSoundID> sounds = VoiceSounds(channel);
                        AM_EXPECT_EQ(static_cast<std::size_t>(1), sounds.size());
                        AM_EXPECT(!sounds.empty() && sounds[0] == amEngine->GetSoundHandle(kLoopName)->GetId());
                    } } });
            AM_EXPECT(outcome.error.empty());
        }
    };

    AM_REGISTER_TEST(fidelity_engine, frozen_container_resumes_in_the_current_state);

    // A container that waits in a silent state has not started yet: its scheduled start holds for the items of the next state.
    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, virtual_container_keeps_its_scheduled_start_across_a_switch_change)
    {
    public:
        void Run() override
        {
            Channel channel;
            AmUInt64 start = 0;

            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(20 * kFrame),
                { { kFrame, "fill the real channels",
                    [&]()
                    {
                        SetSwitch(kSecondSwitchStateName);
                        AM_UNUSED(FillRealChannels(1.0f));
                    } },
                  { 3 * kFrame, "play",
                    [&]()
                    {
                        channel = PlaySwitch(kLayeredSwitchContainerName);
                        start = amEngine->GetAudioClock() + 8 * kFrame;
                        AM_EXPECT(channel.ScheduleStart(start));
                    } },
                  { 6 * kFrame, "switch",
                    [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                        SetSwitch(kFirstSwitchStateName);
                    } },
                  { 8 * kFrame, "check", [&]()
                    {
                        const std::vector<VirtualLayer>& layers = channel.GetState()->GetVirtualLayers();
                        AM_EXPECT_EQ(static_cast<std::size_t>(2), layers.size());
                        for (const VirtualLayer& layer : layers)
                            AM_EXPECT_EQ(start, layer.cursor.GetAnchorClock());
                    } } });
            AM_EXPECT(outcome.error.empty());
        }
    };

    AM_REGISTER_TEST(fidelity_engine, virtual_container_keeps_its_scheduled_start_across_a_switch_change);
} // namespace SparkyStudios::Audio::Amplitude::Tests
