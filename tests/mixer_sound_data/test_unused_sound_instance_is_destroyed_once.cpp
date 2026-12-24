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

#include <Sound/Sound.h>

#include "EngineTestCase.h"
#include "TestRegistry.h"

using namespace SparkyStudios::Audio::Amplitude;

namespace SparkyStudios::Audio::Amplitude::Tests
{
    // A loaded instance whose voice is refused is deleted by the game side, while its sound data owns it.
    AM_TEST_CASE(EngineTestCase, mixer_sound_data, unused_sound_instance_is_destroyed_once)
    {
    public:
        void Run() override
        {
            auto* sound = static_cast<SoundImpl*>(amEngine->GetSoundHandle("throw_01"));
            AM_EXPECT_NOT(sound == nullptr);
            const auto references = sound->GetRefCounter()->GetCount();

            SoundInstance* instance = sound->CreateInstance();
            instance->Load();
            AM_EXPECT_NOT(instance->GetUserData() == nullptr);
            SoundImpl::DestroyInstance(instance);

            AM_EXPECT_EQ(references, sound->GetRefCounter()->GetCount());
        }
    };

    AM_REGISTER_TEST(mixer_sound_data, unused_sound_instance_is_destroyed_once);
} // namespace SparkyStudios::Audio::Amplitude::Tests
