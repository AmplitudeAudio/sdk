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

        /// Several blocks are rendered between two frames of the game: what the engine only fixes on the next frame is heard.
        RenderSettings SmallBlocks(std::uint64_t duration)
        {
            RenderSettings settings;
            settings.configFile = ConfigName("isolated", 256, 48000, ".config.amconfig");
            settings.blockSize = 256;
            settings.durationSamples = duration;
            return settings;
        }

        AmUInt64 LoopDistance(AmUInt64 a, AmUInt64 b, AmUInt64 length)
        {
            const AmUInt64 distance = (a > b ? a - b : b - a) % length;
            return std::min(distance, length - distance);
        }

        /// Stops the given channels, and gives the sample at which @p channel is promoted.
        void StopAndWatchPromotion(
            std::vector<TimedAction>& actions,
            std::uint64_t sample,
            std::vector<Channel>& fillers,
            Channel& channel,
            std::uint64_t& promotion)
        {
            actions.push_back(
                { sample, "stop the others", [&fillers]()
                  {
                      for (const Channel& filler : fillers)
                          filler.Stop(0.0);
                  } });

            // An action runs before its frame: a promotion is seen one frame later.
            for (std::uint64_t i = 1; i <= 10; ++i)
                actions.push_back(
                    { sample + i * kFrame, "watch", [&channel, &promotion, at = sample + (i - 1) * kFrame]()
                      {
                          if (promotion == 0 && channel.GetState()->IsReal())
                              promotion = at;
                      } });
        }

        /// Plays a sound at a gain, demotes it, runs an action while it is virtual, and promotes it.
        struct PromotionRender
        {
            RenderOutcome outcome;
            std::uint64_t promotion = 0;
            bool demoted = false;

            PromotionRender(float gain, const std::function<void(const Channel&)>& whileVirtual)
            {
                std::vector<Channel> fillers;
                Channel channel;
                std::vector<TimedAction> actions = { { 2 * kFrame, "play",
                                                       [&]()
                                                       {
                                                           channel = amEngine->Play(
                                                               amEngine->GetSoundHandle(kPositionalSineName), AmVector3{ 0.0f, 1.0f, 0.0f },
                                                               gain);
                                                       } },
                                                     { 6 * kFrame, "demote",
                                                       [&]()
                                                       {
                                                           demoted = channel.GetState()->IsReal();
                                                           fillers = FillRealChannels(1.0f);
                                                       } },
                                                     { 12 * kFrame, "act", [&]()
                                                       {
                                                           demoted =
                                                               demoted && channel.GetState()->IsVirtual() && !channel.GetState()->IsReal();
                                                           whileVirtual(channel);
                                                       } } };
                StopAndWatchPromotion(actions, 20 * kFrame, fillers, channel, promotion);

                outcome = Render(kDefaultAssetsPath, SmallBlocks(40 * kFrame), std::move(actions));
            }

            [[nodiscard]] bool Promoted() const
            {
                return outcome.error.empty() && demoted && promotion != 0;
            }

            [[nodiscard]] float Peak(std::uint64_t from, std::uint64_t to) const
            {
                return PeakBetween(outcome, promotion + from, promotion + to);
            }
        };
    } // namespace

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, pitched_sound_starting_virtual_advances_at_its_pitch)
    {
    public:
        void Run() override
        {
            std::vector<Channel> fillers;
            Channel channel;
            AmUInt64 start = 0;
            AmUInt64 length = 0;

            const auto expectFrames = [&](const std::vector<AmUInt64>& frames)
            {
                AM_EXPECT_EQ(static_cast<std::size_t>(1), frames.size());
                if (frames.size() == 1)
                    AM_EXPECT(LoopDistance(frames[0], 2 * (amEngine->GetAudioClock() - start), length) < 1600);
            };

            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(60 * kFrame),
                { { 2 * kFrame, "fill the real channels",
                    [&]()
                    {
                        amEngine->SetRtpcValue(AmString(kGlideRtpcName), 2.0);
                        fillers = FillRealChannels(1.0f);
                    } },
                  { 4 * kFrame, "play",
                    [&]()
                    {
                        channel = amEngine->Play(amEngine->GetSoundHandle(kGlideSoundName), kVector3Zero, 0.5f);
                        start = amEngine->GetAudioClock();
                        length = channel.GetState()->GetSound()->GetFormat().GetFramesCount();
                    } },
                  { 15 * kFrame, "check while virtual",
                    [&]()
                    {
                        AM_EXPECT(channel.GetState()->IsVirtual());
                        expectFrames(VirtualFrames(channel));
                    } },
                  { 40 * kFrame, "check while virtual, then stop the others",
                    [&]()
                    {
                        expectFrames(VirtualFrames(channel));
                        for (const Channel& filler : fillers)
                            filler.Stop(0.0);
                    } },
                  { 55 * kFrame, "check once promoted", [&]()
                    {
                        AM_EXPECT(channel.GetState()->IsReal());
                        AM_EXPECT_NOT(channel.GetState()->IsVirtual());
                        expectFrames(VoiceFrames(channel));
                    } } });
            AM_EXPECT(outcome.error.empty());
        }
    };

    AM_REGISTER_TEST(fidelity_engine, pitched_sound_starting_virtual_advances_at_its_pitch);

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, promotion_applies_gain_set_while_virtual)
    {
    public:
        void Run() override
        {
            const PromotionRender changed(
                0.5f,
                [](const Channel& channel)
                {
                    channel.SetGain(0.25f);
                });
            const PromotionRender reference(
                0.25f,
                [](const Channel&)
                {
                });

            AM_EXPECT(changed.Promoted());
            AM_EXPECT(reference.Promoted());
            AM_EXPECT_EQ(reference.promotion, changed.promotion);

            const float expected = reference.Peak(0, 800);
            AM_EXPECT(expected > 0.0f);
            AM_EXPECT(std::abs(changed.Peak(0, 800) - expected) < 0.05f * expected);
        }
    };

    AM_REGISTER_TEST(fidelity_engine, promotion_applies_gain_set_while_virtual);

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, promotion_applies_occlusion)
    {
    public:
        void Run() override
        {
            const PromotionRender occluded(
                0.5f,
                [](const Channel& channel)
                {
                    channel.GetState()->SetOcclusion(1.0f);
                });
            const PromotionRender reference(
                0.5f,
                [](const Channel&)
                {
                });

            AM_EXPECT(occluded.Promoted());
            AM_EXPECT(reference.Promoted());

            // The occlusion is smoothed over the first blocks, and leaves nothing of the sound.
            const float expected = reference.Peak(2400, 6400);
            AM_EXPECT(expected > 0.0f);
            AM_EXPECT(occluded.Peak(2400, 6400) < 0.05f * expected);

            CheckRecycledLayer(expected);
        }

    private:
        /// Every mixer layer was last used by an occluded sound: the promoted one takes one of them.
        void CheckRecycledLayer(float expected)
        {
            constexpr std::uint64_t kRounds = kAmplimixLayersCount / kRealChannelCount + 1;
            constexpr std::uint64_t kRoundFrames = 5;
            constexpr std::uint64_t kStart = (kRounds + 1) * kRoundFrames * kFrame;

            std::vector<Channel> occluded;
            std::vector<Channel> fillers;
            Channel channel;
            std::uint64_t promotion = 0;
            std::size_t started = 0;

            std::vector<TimedAction> actions;
            for (std::uint64_t round = 0; round < kRounds; ++round)
            {
                const std::uint64_t at = (round * kRoundFrames + 1) * kFrame;
                actions.push_back(
                    { at, "play", [&]()
                      {
                          occluded = FillRealChannels(0.01f);
                      } });
                actions.push_back(
                    { at + kFrame, "occlude and stop", [&]()
                      {
                          for (const Channel& sound : occluded)
                          {
                              started += sound.GetState()->GetRealChannel().GetMixerLayerIds().size();
                              sound.GetState()->SetOcclusion(1.0f);
                              sound.Stop(0.0);
                          }
                      } });
            }

            actions.push_back(
                { kStart, "play", [&]()
                  {
                      channel = amEngine->Play(amEngine->GetSoundHandle(kPositionalSineName), AmVector3{ 0.0f, 1.0f, 0.0f }, 0.5f);
                  } });
            actions.push_back(
                { kStart + 4 * kFrame, "demote", [&]()
                  {
                      AM_EXPECT(started >= kAmplimixLayersCount);
                      fillers = FillRealChannels(1.0f);
                  } });
            actions.push_back(
                { kStart + 10 * kFrame, "check", [&]()
                  {
                      AM_EXPECT(channel.GetState()->IsVirtual());
                  } });
            StopAndWatchPromotion(actions, kStart + 18 * kFrame, fillers, channel, promotion);

            const RenderOutcome outcome = Render(kDefaultAssetsPath, SmallBlocks(kStart + 38 * kFrame), std::move(actions));
            AM_EXPECT(outcome.error.empty());
            AM_EXPECT(promotion != 0);

            const float peak = PeakBetween(outcome, promotion + 2400, promotion + 6400);
            AM_EXPECT(std::abs(peak - expected) < 0.05f * expected);
        }
    };

    AM_REGISTER_TEST(fidelity_engine, promotion_applies_occlusion);

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, unloading_the_bank_of_a_virtual_sound_stops_it_once)
    {
    public:
        void Run() override
        {
            // Once started virtual, once demoted.
            for (const bool demoted : { false, true })
            {
                StopRecord stops;
                Channel channel;
                AmChannelID id = kAmInvalidObjectId;

                const auto play = [&]()
                {
                    channel = amEngine->Play(amEngine->GetSoundHandle(kGlideSoundName), kVector3Zero, 0.5f);
                    channel.On(eChannelEvent_Stop, &RecordStop, &stops);
                    id = channel.GetId();
                };

                const RenderOutcome outcome = Render(
                    kDefaultAssetsPath, SmallBlocks(40 * kFrame),
                    { { 2 * kFrame, "play",
                        [&]()
                        {
                            if (demoted)
                                play();
                        } },
                      { 6 * kFrame, "fill the real channels",
                        [&]()
                        {
                            AM_EXPECT(!demoted || channel.GetState()->IsReal());
                            AM_UNUSED(FillRealChannels(1.0f));
                        } },
                      { 8 * kFrame, "play",
                        [&]()
                        {
                            if (!demoted)
                                play();
                        } },
                      { 20 * kFrame, "unload",
                        [&]()
                        {
                            AM_EXPECT(channel.GetState()->IsVirtual());
                            AM_EXPECT_EQ(static_cast<std::size_t>(1), channel.GetState()->GetVirtualLayers().size());
                            AM_EXPECT_EQ(0, stops.count);

                            ChannelInternalState* state = channel.GetState();
                            amEngine->UnloadSoundBank(AM_OS_STRING("fidelity.ambank"));
                            AM_EXPECT(state->GetChannelStateId() != id);
                            AM_EXPECT_NOT(state->IsVirtual());
                            AM_EXPECT(amEngine->GetSoundHandle(kGlideSoundName) == nullptr);
                        } },
                      { 35 * kFrame, "check", [&]()
                        {
                            AM_EXPECT_EQ(1, stops.count);
                        } } });
                AM_EXPECT(outcome.error.empty());
            }
        }
    };

    AM_REGISTER_TEST(fidelity_engine, unloading_the_bank_of_a_virtual_sound_stops_it_once);

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, engine_pause_does_not_advance_virtual_channels)
    {
    public:
        void Run() override
        {
            Channel channel;
            AmUInt64 length = 0;
            std::vector<AmUInt64> before;
            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(95 * kFrame),
                { { 2 * kFrame, "play",
                    [&]()
                    {
                        AM_UNUSED(FillRealChannels(1.0f));
                        channel = amEngine->Play(amEngine->GetSoundHandle(kPositionalSineName), AmVector3{ 0.0f, 1.0f, 0.0f }, 0.5f);
                        length = channel.GetState()->GetSound()->GetFormat().GetFramesCount();
                    } },
                  { 12 * kFrame, "pause",
                    [&]()
                    {
                        AM_EXPECT(channel.GetState()->IsVirtual());
                        before = VirtualFrames(channel);
                        amEngine->Pause(true);
                    } },
                  { 87 * kFrame, "resume", [&]()
                    {
                        // 60000 frames later: a whole pass of the loop (48000) would hide the difference.
                        const std::vector<AmUInt64> after = VirtualFrames(channel);
                        AM_EXPECT_EQ(static_cast<std::size_t>(1), before.size());
                        AM_EXPECT_EQ(static_cast<std::size_t>(1), after.size());
                        if (before.size() == 1 && after.size() == 1)
                            AM_EXPECT(LoopDistance(before[0], after[0], length) < 1600);

                        amEngine->Pause(false);
                    } } });
            AM_EXPECT(outcome.error.empty());
        }
    };

    AM_REGISTER_TEST(fidelity_engine, engine_pause_does_not_advance_virtual_channels);
} // namespace SparkyStudios::Audio::Amplitude::Tests
