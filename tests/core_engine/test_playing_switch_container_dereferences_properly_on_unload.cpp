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
    AM_TEST_CASE(EngineTestCase, core_engine, playing_switch_container_dereferences_properly_on_unload)
    {
    public:
        void Run() override
        {
            Entity entity = amEngine->AddEntity(100);
            SwitchContainerHandle footsteps = amEngine->GetSwitchContainerHandle("footsteps");

            Channel channel = amEngine->Play(footsteps, entity);
            AdvanceFrames(2);

            AM_EXPECT(channel.Valid());
            AM_EXPECT(channel.Playing());

            // Deliberately unload the soundbank while the switch container is still playing.
            // Before the dereferencing fix, this would cause a memory leak and a SIGABRT on ~AttenuationImpl
            // during the engine's teardown, because SoundInstance::Destroy() would blindly decrement
            // without calling ReleaseReferences.
            amEngine->UnloadSoundBank(AM_OS_STRING("tests.init.ambank"));
            AM_EXPECT_NOT(channel.Playing());

            const auto state = static_cast<EngineImpl*>(amEngine)->GetState();
            AM_EXPECT(WaitUntil(
                [&]()
                {
                    return state->sound_map.empty() && state->attenuation_map.empty();
                }));

            // We do not remove the entity here so the channel halts either during the soundbank
            // unload or during Deinitialize(). The engine teardown shouldn't crash.
        }
    };

    AM_REGISTER_TEST(core_engine, playing_switch_container_dereferences_properly_on_unload);
} // namespace SparkyStudios::Audio::Amplitude::Tests
