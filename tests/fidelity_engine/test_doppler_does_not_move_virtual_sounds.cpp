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

#include "EngineRenderUtils.h"
#include "PureUnitTestCase.h"
#include "TestRegistry.h"
#include "VirtualLayerTestUtils.h"

namespace SparkyStudios::Audio::Amplitude::Tests
{
    using namespace SparkyStudios::Audio::Amplitude::Fidelity;

    // A sound mostly goes out of range because it moves away from the listener: the pitch it had then must not last.
    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, doppler_does_not_move_virtual_sounds)
    {
    public:
        void Run() override
        {
            constexpr std::uint64_t kWalkFrames = 180;
            constexpr AmReal32 kStep = 2.5f; // 150 units per second.

            Channel channel;
            AmReal32 lastRealPitch = 1.0f;
            AmUInt64 culledClock = 0;
            AmUInt64 culledPosition = 0;

            std::vector<TimedAction> actions;
            actions.push_back(
                { kFrame, "play", [&]()
                  {
                      channel = amEngine->Play(amEngine->GetSoundHandle(kAttenuatedSoundName), At(kNear), 1.0f);
                  } });

            for (std::uint64_t i = 0; i < kWalkFrames; ++i)
                actions.push_back(
                    { (5 + i) * kFrame, "walk away", [&, i]()
                      {
                          if (channel.GetState()->IsReal())
                              lastRealPitch = channel.GetState()->GetPitch();

                          amEngine->GetDefaultListener().SetLocation({ 0.0f, -kStep * static_cast<AmReal32>(i + 1), 0.0f });
                      } });

            actions.push_back(
                { (10 + kWalkFrames) * kFrame, "stand still", [&]()
                  {
                      AM_EXPECT(IsVirtual(channel));
                      AM_EXPECT(lastRealPitch < 0.8f);

                      culledClock = amEngine->GetAudioClock();
                      culledPosition = VirtualFrames(channel).front();
                  } });

            actions.push_back(
                { (70 + kWalkFrames) * kFrame, "check, and come back", [&]()
                  {
                      AM_EXPECT(IsVirtual(channel));

                      const AmUInt64 elapsed = amEngine->GetAudioClock() - culledClock;
                      AM_EXPECT(IsNear(VirtualFrames(channel).front(), (culledPosition + elapsed) % kLoopFrames));

                      amEngine->GetDefaultListener().SetLocation(kVector3Zero);
                  } });

            actions.push_back(
                { (80 + kWalkFrames) * kFrame, "check", [&]()
                  {
                      AM_EXPECT(IsPromoted(channel));

                      const AmUInt64 elapsed = amEngine->GetAudioClock() - culledClock;
                      AM_EXPECT(IsNear(VoiceFrames(channel).front(), (culledPosition + elapsed) % kLoopFrames));
                  } });

            const RenderOutcome outcome = Render(kDefaultAssetsPath, SmallBlocks((85 + kWalkFrames) * kFrame), std::move(actions));
            AM_EXPECT(outcome.error.empty());
        }
    };

    AM_REGISTER_TEST(fidelity_engine, doppler_does_not_move_virtual_sounds);
} // namespace SparkyStudios::Audio::Amplitude::Tests
