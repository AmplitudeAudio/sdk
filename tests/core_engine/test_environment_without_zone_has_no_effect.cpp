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

#include "EngineTestCase.h"
#include "TestRegistry.h"

using namespace SparkyStudios::Audio::Amplitude;

namespace SparkyStudios::Audio::Amplitude::Tests
{
    AM_TEST_CASE(EngineTestCase, core_engine, environment_without_zone_has_no_effect)
    {
    public:
        void Run() override
        {
            const Environment environment = amEngine->AddEnvironment(1);
            const Entity entity = amEngine->AddEntity(1);
            AM_EXPECT(environment.Valid() && entity.Valid());

            AdvanceFrames(3);
            AM_EXPECT_EQ(0.0f, environment.GetFactor(entity));

            environment.SetLocation({ 1.0f, 2.0f, 3.0f });
            environment.SetOrientation(Orientation::Zero());
            AM_EXPECT_EQ(0.0f, environment.GetLocation().x);
            AM_UNUSED(environment.GetOrientation());
            AM_UNUSED(environment.GetDirection());
            AM_UNUSED(environment.GetUp());

            amEngine->RemoveEntity(1);
            amEngine->RemoveEnvironment(1);
        }
    };

    AM_REGISTER_TEST(core_engine, environment_without_zone_has_no_effect);
} // namespace SparkyStudios::Audio::Amplitude::Tests
