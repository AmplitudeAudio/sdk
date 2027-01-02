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

#include <string>
#include <vector>

#include <Core/Engine.h>
#include <Core/EngineInternalState.h>
#include <Core/Playback/ChannelInternalState.h>

#include "EngineTestCase.h"
#include "TestRegistry.h"

using namespace SparkyStudios::Audio::Amplitude;

namespace SparkyStudios::Audio::Amplitude::Tests
{
    /// Plays a sound from an event callback while no channel is free: the new sound takes the channel that fires the event.
    class PlayFromCallbackTestCase : public EngineTestCase
    {
    protected:
        void PlayFrom(eChannelEvent event, const char* soundName)
        {
            const auto state = static_cast<EngineImpl*>(amEngine)->GetState();

            Channel first = amEngine->Play(amEngine->GetSoundHandle(soundName), kVector3Zero, 0.1f);
            Channel next(nullptr);
            int nextStops = 0;
            int calls = 0;

            // Long enough to be allocated: a sanitizer sees it when the callback is destroyed while it runs.
            const std::string captured(100, 'x');

            first.On(
                event,
                [&, captured](ChannelEventInfo)
                {
                    if (next.Valid())
                        return;

                    next = amEngine->Play(amEngine->GetSoundHandle("test_sound_06"), kVector3Zero, 1.0f);
                    next.On(
                        eChannelEvent_Stop,
                        [&nextStops](ChannelEventInfo)
                        {
                            ++nextStops;
                        });

                    AM_EXPECT_EQ(captured, std::string(100, 'x'));
                });

            // The callbacks that follow are not given the channel of the new sound.
            first.On(
                event,
                [this, &calls](ChannelEventInfo info)
                {
                    ++calls;
                    AM_EXPECT(info.m_source == nullptr);
                });

            int firstStops = 0;
            first.On(
                eChannelEvent_Stop,
                [&firstStops](ChannelEventInfo)
                {
                    ++firstStops;
                });

            std::vector<ChannelInternalState*> realChannels, virtualChannels;
            Take(state->real_channel_free_list, realChannels);
            Take(state->virtual_channel_free_list, virtualChannels);

            if (event == eChannelEvent_Stop)
            {
                AM_EXPECT(WaitUntil(
                    [&]()
                    {
                        return first.Playing();
                    }));
                first.Stop(0.0);
            }

            // With the callback queue full, the Pause and the Stop wait on the channel. The Pause callback takes it, and the
            // Stop is still owed to the first sound.
            if (event == eChannelEvent_Pause)
            {
                AM_EXPECT(WaitUntil(
                    [&]()
                    {
                        return first.Playing();
                    }));

                while (amEngine->OnNextFrame([](AmTime) {}))
                    ;

                first.Pause(0.0);
                first.Stop(0.0);
                AM_EXPECT(first.GetState()->HasDeferredEvents());
            }

            AM_EXPECT(WaitUntil(
                [&]()
                {
                    return next.Playing();
                }));
            AM_EXPECT(next.GetState() == first.GetState());
            AM_EXPECT(next.GetId() != first.GetId());

            AdvanceFrames(20);
            AM_EXPECT(next.Playing());
            AM_EXPECT_EQ(calls, 1);
            AM_EXPECT_EQ(firstStops, 1);
            AM_EXPECT_EQ(nextStops, 0);

            next.Stop(0.0);
            AdvanceFrames(5);
            AM_EXPECT_EQ(firstStops, 1);
            AM_EXPECT_EQ(nextStops, 1);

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

    AM_TEST_CASE(PlayFromCallbackTestCase, core_engine, end_callback_can_take_its_own_channel)
    {
    public:
        void Run() override
        {
            PlayFrom(eChannelEvent_End, "test_sound_01");
        }
    };

    AM_REGISTER_TEST(core_engine, end_callback_can_take_its_own_channel);

    AM_TEST_CASE(PlayFromCallbackTestCase, core_engine, stop_callback_can_take_its_own_channel)
    {
    public:
        void Run() override
        {
            PlayFrom(eChannelEvent_Stop, "test_sound_07");
        }
    };

    AM_REGISTER_TEST(core_engine, stop_callback_can_take_its_own_channel);

    AM_TEST_CASE(PlayFromCallbackTestCase, core_engine, loop_callback_can_take_its_own_channel)
    {
    public:
        void Run() override
        {
            PlayFrom(eChannelEvent_Loop, "test_sound_07");
        }
    };

    AM_REGISTER_TEST(core_engine, loop_callback_can_take_its_own_channel);

    AM_TEST_CASE(PlayFromCallbackTestCase, core_engine, deferred_event_callback_can_take_its_own_channel)
    {
    public:
        void Run() override
        {
            PlayFrom(eChannelEvent_Pause, "test_sound_07");
        }
    };

    AM_REGISTER_TEST(core_engine, deferred_event_callback_can_take_its_own_channel);
} // namespace SparkyStudios::Audio::Amplitude::Tests
