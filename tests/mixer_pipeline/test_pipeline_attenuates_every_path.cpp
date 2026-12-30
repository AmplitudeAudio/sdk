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

#include <Mixer/Pipeline.h>

#include "EngineTestCase.h"
#include "TestRegistry.h"

using namespace SparkyStudios::Audio::Amplitude;

namespace SparkyStudios::Audio::Amplitude::Tests
{
    AM_TEST_CASE(EngineTestCase, mixer_pipeline, pipeline_attenuates_every_path)
    {
    public:
        void Run() override
        {
            // Input - Attenuation - Output.
            AM_EXPECT(Check({ { 1, "Input", {} }, { 2, "Attenuation", { 1 } }, { 9, "Output", { 2 } } }));

            // Nothing between Input and Output.
            AM_EXPECT_NOT(Check({ { 1, "Input", {} }, { 9, "Output", { 1 } } }));

            // A mixer of an attenuated branch and a dry one.
            AM_EXPECT_NOT(Check({ { 1, "Input", {} }, { 2, "Attenuation", { 1 } }, { 3, "Mixer", { 2, 1 } }, { 9, "Output", { 3 } } }));

            // Two branches sharing the attenuated node: a node reached twice is not a cycle.
            AM_EXPECT(Check(
                { { 1, "Input", {} },
                  { 2, "Attenuation", { 1 } },
                  { 3, "Occlusion", { 2 } },
                  { 4, "Obstruction", { 3 } },
                  { 5, "NearFieldEffect", { 3 } },
                  { 6, "Mixer", { 4, 5 } },
                  { 9, "Output", { 6 } } }));

            // The engine's loaded test pipeline.
            const auto* loaded = static_cast<const PipelineImpl*>(amEngine->GetPipelineHandle());
            AM_EXPECT(loaded->AttenuatesEveryPath());

            // Broken graphs: nothing is proven, so the answer is no.
            AM_EXPECT_NOT(Check({ { 1, "Input", {} }, { 9, "Output", { 9 } } }));
            AM_EXPECT_NOT(Check({ { 1, "Input", {} }, { 2, "Attenuation", { 1 } } }));
            AM_EXPECT_NOT(Check({ { 1, "Input", {} }, { 2, "Attenuation", { 1 } }, { 9, "Output", { 42 } } }));
            AM_EXPECT_NOT(Check({ { 1, "Input", {} }, { 9, "Output", {}, true } }));
            AM_EXPECT_NOT(Check({ { 1, "Input", {} }, { 2, "Occlusion", { 3 } }, { 3, "Obstruction", { 2 } }, { 9, "Output", { 2 } } }));
            AM_EXPECT_NOT(Check({}));
            AM_EXPECT_NOT(Check({ { 1, "Input", {} }, { 2, "Attenuation", { 1 } }, { 2, "Output", { 1 } } }));
            AM_EXPECT_NOT(Check({ { 1, "Input", {} }, { 2, "Attenuation", { 1 } }, { 8, "Output", { 1 } }, { 9, "Output", { 2 } } }));
        }

    private:
        struct NodeSpec
        {
            AmUInt64 id;
            const char* name;
            std::vector<uint32_t> consume;
            bool nullConsume = false;
        };

        static bool Check(const std::vector<NodeSpec>& specs)
        {
            flatbuffers::FlatBufferBuilder builder;
            std::vector<flatbuffers::Offset<PipelineNodeDefinition>> nodes;

            for (const auto& spec : specs)
                nodes.push_back(
                    CreatePipelineNodeDefinitionDirect(builder, spec.id, spec.name, spec.nullConsume ? nullptr : &spec.consume));

            builder.Finish(CreatePipelineDefinitionDirect(builder, 1, "test", &nodes));

            return PipelineAttenuatesEveryPath(GetPipelineDefinition(builder.GetBufferPointer()));
        }
    };

    AM_REGISTER_TEST(mixer_pipeline, pipeline_attenuates_every_path);
} // namespace SparkyStudios::Audio::Amplitude::Tests
