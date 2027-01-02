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

namespace SparkyStudios::Audio::Amplitude::Tests
{
    AM_TEST_CASE(EngineTestCase, core_engine, refused_play_returns_a_safe_channel)
    {
    public:
        void Run() override
        {
            const Channel channel = amEngine->Play("no such sound");
            AM_EXPECT_NOT(channel.Valid());

            channel.Stop(0.0);
            channel.Stop(10.0);
            channel.Pause(0.0);
            channel.Resume(0.0);
            channel.SetGain(0.5f);
            channel.SetLocation({ 1.0f, 0.0f, 0.0f });
            channel.On(eChannelEvent_Stop, [](ChannelEventInfo) {}, nullptr);

            AM_EXPECT_NOT(channel.Playing());
            AM_EXPECT_NOT(channel.SetPlaybackPosition(0.0));
            AM_EXPECT(channel.GetPlaybackState() == eChannelPlaybackState_Stopped);
            AM_EXPECT_NOT(channel.GetEntity().Valid());
            AM_EXPECT_NOT(channel.GetListener().Valid());
            AM_EXPECT_NOT(channel.GetRoom().Valid());
            AM_EXPECT_EQ(0ULL, channel.GetInstanceCount());
        }
    };

    AM_REGISTER_TEST(core_engine, refused_play_returns_a_safe_channel);
} // namespace SparkyStudios::Audio::Amplitude::Tests
