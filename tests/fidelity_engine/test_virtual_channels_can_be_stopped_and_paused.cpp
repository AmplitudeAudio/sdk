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

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, virtual_channels_can_be_stopped_and_paused)
    {
    public:
        void Run() override
        {
            auto loud = std::make_shared<std::vector<Channel>>();
            auto quiet = std::make_shared<Channel>();
            const auto play = [=, this]()
            {
                *loud = FillRealChannels(0.01f);
                *quiet = amEngine->Play(amEngine->GetSoundHandle(kPositionalSineName), AmVector3{ 0.0f, 1.0f, 0.0f }, 0.005f);
                AM_EXPECT_NOT(quiet->GetState()->IsReal());
            };
            const auto stopLoud = [=]()
            {
                for (const Channel& channel : *loud)
                    channel.Stop(0.0);
            };

            // Without StopAll() reaching it, the quiet sound would take a real channel as soon as the others stop.
            const RenderOutcome stopped = Render(
                kDefaultAssetsPath, StereoSettings(20480),
                { { 800, "play", play },
                  { 8000, "stop", []()
                    {
                        amEngine->StopAll();
                    } } });
            AM_EXPECT(stopped.error.empty());
            AM_EXPECT(PeakBetween(stopped, 4000, 8000) > 0.0f);
            AM_EXPECT_EQ(0.0f, PeakBetween(stopped, 11000, 20480));

            const RenderOutcome paused = Render(
                kDefaultAssetsPath, StereoSettings(30720),
                { { 800, "play", play },
                  { 4000, "pause",
                    [=, this]()
                    {
                        quiet->Pause(0.0);
                        AM_EXPECT(quiet->GetPlaybackState() == eChannelPlaybackState_Paused);
                    } },
                  { 8000, "stop the others", stopLoud },
                  { 20000, "resume", [=]()
                    {
                        quiet->Resume(0.0);
                    } } });
            AM_EXPECT(paused.error.empty());
            AM_EXPECT_EQ(0.0f, PeakBetween(paused, 11000, 19900));
            AM_EXPECT(PeakBetween(paused, 23000, 30720) > 0.0f);

            CheckPassesLeft();
        }

    private:
        /// Three passes of 12000 samples, paused while virtual in the last one: only the end of that one is left.
        void CheckPassesLeft()
        {
            StopRecord stops;
            auto quiet = std::make_shared<Channel>();
            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, StereoSettings(76800),
                { { 800, "play",
                    [&stops, quiet]()
                    {
                        AM_UNUSED(FillRealChannels(0.01f));
                        *quiet = amEngine->Play(amEngine->GetSoundHandle(kLoopedToneName), AmVector3{ 0.0f, 0.0f, 0.0f }, 0.005f);
                        quiet->On(eChannelEvent_Stop, &RecordStop, &stops);
                    } },
                  { 30000, "pause",
                    [=]()
                    {
                        quiet->Pause(0.0);
                    } },
                  { 40000, "resume",
                    [&stops, quiet, this]()
                    {
                        AM_EXPECT_EQ(0, stops.count);
                        quiet->Resume(0.0);
                    } },
                  { 76000, "check", [&stops, this]()
                    {
                        AM_EXPECT_EQ(1, stops.count);
                        AM_EXPECT(stops.clock > 44000 && stops.clock < 52000);
                    } } });
            AM_EXPECT(outcome.error.empty());
        }
    };

    AM_REGISTER_TEST(fidelity_engine, virtual_channels_can_be_stopped_and_paused);
} // namespace SparkyStudios::Audio::Amplitude::Tests
