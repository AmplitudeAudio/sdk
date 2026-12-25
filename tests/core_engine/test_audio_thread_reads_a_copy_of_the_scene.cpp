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

#include <Core/EntityInternalState.h>
#include <Core/ListenerInternalState.h>
#include <Core/RoomInternalState.h>
#include <Sound/Effect.h>

#include "effect_definition_generated.h"

#include "EngineTestCase.h"
#include "TestRegistry.h"

using namespace SparkyStudios::Audio::Amplitude;

namespace SparkyStudios::Audio::Amplitude::Tests
{
    AM_TEST_CASE(EngineTestCase, core_engine, scene_copies_do_not_follow_the_game_objects)
    {
    public:
        void Run() override
        {
            const Entity entity = amEngine->AddEntity(100);
            entity.SetLocation({ 1.0f, 2.0f, 3.0f });
            entity.SetEnvironmentFactor(7, 0.5f);

            const Listener listener = amEngine->AddListener(200);
            listener.SetLocation({ 4.0f, 5.0f, 6.0f });

            const Room room = amEngine->AddRoom(300);
            room.SetGain(0.25f);

            EntityInternalState entityCopy;
            entityCopy.CopyFrom(entity.GetState());
            ListenerInternalState listenerCopy;
            listenerCopy.CopyFrom(listener.GetState());
            RoomInternalState roomCopy;
            roomCopy.CopyFrom(room.GetState());

            entity.SetLocation({ 9.0f, 9.0f, 9.0f });
            entity.SetEnvironmentFactor(7, 1.0f);
            listener.SetLocation({ 9.0f, 9.0f, 9.0f });
            room.SetGain(1.0f);

            amEngine->RemoveEntity(100);
            amEngine->RemoveListener(200);
            amEngine->RemoveRoom(300);

            AM_EXPECT(Entity(&entityCopy).Valid());
            AM_EXPECT_EQ(Entity(&entityCopy).GetLocation(), (AmVector3{ 1.0f, 2.0f, 3.0f }));
            AM_EXPECT_EQ(entityCopy.GetEnvironments().at(7), 0.5f);
            AM_EXPECT(Listener(&listenerCopy).Valid());
            AM_EXPECT_EQ(Listener(&listenerCopy).GetLocation(), (AmVector3{ 4.0f, 5.0f, 6.0f }));
            AM_EXPECT(Room(&roomCopy).Valid());
            AM_EXPECT_EQ(Room(&roomCopy).GetGain(), 0.25f);

            // A copy of nothing is not a valid object.
            entityCopy.CopyFrom(nullptr);
            listenerCopy.CopyFrom(nullptr);
            roomCopy.CopyFrom(nullptr);
            AM_EXPECT_NOT(Entity(&entityCopy).Valid());
            AM_EXPECT_NOT(Listener(&listenerCopy).Valid());
            AM_EXPECT_NOT(Room(&roomCopy).Valid());
        }
    };

    AM_REGISTER_TEST(core_engine, scene_copies_do_not_follow_the_game_objects);

    AM_TEST_CASE(EngineTestCase, core_engine, effect_parameters_reach_the_filter_when_applied)
    {
    public:
        void Run() override
        {
            const RtpcHandle rtpc = amEngine->GetRtpcHandle("rtpc_player_height");
            AM_EXPECT(rtpc != nullptr);
            if (rtpc == nullptr)
                return;

            flatbuffers::FlatBufferBuilder builder;
            const CurvePointDefinition start(0.0, 0.0f), end(1.0, 1.0f);
            const auto part = CreateCurvePartDefinition(builder, &start, &end, builder.CreateString("Linear"));
            const auto curve = CreateCurveDefinition(builder, builder.CreateVector(std::vector{ part }));
            const auto wet = CreateRtpcCompatibleValue(builder, ValueKind_RTPC, 0.0f, CreateRtpcParameter(builder, rtpc->GetId(), curve));
            const auto parameters = builder.CreateVector(std::vector{ wet });
            builder.Finish(
                CreateEffectDefinition(builder, 777, builder.CreateString("test"), builder.CreateString("BiquadResonant"), parameters));

            EffectImpl effect;
            AM_EXPECT(effect.LoadDefinition(GetEffectDefinition(builder.GetBufferPointer()), nullptr));

            amEngine->SetRtpcValue(rtpc, rtpc->GetMinValue());
            const auto instance = effect.CreateInstance();
            AM_EXPECT(std::abs(instance->GetFilter()->GetParameter(0)) < 1e-3f);

            // The game thread only posts the value: the filter belongs to the audio thread.
            amEngine->SetRtpcValue(rtpc, rtpc->GetMaxValue());
            effect.Update(0.0);
            AM_EXPECT(std::abs(instance->GetFilter()->GetParameter(0)) < 1e-3f);

            instance->ApplyParameters();
            AM_EXPECT(std::abs(instance->GetFilter()->GetParameter(0) - 1.0f) < 1e-3f);

            // A sound that ended leaves nothing behind for the next ones.
            effect.CreateInstance().reset();
            const auto next = effect.CreateInstance();
            effect.Update(0.0);
            AM_EXPECT(next != instance);
            AM_EXPECT(std::abs(next->GetFilter()->GetParameter(0) - 1.0f) < 1e-3f);
        }
    };

    AM_REGISTER_TEST(core_engine, effect_parameters_reach_the_filter_when_applied);
} // namespace SparkyStudios::Audio::Amplitude::Tests
