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

#include <Core/Engine.h>
#include <Core/EngineInternalState.h>
#include <Core/Playback/ChannelInternalState.h>

#include "EngineTestCase.h"
#include "TestRegistry.h"

using namespace SparkyStudios::Audio::Amplitude;

namespace SparkyStudios::Audio::Amplitude::Tests
{
    AM_TEST_CASE(EngineTestCase, core_engine, sound_without_its_file_loaded_frees_its_channel)
    {
    public:
        void Run() override
        {
            const auto state = static_cast<EngineImpl*>(amEngine)->GetState();

            amEngine->UnloadSoundBank(AM_OS_STRING("tests.init.ambank"));
            AM_EXPECT(amEngine->LoadSoundBank(AM_OS_STRING("tests.init.ambank")));

            const AmSize freeChannels = state->channel_state_memory.size() - state->playing_channel_list.size();

            // Its file, and the one of a stream, are not loaded yet.
            const Channel sound = amEngine->Play(amEngine->GetSoundHandle("test_sound_06"));
            const Channel stream = amEngine->Play(amEngine->GetSoundHandle("test_sound_02"));
            AM_EXPECT(WaitUntil(
                [&]()
                {
                    return state->playing_channel_list.empty();
                }));
            AM_EXPECT_NOT(sound.Playing());
            AM_EXPECT_NOT(stream.Playing());
            AM_EXPECT_EQ(state->channel_state_memory.size() - state->playing_channel_list.size(), freeChannels);

            // Then they play.
            amEngine->StartLoadSoundFiles();
            while (!amEngine->TryFinalizeLoadSoundFiles())
                Thread::Sleep(1);

            const Channel loaded = amEngine->Play(amEngine->GetSoundHandle("test_sound_06"));
            AM_EXPECT(WaitUntil(
                [&]()
                {
                    return loaded.Playing();
                }));
        }
    };

    AM_REGISTER_TEST(core_engine, sound_without_its_file_loaded_frees_its_channel);

    AM_TEST_CASE(EngineTestCase, core_engine, commands_due_before_the_start_come_first)
    {
    public:
        void Run() override
        {
            const SoundHandle sound = amEngine->GetSoundHandle("test_sound_06");

            const AmUInt64 clock = amEngine->GetAudioClock() + 1;
            const Channel stopped = amEngine->Play(sound);
            stopped.Stop(0.0, clock);
            const Channel paused = amEngine->Play(sound);
            paused.Pause(0.0, clock);

            // The audio thread gets there before the next frame of the game.
            for (int i = 0; i < 2000 && amEngine->GetAudioClock() < clock; ++i)
                Thread::Sleep(1);
            AM_EXPECT(amEngine->GetAudioClock() >= clock);

            AdvanceFrames(3);
            AM_EXPECT_NOT(stopped.Playing());
            AM_EXPECT_NOT(paused.Playing());
            AM_EXPECT_EQ(paused.GetPlaybackState(), eChannelPlaybackState_Paused);

            paused.Resume(0.0);
            AM_EXPECT(WaitUntil(
                [&]()
                {
                    return paused.Playing();
                }));
            AM_EXPECT_NOT(stopped.Playing());
        }
    };

    AM_REGISTER_TEST(core_engine, commands_due_before_the_start_come_first);
} // namespace SparkyStudios::Audio::Amplitude::Tests
