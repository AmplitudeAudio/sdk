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

#include <Core/EntityInternalState.h>
#include <Core/EnvironmentInternalState.h>
#include <Mixer/LayerScene.h>
#include <Mixer/Nodes/EnvironmentEffectNode.h>

#include "EngineTestCase.h"
#include "NodeTestCase.h"
#include "TestRegistry.h"

using namespace SparkyStudios::Audio::Amplitude;

namespace SparkyStudios::Audio::Amplitude::Tests
{
    AM_TEST_CASE(EngineTestCase, mixer_nodes, environment_effect_node_adds_only_the_wet_part)
    {
    public:
        void Run() override
        {
            SpatialMockLayer layer;
            layer.SetSampleRate(kRate);

            EnvironmentEffectNodeInstance node;
            node.Initialize(1, &layer, nullptr, 0);
            node.Configure(kFrames, 1);

            // A 2400 Hz low pass.
            const Environment environment = amEngine->AddEnvironment(kEnvironment);
            environment.SetEffect("lpf");

            LayerScene scene;
            node.PrepareScene(scene);
            AM_EXPECT(node.ShouldSkip());

            SetAmount(scene, 0.0f);
            node.PrepareScene(scene);
            AM_EXPECT(node.ShouldSkip());

            // What the effect removes is not in what the node adds, whatever the amount.
            SetAmount(scene, 0.25f);
            node.PrepareScene(scene);
            AM_EXPECT_NOT(node.ShouldSkip());
            AM_EXPECT(RenderTone(node, 15000.0f) < 0.02f * 0.25f);

            const AmReal32 quarter = RenderTone(node, 200.0f);
            AM_EXPECT(std::abs(quarter - 0.25f) < 0.02f);

            SetAmount(scene, 1.0f);
            node.PrepareScene(scene);
            AM_EXPECT(std::abs(RenderTone(node, 200.0f) - 4.0f * quarter) < 0.04f);

            // An entity that left keeps nothing; neither does an environment without an effect.
            SetAmount(scene, 0.0f);
            node.PrepareScene(scene);
            AM_EXPECT(node.ShouldSkip());

            SetAmount(scene, 1.0f);
            environment.SetEffect("bassboost");
            node.PrepareScene(scene);
            AM_EXPECT_NOT(node.ShouldSkip());
            AM_EXPECT(RenderTone(node, 15000.0f) > 0.5f);

            environment.SetEffect(static_cast<const Effect*>(nullptr));
            node.PrepareScene(scene);
            AM_EXPECT(node.ShouldSkip());

            scene.entity.CopyFrom(nullptr);
            node.PrepareScene(scene);
            AM_EXPECT(node.ShouldSkip());
        }

    private:
        static constexpr AmEnvironmentID kEnvironment = 1234;
        static constexpr AmUInt64 kFrames = 512;
        static constexpr AmUInt32 kRate = 48000;

        static void SetAmount(LayerScene& scene, AmReal32 amount)
        {
            EntityInternalState entity;
            entity.SetId(1);
            entity.SetEnvironmentFactor(kEnvironment, amount);
            scene.entity.CopyFrom(&entity);
        }

        /// The gain of a sine through the node, once settled.
        static AmReal32 RenderTone(EnvironmentEffectNodeInstance& node, AmReal32 frequency)
        {
            AudioBuffer input(kFrames, 1);
            AmReal32 peak = 0.0f;
            for (AmUInt64 block = 0; block < 20; ++block)
            {
                for (AmUInt64 i = 0; i < kFrames; ++i)
                    input[0][i] = std::sin(2.0f * AM_PI32 * frequency * static_cast<AmReal32>(block * kFrames + i) / kRate);

                const AudioBuffer* output = node.Process(&input);
                for (AmUInt64 i = 0; block >= 15 && i < kFrames; ++i)
                    peak = std::max(peak, std::abs((*output)[0][i]));
            }

            return peak;
        }
    };

    AM_REGISTER_TEST(mixer_nodes, environment_effect_node_adds_only_the_wet_part);
} // namespace SparkyStudios::Audio::Amplitude::Tests
