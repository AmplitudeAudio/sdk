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
    AM_TEST_CASE(EngineTestCase, core_engine, invalid_handles_are_safe)
    {
    public:
        void Run() override
        {
            CheckEntity(Entity());
            CheckListener(Listener());
            CheckEnvironment(Environment());
            CheckRoom(Room());

            const Bus bus = amEngine->FindBus("no such bus");
            AM_EXPECT_NOT(bus.Valid());
            bus.SetGain(1.0f);
            bus.FadeTo(1.0f, 10.0);
            bus.SetMute(true);
            AM_EXPECT_EQ(kAmInvalidObjectId, bus.GetId());
            AM_EXPECT(bus.GetName().empty());
            AM_EXPECT_EQ(0.0f, bus.GetGain());
            AM_EXPECT_EQ(0.0f, bus.GetFinalGain());
            AM_EXPECT_NOT(bus.IsMuted());

            const ChannelInstance instance;
            instance.SetLocation({ 1.0f, 2.0f, 3.0f });
            instance.SetOrientation(Orientation::Zero());
            instance.ResetOrientation();
            instance.SetObstruction(1.0f);
            instance.ResetObstruction();
            instance.SetOcclusion(1.0f);
            instance.ResetOcclusion();
            instance.SetRoom(Room());
            instance.ResetRoom();
            instance.SetWeight(1.0f);
            AM_EXPECT(IsZero(instance.GetLocation()));
            AM_EXPECT(IsZero(instance.GetDirection()));
            AM_EXPECT(IsZero(instance.GetUp()));
            AM_EXPECT_EQ(0.0f, instance.GetWeight());
            AM_EXPECT_NOT(instance.GetRoom().Valid());

            // The handles the game kept are the ones that matter: these had a state, and lost it.
            const Entity entity = amEngine->AddEntity(500);
            const Listener listener = amEngine->AddListener(500);
            const Environment environment = amEngine->AddEnvironment(500);
            const Room room = amEngine->AddRoom(500);
            AM_EXPECT(entity.Valid() && listener.Valid() && environment.Valid() && room.Valid());

            entity.SetLocation({ 1.0f, 2.0f, 3.0f });
            listener.SetLocation({ 1.0f, 2.0f, 3.0f });

            amEngine->RemoveEntity(&entity);
            amEngine->RemoveListener(&listener);
            amEngine->RemoveEnvironment(&environment);
            amEngine->RemoveRoom(&room);

            CheckEntity(entity);
            CheckListener(listener);
            CheckEnvironment(environment);
            CheckRoom(room);
        }

    private:
        static bool IsZero(const AmVector3& v)
        {
            return v.x == 0.0f && v.y == 0.0f && v.z == 0.0f;
        }

        void CheckEntity(const Entity& entity)
        {
            AM_EXPECT_NOT(entity.Valid());
            entity.SetLocation({ 4.0f, 5.0f, 6.0f });
            entity.SetOrientation(Orientation::Zero());
            entity.SetObstruction(1.0f);
            entity.SetOcclusion(1.0f);
            entity.SetDirectivity(1.0f, 1.0f);
            entity.SetEnvironmentFactor(1, 1.0f);
            entity.SetRoom(Room());
            entity.Update(0.0);
            AM_EXPECT(IsZero(entity.GetLocation()));
            AM_EXPECT(IsZero(entity.GetVelocity()));
            AM_EXPECT(IsZero(entity.GetDirection()));
            AM_EXPECT_EQ(0.0f, entity.GetObstruction());
            AM_EXPECT_EQ(0.0f, entity.GetEnvironmentFactor(1));
            AM_EXPECT(entity.GetEnvironments().empty());
            AM_EXPECT_NOT(entity.GetRoom().Valid());
            AM_EXPECT_EQ(0ULL, entity.GetActiveChannelCount());
        }

        void CheckListener(const Listener& listener)
        {
            AM_EXPECT_NOT(listener.Valid());
            listener.SetLocation({ 4.0f, 5.0f, 6.0f });
            listener.SetOrientation(Orientation::Zero());
            listener.SetDirectivity(1.0f, 1.0f);
            listener.Update(0.0);
            AM_EXPECT_EQ(kAmInvalidObjectId, listener.GetId());
            AM_EXPECT(IsZero(listener.GetLocation()));
            AM_EXPECT(IsZero(listener.GetVelocity()));
            AM_EXPECT_EQ(0.0f, listener.GetDirectivity());
            AM_EXPECT_EQ(1.0f, listener.GetInverseMatrix()[3][3]);
        }

        void CheckEnvironment(const Environment& environment)
        {
            AM_EXPECT_NOT(environment.Valid());
            environment.SetLocation({ 4.0f, 5.0f, 6.0f });
            environment.SetOrientation(Orientation::Zero());
            environment.SetEffect("no such effect");
            environment.SetEffect(static_cast<AmEffectID>(1));
            environment.SetEffect(static_cast<const Effect*>(nullptr));
            environment.SetZone(nullptr);
            environment.Update(0.0);
            AM_EXPECT(IsZero(environment.GetLocation()));
            AM_EXPECT_EQ(0.0f, environment.GetFactor(kVector3Zero));
            AM_EXPECT_EQ(0.0f, environment.GetFactor(Entity()));
            AM_EXPECT(environment.GetEffect() == nullptr);
            AM_EXPECT(environment.GetZone() == nullptr);
        }

        void CheckRoom(const Room& room)
        {
            AM_EXPECT_NOT(room.Valid());
            room.SetLocation({ 4.0f, 5.0f, 6.0f });
            room.SetOrientation(Orientation::Zero());
            room.SetDimensions({ 1.0f, 1.0f, 1.0f });
            room.SetShape(BoxShape(1.0f, 1.0f, 1.0f));
            room.SetAllWallMaterials(RoomWallMaterial());
            room.SetWallMaterial(eRoomWall_Left, RoomWallMaterial());
            room.SetWallMaterials(
                RoomWallMaterial(), RoomWallMaterial(), RoomWallMaterial(), RoomWallMaterial(), RoomWallMaterial(), RoomWallMaterial());
            room.SetGain(1.0f);
            room.Update(0.0);
            AM_EXPECT(IsZero(room.GetLocation()));
            AM_EXPECT(IsZero(room.GetDimensions()));
            AM_EXPECT_EQ(0.0f, room.GetGain());
            AM_EXPECT_EQ(0.0f, room.GetVolume());
            AM_EXPECT_EQ(0.0f, room.GetSurfaceArea(eRoomWall_Left));
        }
    };

    AM_REGISTER_TEST(core_engine, invalid_handles_are_safe);
} // namespace SparkyStudios::Audio::Amplitude::Tests
