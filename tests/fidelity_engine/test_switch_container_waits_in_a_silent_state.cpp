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

#include "EngineRenderUtils.h"
#include "PureUnitTestCase.h"
#include "TestRegistry.h"
#include <memory>

namespace SparkyStudios::Audio::Amplitude::Tests
{
    using namespace SparkyStudios::Audio::Amplitude::Fidelity;

    // The container has no sound for the second state of its switch.
    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, switch_container_waits_in_a_silent_state)
    {
    public:
        void Run() override
        {
            // Started in the first state, or in the silent one.
            for (const char* state : { kFirstSwitchStateName, kSecondSwitchStateName })
            {
                const RenderOutcome outcome = RenderFrom(state, _stops);
                AM_EXPECT(outcome.error.empty());
                AM_EXPECT_EQ(state == kFirstSwitchStateName, PeakBetween(outcome, 2000, 7000) > 0.1f);
                AM_EXPECT_EQ(0.0f, PeakBetween(outcome, 16000, 23000));
                AM_EXPECT(PeakBetween(outcome, 30000, 38000) > 0.1f);
                AM_EXPECT_EQ(1, _stops.count);
            }

            // Stopped and paused like any other channel.
            for (const bool scheduled : { false, true })
            {
                Channel channel;
                const RenderOutcome stopped = Render(
                    kDefaultAssetsPath, StereoSettings(20480),
                    { { 800, "play",
                        [&]()
                        {
                            _stops = {};
                            amEngine->GetSwitchHandle(kSwitchName)->SetState(AmString(kSecondSwitchStateName));
                            channel = amEngine->Play(amEngine->GetSwitchContainerHandle(kLayeredSwitchContainerName));
                            channel.On(eChannelEvent_Stop, &RecordStop, &_stops);
                        } },
                      { 4000, "pause",
                        [&]()
                        {
                            channel.Pause(10.0);
                            AM_EXPECT(channel.GetPlaybackState() == eChannelPlaybackState_Paused);
                            channel.Resume(10.0);
                            AM_EXPECT(channel.Playing());
                        } },
                      { 8000, "stop",
                        [&]()
                        {
                            AM_EXPECT_EQ(0, _stops.count);
                            channel.Stop(100.0, scheduled ? amEngine->GetAudioClock() + 4000 : kVoiceAsap);
                        } },
                      { 11000, "check", [&]()
                        {
                            AM_EXPECT_EQ(scheduled ? 0 : 1, _stops.count);
                        } } });
                AM_EXPECT(stopped.error.empty());
                AM_EXPECT_EQ(1, _stops.count);
            }
        }

    private:
        /// Goes to the silent state at 8000 and to the first one at 24000. The sounds of that one last 36000 samples.
        static RenderOutcome RenderFrom(const char* state, StopRecord& stops)
        {
            stops = {};
            const auto setState = [](const char* name)
            {
                amEngine->GetSwitchHandle(kSwitchName)->SetState(AmString(name));
            };

            return Render(
                kDefaultAssetsPath, StereoSettings(71680),
                { { 800, "play",
                    [=, &stops]()
                    {
                        setState(state);
                        amEngine->Play(amEngine->GetSwitchContainerHandle(kLayeredSwitchContainerName))
                            .On(eChannelEvent_Stop, &RecordStop, &stops);
                    } },
                  { 8000, "silent state",
                    [=]()
                    {
                        setState(kSecondSwitchStateName);
                    } },
                  { 24000, "first state", [=]()
                    {
                        setState(kFirstSwitchStateName);
                    } } });
        }

        StopRecord _stops;
    };

    // Two layers play the same sound while the first one fades out: only the other one has to be stopped.
    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, quick_switch_changes_leave_no_sound_behind)
    {
    public:
        void Run() override
        {
            const auto setState = [](const char* name)
            {
                return [=]()
                {
                    amEngine->GetSwitchHandle(kSwitchName)->SetState(AmString(name));
                };
            };

            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, StereoSettings(36864),
                { { 800, "play",
                    []()
                    {
                        amEngine->GetSwitchHandle(kSwitchName)->SetState(AmString(kFirstSwitchStateName));
                        amEngine->Play(amEngine->GetSwitchContainerHandle(kLayeredSwitchContainerName));
                    } },
                  { 8000, "silent", setState(kSecondSwitchStateName) },
                  { 9100, "first", setState(kFirstSwitchStateName) },
                  { 10200, "silent again", setState(kSecondSwitchStateName) },
                  { 11300, "first again", setState(kFirstSwitchStateName) },
                  { 12400, "silent for good", setState(kSecondSwitchStateName) } });
            AM_EXPECT(outcome.error.empty());
            AM_EXPECT(PeakBetween(outcome, 2000, 7000) > 0.1f);
            AM_EXPECT_EQ(0.0f, PeakBetween(outcome, 21000, 36000));
        }
    };

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, silent_switch_container_stays_virtual_when_it_loses_its_channel)
    {
    public:
        void Run() override
        {
            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, StereoSettings(16384),
                { { 800, "play",
                    [&]()
                    {
                        amEngine->GetSwitchHandle(kSwitchName)->SetState(AmString(kSecondSwitchStateName));
                        _channel = amEngine->Play(
                            amEngine->GetSwitchContainerHandle(kLayeredSwitchContainerName), AmVector3{ 0.0f, 0.0f, 0.0f }, 0.001f);
                        _channel.On(eChannelEvent_Stop, &RecordStop, &_stops);
                    } },
                  { 4000, "take its channel",
                    [&]()
                    {
                        AM_EXPECT(_channel.Playing());
                        AM_EXPECT_EQ(0, _stops.count);
                        FillRealChannels(0.5f);
                    } },
                  { 14000, "check", [&]()
                    {
                        AM_EXPECT_EQ(0, _stops.count);
                        AM_EXPECT(_channel.Playing());
                        AM_EXPECT(_channel.GetState()->IsVirtual());
                        AM_EXPECT_NOT(_channel.GetState()->IsReal());
                    } } });
            AM_EXPECT(outcome.error.empty());
        }

    private:
        Channel _channel;
        StopRecord _stops;
    };

    AM_REGISTER_TEST(fidelity_engine, switch_container_waits_in_a_silent_state);
    AM_REGISTER_TEST(fidelity_engine, quick_switch_changes_leave_no_sound_behind);
    AM_REGISTER_TEST(fidelity_engine, silent_switch_container_stays_virtual_when_it_loses_its_channel);
} // namespace SparkyStudios::Audio::Amplitude::Tests
