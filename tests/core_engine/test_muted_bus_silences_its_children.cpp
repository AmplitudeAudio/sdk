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
    AM_TEST_CASE(EngineTestCase, core_engine, muted_bus_silences_its_children)
    {
    public:
        void Run() override
        {
            Bus master = amEngine->FindBus("master");
            const Bus effects = amEngine->FindBus("effects");
            AM_EXPECT(master.Valid() && effects.Valid());

            AdvanceFrames(2);
            AM_EXPECT(effects.GetFinalGain() > 0.0f);

            master.SetMute(true);
            AdvanceFrames(2);
            AM_EXPECT_EQ(0.0f, effects.GetFinalGain());
            AM_EXPECT_NOT(effects.IsMuted());

            master.SetMute(false);
            AdvanceFrames(2);
            AM_EXPECT(effects.GetFinalGain() > 0.0f);
        }
    };

    AM_REGISTER_TEST(core_engine, muted_bus_silences_its_children);
} // namespace SparkyStudios::Audio::Amplitude::Tests
