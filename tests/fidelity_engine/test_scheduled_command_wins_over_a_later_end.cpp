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

#include <Core/EngineInternalState.h>

#include "EngineRenderUtils.h"
#include "PureUnitTestCase.h"
#include "TestRegistry.h"
#include "VirtualLayerTestUtils.h"

namespace SparkyStudios::Audio::Amplitude::Tests
{
    using namespace SparkyStudios::Audio::Amplitude::Fidelity;

    // The frames of the game are far apart: the clock goes past a scheduled Stop or Pause, then past the end of the sound, between
    // two of them. Whichever comes first on the clock wins.
    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, scheduled_command_wins_over_a_later_end)
    {
    public:
        void Run() override
        {
            const auto sound = []()
            {
                return amEngine->Play(amEngine->GetSoundHandle(kFirstToneName), kVector3Zero, 0.5f);
            };
            const auto playAll = []()
            {
                return PlayCollection(kPlayAllCollectionName);
            };

            CheckStop(sound, kToneFrames);
            CheckStop(playAll, 2 * kToneFrames);
            CheckPause(sound, kToneFrames, 1);
            CheckPause(playAll, 2 * kToneFrames, 1);

            // Before the end of the first sound: the collection is not moved to the second one.
            CheckPause(playAll, kToneFrames, 0);
        }

    private:
        /// Samples between two frames of the game.
        static constexpr std::uint64_t kLongFrame = 4800;

        /// How long before the end of the sound the command is, in samples. The clock is never there on a frame.
        static constexpr AmUInt64 kMargin = 1000;

        static RenderSettings LongFrames(std::uint64_t duration)
        {
            RenderSettings settings = SmallBlocks(duration);
            settings.fps = 48000.0 / static_cast<double>(kLongFrame);
            return settings;
        }

        template<typename Play>
        void CheckStop(const Play& play, AmUInt64 length)
        {
            for (const bool commandFirst : { true, false })
            {
                Channel channel;
                StopRecord ends;
                StopRecord stops;

                const RenderOutcome outcome = Render(
                    kDefaultAssetsPath, LongFrames(10 * kLongFrame),
                    { { kLongFrame, "play while virtual", [&]()
                        {
                            AM_UNUSED(FillRealChannels(1.0f));
                            channel = play();
                            ListenTo(channel, ends, stops);

                            const AmUInt64 end = amEngine->GetAudioClock() + length;
                            channel.Stop(0.0, commandFirst ? end - kMargin : end + kMargin);
                        } } });
                AM_EXPECT(outcome.error.empty());
                AM_EXPECT_EQ(commandFirst ? 0 : 1, ends.count);
                AM_EXPECT_EQ(1, stops.count);
            }
        }

        /// @p endsOnResume is how many End events fire once resumed for longer than what is left before @p length.
        template<typename Play>
        void CheckPause(const Play& play, AmUInt64 length, int endsOnResume)
        {
            Channel channel;
            StopRecord ends;
            StopRecord stops;

            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, LongFrames(12 * kLongFrame),
                { { kLongFrame, "play while virtual",
                    [&]()
                    {
                        AM_UNUSED(FillRealChannels(1.0f));
                        channel = play();
                        ListenTo(channel, ends, stops);
                        channel.Pause(0.0, amEngine->GetAudioClock() + length - kMargin);
                    } },
                  { 8 * kLongFrame, "check, then resume",
                    [&]()
                    {
                        AM_EXPECT(channel.GetPlaybackState() == eChannelPlaybackState_Paused);
                        AM_EXPECT_EQ(0, ends.count);
                        AM_EXPECT_EQ(0, stops.count);

                        // Where it was when the clock reached the pause.
                        const std::vector<VirtualLayer>& layers = channel.GetState()->GetVirtualLayers();
                        AM_EXPECT_EQ(static_cast<std::size_t>(1), layers.size());
                        if (layers.size() == 1)
                            AM_EXPECT_EQ(kToneFrames - kMargin, layers[0].cursor.GetAnchorPosition());

                        channel.Resume(0.0);
                    } },
                  { 11 * kLongFrame, "check once resumed", [&]()
                    {
                        AM_EXPECT_EQ(endsOnResume, ends.count);
                        AM_EXPECT_EQ(endsOnResume, stops.count);
                    } } });
            AM_EXPECT(outcome.error.empty());
        }
    };

    AM_REGISTER_TEST(fidelity_engine, scheduled_command_wins_over_a_later_end);

    // The clock can also go past the command, then past the end of the sound, inside a frame: once the engine looked for the
    // commands to carry out, and before the game or a promotion looks at the layers.
    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, due_command_wins_over_a_promotion_and_a_seek)
    {
    public:
        void Run() override
        {
            const auto sound = []()
            {
                return amEngine->Play(amEngine->GetSoundHandle(kFirstToneName), kVector3Zero, 0.5f);
            };
            const auto playAll = []()
            {
                return PlayCollection(kPlayAllCollectionName);
            };

            CheckPromotion(sound, true);
            CheckPromotion(sound, false);
            CheckPromotion(playAll, true);
            CheckPromotion(playAll, false);
            CheckSeek(sound);
            CheckSeek(playAll);
        }

    private:
        /// How long before the end of the first sound the command is, in samples.
        static constexpr AmUInt64 kMargin = 1000;

        /// Renders until the clock is past the end of the first sound.
        static void MixPast(AmUInt64 clock)
        {
            while (amEngine->GetAudioClock() <= clock)
            {
                AudioBuffer* out = nullptr;
                AM_UNUSED(amEngine->GetMixer()->Mix(&out, 256));
            }
        }

        /// The channel is paused on its first sound, at the given source frame.
        void ExpectPausedAt(const Channel& channel, AmUInt64 frame)
        {
            AM_EXPECT(channel.GetPlaybackState() == eChannelPlaybackState_Paused);

            const std::vector<VirtualLayer>& layers = channel.GetState()->GetVirtualLayers();
            AM_EXPECT_EQ(static_cast<std::size_t>(1), layers.size());
            if (layers.size() != 1)
                return;

            AM_EXPECT_EQ(amEngine->GetSoundHandle(kFirstToneName)->GetId(), layers[0].GetSound()->GetId());
            AM_EXPECT_EQ(frame, layers[0].cursor.GetAnchorPosition());
        }

        template<typename Play>
        void CheckPromotion(const Play& play, bool stops)
        {
            Channel channel;
            AmUInt64 end = 0;
            StopRecord ends;
            StopRecord stopEvents;

            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(12 * kFrame),
                { { kFrame, "play while virtual",
                    [&]()
                    {
                        AM_UNUSED(FillRealChannels(1.0f));
                        channel = play();
                        ListenTo(channel, ends, stopEvents);

                        end = amEngine->GetAudioClock() + kToneFrames;
                        if (stops)
                            channel.Stop(0.0, end - kMargin);
                        else
                            channel.Pause(0.0, end - kMargin);
                    } },
                  { 5 * kFrame, "hand out the real channels once the clock went past both",
                    [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                        AM_EXPECT(amEngine->GetAudioClock() < end - kMargin);
                        MixPast(end);

                        // It is the most important sound from now on.
                        channel.GetState()->SetUserGain(2.0f);
                        channel.GetState()->SetGain(2.0f);

                        auto state = amEngine->GetState();
                        state->playing_channel_list.sort(ChannelPriorityComparator{});
                        UpdateRealChannels(&state->playing_channel_list, &state->real_channel_free_list, &state->virtual_channel_free_list);
                        AM_EXPECT(IsVirtual(channel));
                    } },
                  { 9 * kFrame, "check", [&]()
                    {
                        AM_EXPECT_EQ(0, ends.count);
                        AM_EXPECT_EQ(stops ? 1 : 0, stopEvents.count);
                        if (!stops)
                            ExpectPausedAt(channel, kToneFrames - kMargin);
                    } } });
            AM_EXPECT(outcome.error.empty());
        }

        template<typename Play>
        void CheckSeek(const Play& play)
        {
            Channel channel;
            AmUInt64 end = 0;

            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, SmallBlocks(12 * kFrame),
                { { kFrame, "play while virtual",
                    [&]()
                    {
                        AM_UNUSED(FillRealChannels(1.0f));
                        channel = play();
                        end = amEngine->GetAudioClock() + kToneFrames;
                        channel.Pause(0.0, end - kMargin);
                    } },
                  { 5 * kFrame, "seek once the clock went past both",
                    [&]()
                    {
                        AM_EXPECT(IsVirtual(channel));
                        MixPast(end);
                        AM_EXPECT(channel.SetPlaybackPosition(100.0));
                    } },
                  { 9 * kFrame, "check", [&]()
                    {
                        ExpectPausedAt(channel, 4800);
                    } } });
            AM_EXPECT(outcome.error.empty());
        }
    };

    AM_REGISTER_TEST(fidelity_engine, due_command_wins_over_a_promotion_and_a_seek);
} // namespace SparkyStudios::Audio::Amplitude::Tests
