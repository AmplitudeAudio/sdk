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

#include <SparkyStudios/Audio/Amplitude/Amplitude.h>

#include <Core/Engine.h>
#include <Core/EngineInternalState.h>

#include "EngineTestCase.h"
#include "TestRegistry.h"

using namespace SparkyStudios::Audio::Amplitude;

namespace SparkyStudios::Audio::Amplitude::Tests
{
    AM_TEST_CASE(EngineTestCase, core_engine, playing_sound_dereferences_properly_on_unload)
    {
    public:
        void Run() override
        {
            Entity entity = amEngine->AddEntity(100);
            SoundHandle test_sound_01 = amEngine->GetSoundHandle("test_sound_01");

            Channel channel = amEngine->Play(test_sound_01, entity);
            AdvanceFrames(2);

            AM_EXPECT(channel.Valid());
            AM_EXPECT(channel.Playing());

            // Unload the soundbank while the sound is still playing.
            amEngine->UnloadSoundBank(AM_OS_STRING("tests.init.ambank"));

            // The sound holds its asset: it goes on until it is stopped.
            AdvanceFrames(2);
            AM_EXPECT(channel.Playing());
            channel.Stop(0.0);

            const auto state = static_cast<EngineImpl*>(amEngine)->GetState();
            AM_EXPECT(WaitUntil(
                [&]()
                {
                    return state->sound_map.empty() && state->attenuation_map.empty();
                }));

            // Do not remove the entity so the channel halts naturally during the soundbank unload
            // or engine teardown, asserting proper release of resources without a SIGABRT.
        }
    };

    AM_REGISTER_TEST(core_engine, playing_sound_dereferences_properly_on_unload);
} // namespace SparkyStudios::Audio::Amplitude::Tests
