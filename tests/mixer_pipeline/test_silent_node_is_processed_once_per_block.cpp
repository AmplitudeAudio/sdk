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
    AM_TEST_CASE(EngineTestCase, mixer_pipeline, silent_node_is_processed_once_per_block)
    {
    public:
        void Run() override
        {
            // A node with nothing to output, like the attenuation of a source which is out of range.
            class SilentNodeInstance final : public ProcessorNodeInstance
            {
            public:
                SilentNodeInstance()
                    : ProcessorNodeInstance(true)
                {}

                const AudioBuffer* Process(const AudioBuffer*) override
                {
                    ++processCount;
                    return nullptr;
                }

                AmUInt32 processCount = 0;
            };

            AmplimixLayerImpl layer;

            PipelineImpl pipeline;
            pipeline.LoadDefinitionFromFile(
                _fileSystem->OpenFile(
                    _fileSystem->Join({ AM_OS_STRING("pipelines"), AM_OS_STRING("tests.mono_probe.ampipeline") }), eFileOpenMode_Read),
                nullptr);

            auto instance = pipeline.CreateInstance(&layer);
            AM_EXPECT_NOT(instance == nullptr);
            if (instance == nullptr)
                return;

            SilentNodeInstance node;
            node.Initialize(100, &layer, instance.get(), 0);
            node.Connect(1); // The input node.

            // Every consumer of the node asks for its output within the same block.
            AM_EXPECT(node.Provide() == nullptr);
            AM_EXPECT(node.Provide() == nullptr);
            AM_EXPECT_EQ(1, node.processCount);

            // The next block processes it again.
            node.Reset();
            AM_EXPECT(node.Provide() == nullptr);
            AM_EXPECT_EQ(2, node.processCount);
        }
    };

    AM_REGISTER_TEST(mixer_pipeline, silent_node_is_processed_once_per_block);
} // namespace SparkyStudios::Audio::Amplitude::Tests
