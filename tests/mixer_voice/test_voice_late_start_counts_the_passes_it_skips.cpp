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

#include <SparkyStudios/Audio/Amplitude/Amplitude.h>

#include <Mixer/Voice/Voice.h>

#include "DSPTestCase.h"
#include "TestRegistry.h"
#include "VoiceTestUtils.h"

using namespace SparkyStudios::Audio::Amplitude;

namespace SparkyStudios::Audio::Amplitude::Tests
{
    // The voice starts after the clock of its start position: the loop seams in between are behind it.
    AM_TEST_CASE(DSPTestCase, mixer_voice, voice_late_start_counts_the_passes_it_skips)
    {
    public:
        void Run() override
        {
            // Passes left at the start position, and where the sound ends.
            Check(2, 1010);
            Check(3, 2010);

            // Over before the voice starts: only its last frame is left.
            Check(1, 101);
        }

    private:
        void Check(AmUInt32 loopCount, AmUInt64 end)
        {
            const AudioBuffer ramp = MakeRamp(1000, 1.0f / 65536.0f);
            VoiceSettings settings = MakeVoiceSettings(ramp, 48000, 256, true);
            settings.loopCount = loopCount;
            settings.startPosition = 990;
            settings.startPositionClock = 0;
            settings.startFrame = 100;

            auto voice = std::make_unique<Voice>();
            AM_EXPECT(voice->Initialize(settings));
            const VoiceRun run = RunVoice(*voice, 4096, 256);

            AM_EXPECT_EQ(ramp[0][loopCount == 1 ? 999 : 90], run.source[100]);

            const VoiceEvent* ended = FindEvent(run, eVoiceEventKind::Ended);
            AM_EXPECT_NOT(ended == nullptr);
            if (ended != nullptr)
                AM_EXPECT_EQ(end, ended->frame);
        }
    };

    AM_REGISTER_TEST(mixer_voice, voice_late_start_counts_the_passes_it_skips);
} // namespace SparkyStudios::Audio::Amplitude::Tests
