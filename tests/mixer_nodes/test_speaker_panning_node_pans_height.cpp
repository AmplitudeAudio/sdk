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
#include <Mixer/Nodes/SpeakerPanningNode.h>
#include "NodeTestCase.h"
#include "TestRegistry.h"
#include "TestUtils.h"
#include "SpeakerPanningTestCase.h"

namespace SparkyStudios::Audio::Amplitude::Tests
{
    // The higher a sound on the left is, the more every speaker plays it, at the same loudness.
    AM_TEST_CASE(SpeakerPanningTestCase, mixer_nodes, speaker_panning_node_pans_height)
    {
    public:
        void Run() override
        {
            SetUpListener();
            GetMockLayer().SetSpatialization(eSpatialization_Position);

            const AudioBuffer input = MakeNoise(512, 1);
            for (const eChannelLayout layout : { eChannelLayout_Stereo, eChannelLayout_Surround_7_1 })
            {
                AmReal64 previous = -1.0;
                for (const AmReal32 height : { 0.0f, 10.0f, 100000.0f })
                {
                    AmVector3 location = LocationAt(30.0f);
                    location.y = height;
                    GetMockLayer().SetLocation(location);

                    const AudioBuffer output = Render(input, layout);
                    AmReal64 total = 0.0;
                    for (AmUInt16 c = 0; c < output.GetChannelCount(); ++c)
                        total += MeanSquare(output, c);

                    AM_EXPECT(std::abs(total / MeanSquare(input, 0) - 1.0) < 0.01);

                    const AmReal64 right = MeanSquare(output, 1) / total;
                    AM_EXPECT(right > previous);
                    previous = right;
                }

                // Straight up, they all play the same.
                const AmReal64 speakers = layout == eChannelLayout_Stereo ? 2.0 : 7.0;
                AM_EXPECT(std::abs(previous - 1.0 / speakers) < 0.01);
            }
        }
    };

    AM_REGISTER_TEST(mixer_nodes, speaker_panning_node_pans_height);
} // namespace SparkyStudios::Audio::Amplitude::Tests
