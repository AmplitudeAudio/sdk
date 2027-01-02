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

#include <functional>
#include <random>

#include <SparkyStudios/Audio/Amplitude/Amplitude.h>

#include <Sound/Attenuation.h>

#include "AttenuationTestUtils.h"
#include "EngineTestCase.h"
#include "TestRegistry.h"

using namespace SparkyStudios::Audio::Amplitude;
namespace Reference = AttenuationReference;

namespace SparkyStudios::Audio::Amplitude::Tests
{
    namespace
    {
        const Reference::Setup kSetup{ 12.0, 0.125 };
        const AmVector3 kSoundLocation{ 7.0f, -3.0f, 2.0f };

        using Model = std::function<double(const Reference::Point&)>;
    } // namespace

    class AttenuationShapeTestCase : public EngineTestCase
    {
    protected:
        /// Compares the engine with the model at many points around a sound, turned by the given angles. A null
        /// orientation is the overload that takes none.
        void Compare(const Attenuation& attenuation, const Model& model, const AmReal32* angles)
        {
            const AmReal32 yaw = angles != nullptr ? angles[0] : 0.0f;
            const AmReal32 pitch = angles != nullptr ? angles[1] : 0.0f;
            const AmReal32 roll = angles != nullptr ? angles[2] : 0.0f;
            const Orientation orientation(yaw, pitch, roll);

            std::mt19937 random(1234);
            std::uniform_real_distribution<double> coordinate(-16.0, 16.0);
            std::uniform_real_distribution<double> closeBy(-6.0, 6.0);

            const Listener listener = amEngine->GetListener(1);
            AM_EXPECT(listener.Valid());

            AmUInt32 compared = 0;
            AmUInt32 mismatches = 0;
            for (int i = 0; i < 6000; ++i)
            {
                // Half of the points close to the sound, where the shapes are.
                auto& range = i % 2 == 0 ? coordinate : closeBy;
                const Reference::Point local{ range(random), range(random), range(random) };
                const double expected = model(local);

                // Leave out the points that sit on a step of the model, where rounding picks either side.
                bool onStep = false;
                for (int axis = 0; axis < 6 && !onStep; ++axis)
                {
                    Reference::Point moved = local;
                    (axis / 2 == 0 ? moved.x : axis / 2 == 1 ? moved.y : moved.z) += axis % 2 == 0 ? 0.001 : -0.001;
                    onStep = std::abs(model(moved) - expected) > 0.005;
                }

                if (onStep)
                    continue;

                const Reference::Point offset = Reference::ToWorld(local, yaw, pitch, roll);
                listener.SetLocation(Add(
                    kSoundLocation, { static_cast<AmReal32>(offset.x), static_cast<AmReal32>(offset.y), static_cast<AmReal32>(offset.z) }));

                const AmReal32 actual = angles != nullptr ? attenuation.GetGain(kSoundLocation, orientation, listener)
                                                          : attenuation.GetGain(kSoundLocation, listener);

                ++compared;
                if (std::abs(actual - expected) <= 0.002)
                    continue;

                if (++mismatches == 1)
                    amLogError(
                        "First mismatch at local (%f, %f, %f), angles (%f, %f, %f): engine %f, model %f.", local.x, local.y, local.z, yaw,
                        pitch, roll, actual, expected);
            }

            // The shapes are shared by every sound using the attenuation, and read from several threads: evaluating moves none.
            const auto* zone = dynamic_cast<const Zone*>(attenuation.GetShape());
            AM_EXPECT_EQ(kVector3Zero, zone->GetLocation());

            AM_EXPECT(compared > 5000);
            AM_EXPECT_EQ(0u, mismatches);
        }

        /// Without an orientation, then with several.
        void CompareAll(const Attenuation& attenuation, const Model& oriented, const Model& unoriented)
        {
            Compare(attenuation, unoriented, nullptr);

            constexpr AmReal32 kAngles[][3] = {
                { 0.0f, 0.0f, 0.0f }, { 1.1f, 0.0f, 0.0f }, { 0.0f, 0.8f, 0.0f }, { 0.0f, 0.0f, -0.9f }, { 2.3f, -0.7f, 0.5f }
            };
            for (const auto& angles : kAngles)
                Compare(attenuation, oriented, angles);
        }
    };

    AM_TEST_CASE(AttenuationShapeTestCase, math_attenuation_shapes, sphere_matches_an_independent_model)
    {
    public:
        void Run() override
        {
            AttenuationImpl attenuation;
            LoadAttenuation(
                attenuation, kSetup, ZoneDefinition_Sphere,
                [](flatbuffers::FlatBufferBuilder& builder)
                {
                    const SphereShapeDefinition inner(3.0f), outer(8.0f);
                    return CreateSphereZoneSettings(builder, &inner, &outer).Union();
                });

            const Model model = [](const Reference::Point& p)
            {
                return Reference::Sphere(kSetup, p, 3.0, 8.0);
            };
            CompareAll(attenuation, model, model);
        }
    };

    AM_TEST_CASE(AttenuationShapeTestCase, math_attenuation_shapes, box_matches_an_independent_model)
    {
    public:
        void Run() override
        {
            AttenuationImpl attenuation;
            LoadAttenuation(
                attenuation, kSetup, ZoneDefinition_Box,
                [](flatbuffers::FlatBufferBuilder& builder)
                {
                    const BoxShapeDefinition inner(2.0f, 1.5f, 2.5f), outer(5.0f, 4.0f, 6.0f);
                    return CreateBoxZoneSettings(builder, &inner, &outer).Union();
                });

            const Model model = [](const Reference::Point& p)
            {
                return Reference::Box(kSetup, p, { 2.0, 1.5, 2.5 }, { 5.0, 4.0, 6.0 });
            };
            CompareAll(attenuation, model, model);
        }
    };

    AM_TEST_CASE(AttenuationShapeTestCase, math_attenuation_shapes, cone_matches_an_independent_model)
    {
    public:
        void Run() override
        {
            AttenuationImpl attenuation;
            LoadAttenuation(
                attenuation, kSetup, ZoneDefinition_Cone,
                [](flatbuffers::FlatBufferBuilder& builder)
                {
                    const ConeShapeDefinition inner(2.0f, 5.0f), outer(5.0f, 9.0f);
                    return CreateConeZoneSettings(builder, &inner, &outer).Union();
                });

            CompareAll(
                attenuation,
                [](const Reference::Point& p)
                {
                    return Reference::OrientedCone(kSetup, p, { 2.0, 5.0 }, { 5.0, 9.0 });
                },
                [](const Reference::Point& p)
                {
                    return Reference::UnorientedCone(kSetup, p);
                });
        }
    };

    AM_TEST_CASE(AttenuationShapeTestCase, math_attenuation_shapes, capsule_matches_an_independent_model)
    {
    public:
        void Run() override
        {
            AttenuationImpl attenuation;
            LoadAttenuation(
                attenuation, kSetup, ZoneDefinition_Capsule,
                [](flatbuffers::FlatBufferBuilder& builder)
                {
                    const CapsuleShapeDefinition inner(2.0f, 5.0f), outer(4.0f, 8.0f);
                    return CreateCapsuleZoneSettings(builder, &inner, &outer).Union();
                });

            const Model model = [](const Reference::Point& p)
            {
                return Reference::CapsuleGain(kSetup, p, { 2.0, 5.0 }, { 4.0, 8.0 });
            };
            CompareAll(attenuation, model, model);
        }
    };

    AM_REGISTER_TEST(math_attenuation_shapes, sphere_matches_an_independent_model);
    AM_REGISTER_TEST(math_attenuation_shapes, box_matches_an_independent_model);
    AM_REGISTER_TEST(math_attenuation_shapes, cone_matches_an_independent_model);
    AM_REGISTER_TEST(math_attenuation_shapes, capsule_matches_an_independent_model);
} // namespace SparkyStudios::Audio::Amplitude::Tests
