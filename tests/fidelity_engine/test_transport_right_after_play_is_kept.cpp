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
#include <memory>
#include <vector>

#include <SparkyStudios/Audio/Amplitude/Amplitude.h>

#include <Core/Playback/ChannelInternalState.h>

#include <Fidelity/AssetGenerator.h>
#include <Fidelity/RenderSession.h>
#include <Fidelity/Stimuli.h>

#include "PureUnitTestCase.h"
#include "TestRegistry.h"

namespace SparkyStudios::Audio::Amplitude::Tests
{
    using namespace SparkyStudios::Audio::Amplitude::Fidelity;

    // A sound starts on the frame after Play(): what the game asks in between must not be lost.
    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, transport_right_after_play_is_kept)
    {
    public:
        void Run() override
        {
            // On a channel that is real at once, then on one that starts virtual because the pool is full, and takes the
            // real channel of a quieter sound afterwards.
            for (const bool poolIsFull : { false, true })
            {
                _poolIsFull = poolIsFull;
                CheckTransport();
            }
        }

    private:
        void CheckTransport()
        {
            // Stopped, at once or with a fade: never heard.
            AM_EXPECT_EQ(
                0.0f,
                PeakAfter(
                    [](const Channel& channel)
                    {
                        channel.Stop(0.0);
                    },
                    0, 40000));
            AM_EXPECT_EQ(
                0.0f,
                PeakAfter(
                    [](const Channel& channel)
                    {
                        channel.Stop(200.0);
                    },
                    0, 40000));

            // Paused: silent until resumed.
            const auto pause = [this](const Channel& channel)
            {
                channel.Pause(0.0);
                AM_EXPECT(channel.GetPlaybackState() == eChannelPlaybackState_Paused);
            };
            AM_EXPECT_EQ(0.0f, PeakAfter(pause, 0, 19000));
            AM_EXPECT(PeakAfter(pause, 25000, 40000) > 0.1f);

            // Paused and resumed before it starts: plays as if nothing happened.
            AM_EXPECT(
                PeakAfter(
                    [](const Channel& channel)
                    {
                        channel.Pause(0.0);
                        channel.Resume(0.0);
                    },
                    0, 10000) > 0.1f);

            // Stopped or paused at a later frame of the audio clock: heard until then.
            const auto stopAt = [](const Channel& channel)
            {
                channel.Stop(0.0, 10000);
            };
            AM_EXPECT(PeakAfter(stopAt, 0, 9000) > 0.1f);
            AM_EXPECT_EQ(0.0f, PeakAfter(stopAt, 12000, 40000));

            const auto pauseAt = [](const Channel& channel)
            {
                channel.Pause(0.0, 10000);
            };
            AM_EXPECT(PeakAfter(pauseAt, 0, 9000) > 0.1f);
            AM_EXPECT_EQ(0.0f, PeakAfter(pauseAt, 12000, 19000));
            AM_EXPECT(PeakAfter(pauseAt, 25000, 40000) > 0.1f);

            // At a frame the clock already reached: the same as at once.
            AM_EXPECT_EQ(
                0.0f,
                PeakAfter(
                    [](const Channel& channel)
                    {
                        channel.Stop(0.0, amEngine->GetAudioClock());
                    },
                    0, 40000));

            // The first start honours the fade and the frame given to Resume.
            const auto resumeAt = [](const Channel& channel)
            {
                channel.Pause(0.0);
                channel.Resume(200.0, 10000);
            };
            AM_EXPECT_EQ(0.0f, PeakAfter(resumeAt, 0, 9900));
            AM_EXPECT(PeakAfter(resumeAt, 9900, 11000) > 0.0f);
            AM_EXPECT(PeakAfter(resumeAt, 9900, 11000) < 0.3f * PeakAfter(resumeAt, 30000, 40000));
        }

        /// Peak of the output between two samples, for a loop given to @p afterPlay right after Play() and resumed at 20000.
        template<typename Action>
        float PeakAfter(Action afterPlay, std::size_t from, std::size_t to)
        {
            auto channel = std::make_shared<Channel>();
            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, Settings(40960),
                { { 800, "fill the pool",
                    [this]()
                    {
                        for (int i = 0; _poolIsFull && i < 50; ++i)
                            AM_UNUSED(amEngine->Play(amEngine->GetSoundHandle(kPositionalSineName), AmVector3{ 0.0f, 1.0f, 0.0f }, 0.0f));
                    } },
                  { 2400, "play",
                    [=, this]()
                    {
                        *channel = amEngine->Play(amEngine->GetSoundHandle(kPositionalSineName), AmVector3{ 0.0f, 1.0f, 0.0f });
                        AM_EXPECT(channel->GetState()->IsReal() != _poolIsFull);
                        afterPlay(*channel);
                    } },
                  { 20000, "resume", [=]()
                    {
                        channel->Resume(0.0);
                    } } });
            AM_EXPECT(outcome.error.empty());

            float peak = 0.0f;
            for (std::size_t i = from; i < to; ++i)
                peak = std::max(peak, std::abs(outcome.capture.channels[0][i]));
            return peak;
        }

        static RenderSettings Settings(std::uint64_t duration)
        {
            RenderSettings settings;
            settings.configFile = ConfigName("isolated", 1024, 48000, ".config.amconfig");
            settings.durationSamples = duration;
            return settings;
        }

        bool _poolIsFull = false;
    };

    AM_REGISTER_TEST(fidelity_engine, transport_right_after_play_is_kept);
} // namespace SparkyStudios::Audio::Amplitude::Tests
