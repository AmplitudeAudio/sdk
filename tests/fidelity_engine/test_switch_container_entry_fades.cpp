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

#include <array>
#include <cmath>
#include <complex>
#include <map>
#include <string>

#include "EngineRenderUtils.h"
#include "PureUnitTestCase.h"
#include "TestRegistry.h"

namespace SparkyStudios::Audio::Amplitude::Tests
{
    using namespace SparkyStudios::Audio::Amplitude::Fidelity;

    /// Measures the gain of the tone and of the loop of kEntryFadesSwitchContainerName: they play at different frequencies.
    class SwitchContainerFadeTest : public PureUnitTestCase
    {
    protected:
        static constexpr double kToneHz = 500.0;
        static constexpr double kLoopHz = 997.0;
        static constexpr std::array<double, 3> kFadePositions{ 0.25, 0.5, 0.75 };

        static void SetState(const char* name)
        {
            amEngine->GetSwitchHandle(kSwitchName)->SetState(AmString(name));
        }

        /// The faders are only registered while the engine runs.
        void SampleFaders()
        {
            for (const char* name : { "Linear", "EaseIn", "EaseOut" })
            {
                const auto fader = Fader::Construct(name);
                fader->Set(0.0, 1.0);
                for (std::size_t i = 0; i < kFadePositions.size(); ++i)
                    _progress[name][i] = fader->GetFromPercentage(kFadePositions[i]);
            }
        }

        /// Amplitude and phase of a frequency. The phase stays the same as long as the same voice plays.
        static std::complex<double> ToneAt(const RenderOutcome& outcome, double frequency, double center)
        {
            constexpr std::size_t kWindow = 480;
            if (outcome.capture.channels.empty() || outcome.capture.channels[0].size() < static_cast<std::size_t>(center) + kWindow)
                return 0.0;

            double re = 0.0;
            double im = 0.0;
            const std::size_t first = static_cast<std::size_t>(center) - kWindow / 2;
            for (std::size_t i = first; i < first + kWindow; ++i)
            {
                const double phase = 2.0 * AM_PI * frequency * static_cast<double>(i) / 48000.0;
                re += outcome.capture.channels[0][i] * std::cos(phase);
                im += outcome.capture.channels[0][i] * std::sin(phase);
            }

            return 2.0 * std::complex<double>(re, im) / static_cast<double>(kWindow);
        }

        static double AmplitudeAt(const RenderOutcome& outcome, double frequency, double center)
        {
            return std::abs(ToneAt(outcome, frequency, center));
        }

        /// Checks the gain along a fade that starts at the audio clock @p start, relative to the amplitude at @p steady.
        void ExpectFade(
            const RenderOutcome& outcome, double frequency, const EntryFade& fade, AmUInt64 start, double steady, double from, double to)
        {
            const double reference = AmplitudeAt(outcome, frequency, steady);
            AM_EXPECT(reference > 0.1);

            for (std::size_t i = 0; i < kFadePositions.size(); ++i)
            {
                const double center = static_cast<double>(start) + kFadePositions[i] * fade.milliseconds * 48.0;
                const double expected = from + (to - from) * _progress[fade.fader][i];
                const double gain = AmplitudeAt(outcome, frequency, center) / reference;
                AM_EXPECT(std::abs(gain - expected) < 0.04);
            }
        }

    private:
        std::map<std::string, std::array<double, kFadePositions.size()>> _progress;
    };

    AM_TEST_CASE(SwitchContainerFadeTest, fidelity_engine, switch_container_entries_fade_with_their_own_faders)
    {
    public:
        void Run() override
        {
            AmUInt64 leaves = 0;
            AmUInt64 returns = 0;
            AmUInt64 changes = 0;
            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, StereoSettings(56320),
                { { 800, "play",
                    [&]()
                    {
                        SampleFaders();
                        SetState(kFirstSwitchStateName);
                        amEngine->Play(amEngine->GetSwitchContainerHandle(kEntryFadesSwitchContainerName));
                    } },
                  { 8000, "leave the state",
                    [&]()
                    {
                        SetState(kSecondSwitchStateName);
                        leaves = amEngine->GetAudioClock();
                    } },
                  { 24000, "return to the state",
                    [&]()
                    {
                        SetState(kFirstSwitchStateName);
                        returns = amEngine->GetAudioClock();
                    } },
                  { 40000, "go to a state with sounds", [&]()
                    {
                        SetState(kThirdSwitchStateName);
                        changes = amEngine->GetAudioClock();
                    } } });
            AM_EXPECT(outcome.error.empty());

            ExpectFade(outcome, kToneHz, kToneFadeOut, leaves, 6000.0, 1.0, 0.0);
            ExpectFade(outcome, kLoopHz, kLoopFadeOut, leaves, 6000.0, 1.0, 0.0);
            AM_EXPECT_EQ(0.0f, PeakBetween(outcome, 20000, 24000));
            ExpectFade(outcome, kToneHz, kToneFadeIn, returns, 38000.0, 0.0, 1.0);
            ExpectFade(outcome, kLoopHz, kLoopFadeIn, returns, 38000.0, 0.0, 1.0);
            ExpectFade(outcome, kToneHz, kToneFadeOut, changes, 38000.0, 1.0, 0.0);
            AM_EXPECT(std::abs(AmplitudeAt(outcome, kLoopHz, 54000.0) / AmplitudeAt(outcome, kLoopHz, 38000.0) - 1.0) < 0.04);
        }
    };

    AM_TEST_CASE(SwitchContainerFadeTest, fidelity_engine, longer_fade_of_the_game_wins_over_the_entries)
    {
    public:
        void Run() override
        {
            constexpr EntryFade kGameFade{ 300.0, "Linear" };

            Channel channel;
            AmUInt64 enters = 0;
            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, StereoSettings(40960),
                { { 800, "play and pause",
                    [&]()
                    {
                        SampleFaders();
                        SetState(kSecondSwitchStateName);
                        channel = amEngine->Play(amEngine->GetSwitchContainerHandle(kEntryFadesSwitchContainerName));
                        channel.Pause();
                    } },
                  { 4000, "resume",
                    [&]()
                    {
                        channel.Resume(kGameFade.milliseconds);
                    } },
                  { 8000, "enter the state", [&]()
                    {
                        SetState(kFirstSwitchStateName);
                        enters = amEngine->GetAudioClock();
                    } } });
            AM_EXPECT(outcome.error.empty());

            for (const double frequency : { kToneHz, kLoopHz })
                ExpectFade(outcome, frequency, kGameFade, enters, 30000.0, 0.0, 1.0);
        }
    };

    AM_TEST_CASE(SwitchContainerFadeTest, fidelity_engine, switch_container_entries_can_share_a_sound)
    {
    public:
        void Run() override
        {
            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, StereoSettings(51200),
                { { 800, "play",
                    []()
                    {
                        SetState(kFirstSwitchStateName);
                        amEngine->Play(amEngine->GetSwitchContainerHandle(kSharedSoundSwitchContainerName));
                    } },
                  { 8000, "same sound, with the entry that continues",
                    []()
                    {
                        SetState(kSecondSwitchStateName);
                    } },
                  { 22000, "the loop continues, and the tone plays twice",
                    []()
                    {
                        SetState(kThirdSwitchStateName);
                    } },
                  { 34000, "leave both", []()
                    {
                        SetState(kFirstSwitchStateName);
                    } } });
            AM_EXPECT(outcome.error.empty());

            const std::complex<double> loop = ToneAt(outcome, kLoopHz, 20000.0);
            AM_EXPECT(std::abs(loop) > 0.1);

            // The loop does not start again when its entry has both states: neither during the change, nor after it.
            for (const double center : { 23500.0, 25000.0, 26500.0, 32000.0 })
            {
                AM_EXPECT(AmplitudeAt(outcome, kLoopHz, center) > 0.1);
                AM_EXPECT(std::abs(std::arg(ToneAt(outcome, kLoopHz, center) / loop)) < 0.1);
            }

            AM_EXPECT(AmplitudeAt(outcome, kToneHz, 32000.0) > 0.1);
            AM_EXPECT(AmplitudeAt(outcome, kLoopHz, 46000.0) > 0.1);
            AM_EXPECT(AmplitudeAt(outcome, kToneHz, 46000.0) < 0.01);
        }
    };

    // The same sounds, faded by the channel instead of the switch: the fader of the container applies to all of them.
    AM_TEST_CASE(SwitchContainerFadeTest, fidelity_engine, switch_container_fader_shapes_the_fades_of_the_channel)
    {
    public:
        void Run() override
        {
            constexpr EntryFade kChannelFade{ 200.0, "Linear" };

            Channel channel;
            AmUInt64 pauses = 0;
            AmUInt64 resumes = 0;
            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, StereoSettings(56320),
                { { 800, "play",
                    [&]()
                    {
                        SampleFaders();
                        SetState(kSecondSwitchStateName);
                        channel = amEngine->Play(amEngine->GetSwitchContainerHandle(kEntryFadesSwitchContainerName));
                    } },
                  // The sounds start with the fades of their entries, which must not outlive them.
                  { 2000, "enter the state",
                    []()
                    {
                        SetState(kFirstSwitchStateName);
                    } },
                  { 16000, "pause",
                    [&]()
                    {
                        channel.Pause(kChannelFade.milliseconds);
                        pauses = amEngine->GetAudioClock();
                    } },
                  { 30000, "resume", [&]()
                    {
                        channel.Resume(kChannelFade.milliseconds);
                        resumes = amEngine->GetAudioClock();
                    } } });
            AM_EXPECT(outcome.error.empty());

            for (const double frequency : { kToneHz, kLoopHz })
            {
                ExpectFade(outcome, frequency, kChannelFade, pauses, 14000.0, 1.0, 0.0);
                ExpectFade(outcome, frequency, kChannelFade, resumes, 14000.0, 0.0, 1.0);
            }
        }
    };

    AM_REGISTER_TEST(fidelity_engine, switch_container_entries_fade_with_their_own_faders);
    AM_REGISTER_TEST(fidelity_engine, longer_fade_of_the_game_wins_over_the_entries);
    AM_REGISTER_TEST(fidelity_engine, switch_container_entries_can_share_a_sound);
    AM_REGISTER_TEST(fidelity_engine, switch_container_fader_shapes_the_fades_of_the_channel);
} // namespace SparkyStudios::Audio::Amplitude::Tests
