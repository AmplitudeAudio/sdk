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

#include <memory>

#include "EngineRenderUtils.h"
#include "PureUnitTestCase.h"
#include "TestRegistry.h"

namespace SparkyStudios::Audio::Amplitude::Tests
{
    using namespace SparkyStudios::Audio::Amplitude::Fidelity;

    // With no free real channel, a collection or a switch container still takes the one of a quieter sound.
    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, containers_can_take_a_real_channel)
    {
    public:
        void Run() override
        {
            for (const bool isCollection : { true, false })
            {
                AM_EXPECT(
                    PeakAfterPlay(
                        isCollection,
                        [](const Channel&)
                        {
                        },
                        4000, 9000) > 0.1f);

                // Paused before it got one: silent until resumed.
                const auto pause = [](const Channel& channel)
                {
                    channel.Pause(0.0);
                };
                AM_EXPECT_EQ(0.0f, PeakAfterPlay(isCollection, pause, 0, 19000));
                AM_EXPECT(PeakAfterPlay(isCollection, pause, 22000, 28000) > 0.1f);

                // Scheduled: waits for its frame.
                const auto schedule = [this](const Channel& channel)
                {
                    AM_EXPECT(channel.ScheduleStart(10000));
                };
                AM_EXPECT_EQ(0.0f, PeakAfterPlay(isCollection, schedule, 0, 9990));
                AM_EXPECT(PeakAfterPlay(isCollection, schedule, 11000, 19000) > 0.1f);

                // Stopped, then paused before the channel is recycled: it stays stopped.
                const auto stopAndPause = [this](const Channel& channel)
                {
                    channel.Stop(0.0);
                    channel.Pause(0.0);
                    AM_EXPECT(channel.GetPlaybackState() == eChannelPlaybackState_Stopped);
                };
                AM_EXPECT_EQ(0.0f, PeakAfterPlay(isCollection, stopAndPause, 0, 30720));

                CheckResumeAfterDemotion(isCollection);
                CheckQuieterOneWaits(isCollection);
                CheckStartWhilePaused(isCollection);
            }
        }

    private:
        static Channel PlayContainer(bool isCollection, float gain)
        {
            const AmVector3 location{ 0.0f, 0.0f, 0.0f };
            return isCollection ? amEngine->Play(amEngine->GetCollectionHandle(kPlayAllCollectionName), location, gain)
                                : amEngine->Play(amEngine->GetSwitchContainerHandle(kSwitchContainerName), location, gain);
        }

        /// Peak of a container played at full gain over 50 silent loops, and resumed at 20000.
        template<typename Action>
        float PeakAfterPlay(bool isCollection, Action afterPlay, std::size_t from, std::size_t to)
        {
            auto channel = std::make_shared<Channel>();
            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, StereoSettings(30720),
                { { 800, "fill the pool",
                    []()
                    {
                        AM_UNUSED(FillRealChannels(0.0f));
                    } },
                  { 2400, "play",
                    [=, this]()
                    {
                        *channel = PlayContainer(isCollection, 1.0f);
                        AM_EXPECT_NOT(channel->GetState()->IsReal());
                        afterPlay(*channel);
                    } },
                  { 20000, "resume", [=]()
                    {
                        channel->Resume(0.0);
                    } } });
            AM_EXPECT(outcome.error.empty());

            return PeakBetween(outcome, from, to);
        }

        /// One that lost its real channel while paused starts again when it is resumed.
        void CheckResumeAfterDemotion(bool isCollection)
        {
            auto channel = std::make_shared<Channel>();
            auto others = std::make_shared<std::vector<Channel>>();
            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, StereoSettings(40960),
                { { 800, "play",
                    [=]()
                    {
                        *channel = PlayContainer(isCollection, 0.5f);
                    } },
                  { 4000, "pause",
                    [=]()
                    {
                        channel->Pause(0.0);
                    } },
                  { 6400, "fill the pool",
                    [=]()
                    {
                        *others = FillRealChannels(1.0f);
                    } },
                  { 12000, "check",
                    [=, this]()
                    {
                        AM_EXPECT_NOT(channel->GetState()->IsReal());
                    } },
                  { 12800, "stop the others",
                    [=]()
                    {
                        for (const Channel& other : *others)
                            other.Stop(0.0);
                    } },
                  { 24000, "resume", [=]()
                    {
                        channel->Resume(0.0);
                    } } });
            AM_EXPECT(outcome.error.empty());
            AM_EXPECT_EQ(0.0f, PeakBetween(outcome, 16000, 23900));
            AM_EXPECT(PeakBetween(outcome, 27500, 33000) > 0.1f);
        }

        /// One that is quieter than everything playing waits its turn, and is heard once there is a free real channel.
        void CheckQuieterOneWaits(bool isCollection)
        {
            StopRecord stops;
            Channel channel;
            std::vector<Channel> others;
            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, StereoSettings(20480),
                { { 800, "fill the pool",
                    [&]()
                    {
                        others = FillRealChannels(0.02f);
                    } },
                  { 2400, "play",
                    [&]()
                    {
                        channel = PlayContainer(isCollection, 0.01f);
                        channel.On(eChannelEvent_Stop, &RecordStop, &stops);
                    } },
                  { 8000, "stop the others",
                    [&]()
                    {
                        AM_EXPECT_EQ(0, stops.count);
                        AM_EXPECT(channel.GetState()->IsVirtual());
                        AM_EXPECT_NOT(channel.GetState()->IsReal());
                        for (const Channel& other : others)
                            other.Stop(0.0);
                    } },
                  { 13600, "check", [&]()
                    {
                        AM_EXPECT_EQ(0, stops.count);
                    } } });
            AM_EXPECT(outcome.error.empty());
            AM_EXPECT(PeakBetween(outcome, 11000, 13500) > 0.001f);
        }

        /// A channel played while the engine is paused is virtual, and starts with the engine.
        void CheckStartWhilePaused(bool isCollection)
        {
            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, StereoSettings(20480),
                { { 800, "play while paused",
                    [isCollection]()
                    {
                        amEngine->Pause(true);
                        AM_UNUSED(PlayContainer(isCollection, 1.0f));
                    } },
                  { 8000, "resume", []()
                    {
                        amEngine->Pause(false);
                    } } });
            AM_EXPECT(outcome.error.empty());
            AM_EXPECT_EQ(0.0f, PeakBetween(outcome, 0, 7900));
            AM_EXPECT(PeakBetween(outcome, 11000, 18000) > 0.1f);
        }
    };

    AM_REGISTER_TEST(fidelity_engine, containers_can_take_a_real_channel);
} // namespace SparkyStudios::Audio::Amplitude::Tests
