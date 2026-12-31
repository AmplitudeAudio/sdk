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

#include <Core/Playback/ChannelInternalState.h>

#include "EngineTestCase.h"
#include "TestRegistry.h"

using namespace SparkyStudios::Audio::Amplitude;

namespace SparkyStudios::Audio::Amplitude::Tests
{
    // The game may set them long before it plays a sound, and never again.
    AM_TEST_CASE(EngineTestCase, core_engine, sound_starts_with_the_obstruction_of_its_entity)
    {
    public:
        void Run() override
        {
            // Entity scoped.
            SoundHandle sound = amEngine->GetSoundHandle("test_sound_09");

            Entity entity = amEngine->AddEntity(4344);
            AM_EXPECT(entity.Valid());
            entity.SetObstruction(0.3f);
            entity.SetOcclusion(0.6f);

            const Channel channel = amEngine->Play(sound, entity);
            AM_EXPECT(channel.Valid());
            AM_EXPECT_EQ(0.3f, channel.GetState()->GetObstruction());
            AM_EXPECT_EQ(0.6f, channel.GetState()->GetOcclusion());

            // It still follows the entity.
            entity.SetObstruction(0.5f);
            entity.SetOcclusion(0.0f);
            AM_EXPECT_EQ(0.5f, channel.GetState()->GetObstruction());
            AM_EXPECT_EQ(0.0f, channel.GetState()->GetOcclusion());

            // The next sound of another entity takes nothing from it.
            Entity other = amEngine->AddEntity(4345);
            const Channel otherChannel = amEngine->Play(sound, other);
            AM_EXPECT(otherChannel.Valid());
            AM_EXPECT_EQ(0.0f, otherChannel.GetState()->GetObstruction());
            AM_EXPECT_EQ(0.0f, otherChannel.GetState()->GetOcclusion());

            channel.Stop(0.0);
            otherChannel.Stop(0.0);
        }
    };

    AM_REGISTER_TEST(core_engine, sound_starts_with_the_obstruction_of_its_entity);
} // namespace SparkyStudios::Audio::Amplitude::Tests
