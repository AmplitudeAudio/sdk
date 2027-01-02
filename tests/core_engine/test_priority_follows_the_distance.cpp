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
#include <Sound/Sound.h>
#include "EngineTestCase.h"
#include "TestRegistry.h"

namespace SparkyStudios::Audio::Amplitude::Tests
{
    AM_TEST_CASE(EngineTestCase, core_engine, priority_follows_the_distance)
    {
    public:
        void Run() override
        {
            const SoundHandle sound = amEngine->GetSoundHandle("throw_01");
            AM_EXPECT(sound->GetAttenuation() != nullptr);

            const auto priorityAt = [&](AmReal32 distance)
            {
                return amEngine->Play(sound, AmVector3{ distance, 0.0f, 0.0f }).GetState()->Priority().audibility;
            };

            const AmReal32 closeBy = priorityAt(1.0f);
            const AmReal32 farAway = priorityAt(25.0f);
            AM_EXPECT(closeBy > farAway);
            AM_EXPECT(farAway > 0.0f);
            AM_EXPECT_EQ(0.0f, priorityAt(5000.0f));

            // It follows the sound while it plays.
            const Channel channel = amEngine->Play(sound, AmVector3{ 1.0f, 0.0f, 0.0f });
            channel.SetLocation({ 25.0f, 0.0f, 0.0f });
            AdvanceFrames(1);
            AM_EXPECT(std::abs(channel.GetState()->Priority().audibility - farAway) < 0.01f * farAway);

            // But not its smallest moves, once it started.
            ChannelInternalState state;
            state.SetSound(static_cast<SoundImpl*>(sound));
            state.SetGain(1.0f);
            const AmReal32 full = state.Priority().audibility;
            state.UpdatePriority(0.95f);
            AM_EXPECT(state.Priority().audibility < full);
            state.UpdatePriority(0.5f);
            const AmReal32 middle = state.Priority().audibility;
            state.UpdatePriority(0.52f);
            AM_EXPECT_EQ(middle, state.Priority().audibility);
            state.UpdatePriority(0.6f);
            AM_EXPECT(state.Priority().audibility > middle);
            state.UpdatePriority(0.0f);
            AM_EXPECT_EQ(0.0f, state.Priority().audibility);
            state.UpdatePriority(0.5f);
            AM_EXPECT_EQ(middle, state.Priority().audibility);
        }
    };

    AM_REGISTER_TEST(core_engine, priority_follows_the_distance);
} // namespace SparkyStudios::Audio::Amplitude::Tests
