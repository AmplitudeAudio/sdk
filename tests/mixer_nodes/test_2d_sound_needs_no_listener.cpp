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

#include <algorithm>

#include <SparkyStudios/Audio/Amplitude/Amplitude.h>

#include <Mixer/Nodes/AttenuationNode.h>
#include <Mixer/Nodes/OcclusionNode.h>

#include "NodeTestCase.h"
#include "TestRegistry.h"

using namespace SparkyStudios::Audio::Amplitude;

namespace SparkyStudios::Audio::Amplitude::Tests
{
    AM_TEST_CASE(NodeTestCase, mixer_nodes, 2d_sound_needs_no_listener)
    {
    public:
        void Run() override
        {
            constexpr AmUInt64 kFrames = 256;
            MockAttenuation attenuation(100.0);
            GetMockLayer().SetAttenuation(&attenuation);

            AudioBuffer input(kFrames, 1);
            std::ranges::fill(input[0], 0.5f);

            auto attenuationNode = CreateAndConfigureNode<AttenuationNode>(kFrames, 1);
            auto occlusionNode = CreateAndConfigureNode<OcclusionNode>(kFrames, 1);

            GetMockLayer().SetSpatialization(eSpatialization_Position);
            AM_EXPECT(AsProcessor(attenuationNode)->Process(&input) == nullptr);
            AM_EXPECT(AsProcessor(occlusionNode)->Process(&input) == nullptr);

            GetMockLayer().SetSpatialization(eSpatialization_None);
            for (int block = 0; block < 8; ++block)
            {
                const AudioBuffer* attenuated = AsProcessor(attenuationNode)->Process(&input);
                AM_EXPECT_NOT(attenuated == nullptr);
                if (attenuated != nullptr && block == 7)
                    AM_EXPECT_EQ(0.5f, attenuated->GetChannel(0)[kFrames - 1]);
            }

            const AudioBuffer* occluded = AsProcessor(occlusionNode)->Process(&input);
            AM_EXPECT_NOT(occluded == nullptr);
            if (occluded != nullptr)
                AM_EXPECT_EQ(0.5f, occluded->GetChannel(0)[kFrames - 1]);
        }
    };

    AM_REGISTER_TEST(mixer_nodes, 2d_sound_needs_no_listener);
} // namespace SparkyStudios::Audio::Amplitude::Tests
