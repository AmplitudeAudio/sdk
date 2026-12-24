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

#if !defined(AM_NO_MEMORY_STATS)

namespace SparkyStudios::Audio::Amplitude::Tests
{
    // An instance pipeline takes megabytes: a game that adds and removes many instances in one frame must not pay for all
    // of them at once.
    AM_TEST_CASE(EngineTestCase, core_channel_instances, removed_instance_pipelines_are_freed_within_a_frame)
    {
    public:
        void Run() override
        {
            const Channel channel = amEngine->Play(amEngine->GetSoundHandle("test_sound_07"));
            AM_EXPECT(WaitUntil(
                [&]()
                {
                    return channel.Playing();
                }));
            channel.EnableInstancing(eChannelInstanceMode_Separate);

            const AmSize before = amMemory->TotalReservedMemorySize();
            ChannelInstance instance = channel.AddInstance({ 1.0f, 0.0f, 0.0f });
            const AmSize cost = amMemory->TotalReservedMemorySize() - before;

            // No frame from here on: only the audio thread runs.
            for (AmUInt32 i = 0; i < 40; ++i)
            {
                channel.RemoveInstance(instance.GetId());
                instance = channel.AddInstance({ 1.0f, 0.0f, 0.0f });
                Thread::Sleep(5);
            }

            // Several mixes: the audio thread lets go of every removed pipeline.
            Thread::Sleep(300);
            channel.RemoveInstance(instance.GetId());
            AM_UNUSED(channel.AddInstance({ 1.0f, 0.0f, 0.0f }));

            AM_EXPECT(amMemory->TotalReservedMemorySize() < before + 5 * cost);
        }
    };

    AM_REGISTER_TEST(core_channel_instances, removed_instance_pipelines_are_freed_within_a_frame);
} // namespace SparkyStudios::Audio::Amplitude::Tests

#endif // !defined(AM_NO_MEMORY_STATS)
