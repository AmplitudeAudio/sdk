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
    AM_TEST_CASE(EngineTestCase, core_engine, removed_entity_leaves_its_sounds_in_place)
    {
    public:
        void Run() override
        {
            const Entity entity = amEngine->AddEntity(1);
            entity.SetLocation({ 3.0f, 4.0f, 5.0f });

            const Channel channel = amEngine->Play(amEngine->GetCollectionHandle("grass_footsteps"), entity);
            channel.Pause();
            AdvanceFrames(2);
            AM_EXPECT(channel.Valid());

            amEngine->RemoveEntity(1);
            AM_EXPECT_EQ(3.0f, channel.GetLocation().x);
            AM_EXPECT_EQ(4.0f, channel.GetLocation().y);
            AM_EXPECT_EQ(5.0f, channel.GetLocation().z);

            channel.Stop(0.0);
        }
    };

    AM_REGISTER_TEST(core_engine, removed_entity_leaves_its_sounds_in_place);
} // namespace SparkyStudios::Audio::Amplitude::Tests
