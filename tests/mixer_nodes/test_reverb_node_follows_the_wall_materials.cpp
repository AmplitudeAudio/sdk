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

#include <Core/RoomInternalState.h>
#include <Mixer/Nodes/ReverbNode.h>

#include "NodeTestCase.h"
#include "TestRegistry.h"

using namespace SparkyStudios::Audio::Amplitude;

namespace SparkyStudios::Audio::Amplitude::Tests
{
    AM_TEST_CASE(NodeTestCase, mixer_nodes, reverb_node_follows_the_wall_materials)
    {
    public:
        void Run() override
        {
            // Dattorro takes its color from the size of the room only.
            for (const char* algorithm : { "Freeverb", "RoomReverb" })
            {
                const AmReal32 marble = RenderHighFrequencyTail(algorithm, eRoomWallMaterialType_Marble);
                const AmReal32 drapes = RenderHighFrequencyTail(algorithm, eRoomWallMaterialType_HeavyDrapes);

                AM_EXPECT(drapes > 0.0f);
                AM_EXPECT(marble > 1.5f * drapes);
            }
        }

    private:
        /// The energy the treble of a click still has a little later.
        AmReal32 RenderHighFrequencyTail(const char* algorithm, eRoomWallMaterialType material)
        {
            constexpr AmUInt64 kFrames = 512;

            RoomInternalState state;
            state.SetId(10);
            state.SetDimensions({ 12.0f, 6.0f, 8.0f });
            for (AmUInt32 wall = 0; wall < kAmRoomSurfaceCount; ++wall)
                state.SetWallMaterial(static_cast<eRoomWall>(wall), RoomWallMaterial(material));

            fplutil::intrusive_list rooms(&RoomInternalState::node);
            rooms.push_back(state);
            state.Update(0.0);

            GetMockLayer().SetRoom(Room(&state));
            GetMockLayer().SetRoomGain(1.0f);

            const auto node = amshared(ReverbNode, algorithm);
            const auto instance = node->CreateInstance();
            instance->Initialize(1, GetLayer(), nullptr, 0);
            instance->Configure(kFrames, 2);
            instance->Reset();

            AudioBuffer input(kFrames, 1);
            input[0][0] = 1.0f;

            AmReal32 energy = 0.0f;
            AmReal32 previous = 0.0f;
            for (int block = 0; block < 40; ++block)
            {
                const AudioBuffer* output = AsProcessor(instance)->Process(&input);
                input.Clear();

                for (AmUInt64 i = 0; i < kFrames; ++i)
                {
                    const AmReal32 sample = (*output)[0][i];
                    if (block >= 10)
                        energy += (sample - previous) * (sample - previous);

                    previous = sample;
                }
            }

            GetMockLayer().SetRoom(Room());
            return energy;
        }
    };

    AM_REGISTER_TEST(mixer_nodes, reverb_node_follows_the_wall_materials);
} // namespace SparkyStudios::Audio::Amplitude::Tests
