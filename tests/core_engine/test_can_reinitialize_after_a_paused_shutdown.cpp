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

#include "EngineTestCase.h"
#include "TestRegistry.h"

using namespace SparkyStudios::Audio::Amplitude;

namespace SparkyStudios::Audio::Amplitude::Tests
{
    // The starts queued while the engine is paused point into the state the shutdown releases.
    AM_TEST_CASE(EngineTestCase, core_engine, can_reinitialize_after_a_paused_shutdown)
    {
    public:
        void Run() override
        {
            amEngine->Pause(true);
            for (int i = 0; i < 8; ++i)
                AM_UNUSED(amEngine->Play("throw_01"));

            AM_EXPECT(amEngine->Deinitialize());
            AM_EXPECT(amEngine->Initialize(GetConfigFile()));
            amEngine->EnsureSoundBankLoaded(AM_OS_STRING("tests.init.ambank"));
            amEngine->StartLoadSoundFiles();
            while (!amEngine->TryFinalizeLoadSoundFiles())
                Thread::Sleep(1);

            AM_EXPECT_NOT(amEngine->GetDefaultListener().Valid());

            AM_UNUSED(amEngine->AddListener(1));
            amEngine->SetDefaultListener(1);

            const Channel channel = amEngine->Play("throw_01");
            AdvanceFrames(2);
            AM_EXPECT(channel.Playing());
        }
    };

    AM_REGISTER_TEST(core_engine, can_reinitialize_after_a_paused_shutdown);
} // namespace SparkyStudios::Audio::Amplitude::Tests
