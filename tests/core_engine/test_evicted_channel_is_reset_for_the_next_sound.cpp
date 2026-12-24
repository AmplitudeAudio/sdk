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

#include <vector>

#include <Core/Engine.h>
#include <Core/EngineInternalState.h>
#include <Core/Playback/ChannelInternalState.h>

#include "EngineTestCase.h"
#include "TestRegistry.h"

using namespace SparkyStudios::Audio::Amplitude;

namespace SparkyStudios::Audio::Amplitude::Tests
{
    AM_TEST_CASE(EngineTestCase, core_engine, evicted_channel_is_reset_for_the_next_sound)
    {
    public:
        void Run() override
        {
            const auto state = static_cast<EngineImpl*>(amEngine)->GetState();
            int stops = 0;

            const Entity entity = amEngine->AddEntity(100);
            Channel evicted = amEngine->Play(amEngine->GetCollectionHandle("throw_collection_1"), entity, 0.1f);
            evicted.On(
                eChannelEvent_Stop,
                [&stops](ChannelEventInfo)
                {
                    ++stops;
                });

            AM_EXPECT(WaitUntil(
                [&]()
                {
                    return evicted.Playing();
                }));

            // Every other channel is taken.
            std::vector<ChannelInternalState*> realChannels, virtualChannels;
            Take(state->real_channel_free_list, realChannels);
            Take(state->virtual_channel_free_list, virtualChannels);

            ChannelInternalState* channelState = evicted.GetState();
            evicted.Stop(0.0, amEngine->GetAudioClock() + amEngine->GetAudioClockRate() / 4);

            Channel next = amEngine->Play(amEngine->GetSoundHandle("test_sound_06"), AmVector3{ 1.0f, 2.0f, 3.0f }, 1.0f);
            AM_EXPECT(next.Valid());
            AM_EXPECT(next.GetState() == channelState);

            // Nothing of the evicted sound is left.
            AM_EXPECT(channelState->GetChannelStateId() == next.GetId());
            AM_EXPECT(next.GetId() != evicted.GetId());
            AM_EXPECT_NOT(evicted.Playing());
            AM_EXPECT(channelState->GetCollection() == nullptr);
            AM_EXPECT_NOT(channelState->GetEntity().Valid());
            AM_EXPECT_EQ(next.GetGain(), 1.0f);
            AM_EXPECT_EQ(next.GetLocation(), (AmVector3{ 1.0f, 2.0f, 3.0f }));

            // Its handle does not control the next sound.
            evicted.Stop(0.0);

            AM_EXPECT(WaitUntil(
                [&]()
                {
                    return next.Playing();
                }));

            // Neither do the stop it had scheduled, its last voice events, and its listener.
            const AmUInt64 later = amEngine->GetAudioClock() + amEngine->GetAudioClockRate() / 2;
            AM_EXPECT(WaitUntil(
                [&]()
                {
                    return amEngine->GetAudioClock() > later;
                }));

            AM_EXPECT(next.Playing());
            AM_EXPECT_EQ(stops, 1);

            next.Stop(0.0);
            AdvanceFrames(5);
            AM_EXPECT_EQ(stops, 1);

            for (ChannelInternalState* channel : realChannels)
                state->real_channel_free_list.push_back(*channel);
            for (ChannelInternalState* channel : virtualChannels)
                state->virtual_channel_free_list.push_back(*channel);
        }

    private:
        static void Take(FreeList& list, std::vector<ChannelInternalState*>& channels)
        {
            while (!list.empty())
            {
                channels.push_back(&list.front());
                list.pop_front();
            }
        }
    };

    AM_REGISTER_TEST(core_engine, evicted_channel_is_reset_for_the_next_sound);
} // namespace SparkyStudios::Audio::Amplitude::Tests
