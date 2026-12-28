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

#include "../math_attenuation_shapes/AttenuationTestUtils.h"
#include "EngineTestCase.h"
#include "TestRegistry.h"

using namespace SparkyStudios::Audio::Amplitude;
namespace Reference = AttenuationReference;

namespace SparkyStudios::Audio::Amplitude::Tests
{
    namespace
    {
        const Reference::Setup kPrioritySetup{ 12.0, 0.125 };

        /// Gives the attenuation the sounds under test use the given shape.
        void Reshape(ZoneDefinition type, const ZoneBuilder& zone)
        {
            auto* attenuation = static_cast<AttenuationImpl*>(amEngine->GetAttenuationHandle(static_cast<AmAttenuationID>(1)));
            LoadAttenuation(*attenuation, kPrioritySetup, type, zone);
        }

        AmReal32 Audibility(const Channel& channel)
        {
            return channel.GetState()->Priority().audibility;
        }
    } // namespace

    AM_TEST_CASE(EngineTestCase, core_engine, priority_follows_the_capsule_shape)
    {
    public:
        void Run() override
        {
            Reshape(
                ZoneDefinition_Capsule,
                [](flatbuffers::FlatBufferBuilder& builder)
                {
                    const CapsuleShapeDefinition inner(2.0f, 5.0f), outer(4.0f, 8.0f);
                    return CreateCapsuleZoneSettings(builder, &inner, &outer).Union();
                });

            const SoundHandle sound = amEngine->GetSoundHandle("throw_01");

            // The listener is at the origin: beside the upper end of the capsule, closer to it than to its centre.
            const AmReal32 atTheSound = Audibility(amEngine->Play(sound, AmVector3{ 0.0f, 0.0f, 0.0f }));
            const AmReal32 besideTheEnd = Audibility(amEngine->Play(sound, AmVector3{ -3.0f, 0.0f, -3.0f }));

            const double expected = Reference::CapsuleGain(kPrioritySetup, { 3.0, 0.0, 3.0 }, { 2.0, 5.0 }, { 4.0, 8.0 });
            AM_EXPECT(std::abs(besideTheEnd / atTheSound - expected) < 0.002);
        }
    };

    AM_TEST_CASE(EngineTestCase, core_engine, priority_follows_the_facing_of_a_cone)
    {
    public:
        void Run() override
        {
            Reshape(
                ZoneDefinition_Cone,
                [](flatbuffers::FlatBufferBuilder& builder)
                {
                    const ConeShapeDefinition inner(2.0f, 5.0f), outer(5.0f, 9.0f);
                    return CreateConeZoneSettings(builder, &inner, &outer).Union();
                });

            const SoundHandle sound = amEngine->GetSoundHandle("test_sound_attenuated_hrtf");
            AM_EXPECT(sound != nullptr);

            // A sound faces +Y unless turned, so from here the listener at the origin is behind it.
            const Entity entity = amEngine->AddEntity(77);
            entity.SetLocation({ 0.0f, 3.0f, 0.0f });

            const Channel channel = amEngine->Play(sound, entity);
            const AmReal32 behind = Audibility(channel);

            entity.SetOrientation(Orientation(AM_PI32, 0.0f, 0.0f));
            AdvanceFrames(1);
            const AmReal32 inFront = Audibility(channel);

            const Reference::Cone inner{ 2.0, 5.0 }, outer{ 5.0, 9.0 };
            const double expected = Reference::OrientedCone(kPrioritySetup, { 0.0, -3.0, 0.0 }, inner, outer) /
                Reference::OrientedCone(kPrioritySetup, { 0.0, 3.0, 0.0 }, inner, outer);
            AM_EXPECT(std::abs(behind / inFront - expected) < 0.002);
        }
    };

    AM_REGISTER_TEST(core_engine, priority_follows_the_capsule_shape);
    AM_REGISTER_TEST(core_engine, priority_follows_the_facing_of_a_cone);
} // namespace SparkyStudios::Audio::Amplitude::Tests
