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

#include <memory>
#include <vector>

#include <SparkyStudios/Audio/Amplitude/Amplitude.h>

#include <Core/Playback/ChannelInternalState.h>

#include <Fidelity/AssetGenerator.h>
#include <Fidelity/RenderSession.h>
#include <Fidelity/Stimuli.h>

#include "PureUnitTestCase.h"
#include "TestRegistry.h"

namespace SparkyStudios::Audio::Amplitude::Tests
{
    using namespace SparkyStudios::Audio::Amplitude::Fidelity;

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, virtual_channels_do_not_steal_from_louder_ones)
    {
    public:
        void Run() override
        {
            // 50 real channels: the quietest four loops stay virtual, and nothing moves while the mix does not change.
            constexpr int kLoops = 54;
            constexpr int kReal = 50;

            auto channels = std::make_shared<std::vector<Channel>>();
            auto misplaced = std::make_shared<int>(0);

            std::vector<TimedAction> actions{ { 800, "play", [=]()
                                                {
                                                    for (int i = 0; i < kLoops; ++i)
                                                        channels->push_back(amEngine->Play(
                                                            amEngine->GetSoundHandle(kPositionalSineName), AmVector3{ 0.0f, 1.0f, 0.0f },
                                                            1.0f - 0.01f * static_cast<float>(i)));
                                                } } };
            for (std::uint64_t frame = 3; frame < 40; ++frame)
                actions.push_back(
                    { 800 * frame, "check", [=]()
                      {
                          for (int i = 0; i < kLoops; ++i)
                          {
                              const Channel& channel = (*channels)[i];
                              if (!channel.Playing() || channel.GetState()->IsReal() != (i < kReal))
                                  ++*misplaced;
                          }
                      } });

            RenderSettings settings;
            settings.configFile = ConfigName("isolated", 1024, 48000, ".config.amconfig");
            settings.durationSamples = 800 * 41;
            const RenderOutcome outcome = Render(kDefaultAssetsPath, settings, std::move(actions));
            AM_EXPECT(outcome.error.empty());
            AM_EXPECT_EQ(0, *misplaced);
        }
    };

    AM_REGISTER_TEST(fidelity_engine, virtual_channels_do_not_steal_from_louder_ones);
} // namespace SparkyStudios::Audio::Amplitude::Tests
