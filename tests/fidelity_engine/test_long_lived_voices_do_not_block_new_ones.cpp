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

#include <Fidelity/AssetGenerator.h>
#include <Fidelity/RenderSession.h>
#include <Fidelity/Stimuli.h>

#include "PureUnitTestCase.h"
#include "TestRegistry.h"

namespace SparkyStudios::Audio::Amplitude::Tests
{
    using namespace SparkyStudios::Audio::Amplitude::Fidelity;

    // The mixer hands out 4096 layers in turn: a loop that is still playing when the turn comes back to it is stepped over.
    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, long_lived_voices_do_not_block_new_ones)
    {
    public:
        void Run() override
        {
            constexpr int kPerFrame = 8;
            constexpr std::uint64_t kFrames = 530;

            auto live = std::make_shared<std::vector<Channel>>();
            auto started = std::make_shared<int>(0);
            auto refused = std::make_shared<int>(0);

            std::vector<TimedAction> actions{ { 800, "loops", []()
                                                {
                                                    for (int i = 0; i < 8; ++i)
                                                        AM_UNUSED(amEngine->Play(
                                                            amEngine->GetSoundHandle(kPositionalSineName), AmVector3{ 0.0f, 1.0f, 0.0f }));
                                                } } };
            for (std::uint64_t frame = 2; frame <= kFrames; ++frame)
                actions.push_back(
                    { 800 * frame, "one-shots", [=]()
                      {
                          for (const Channel& channel : *live)
                          {
                              if (!channel.Playing())
                                  ++*refused;
                              channel.Stop(0.0);
                          }

                          live->clear();
                          for (int i = 0; i < kPerFrame; ++i, ++*started)
                              live->push_back(amEngine->Play(amEngine->GetSoundHandle(SoundName(*FindStimulus("sine_997_48000"), false))));
                      } });

            RenderSettings settings;
            settings.configFile = ConfigName("isolated", 1024, 48000, ".config.amconfig");
            settings.durationSamples = 800 * (kFrames + 1);
            const RenderOutcome outcome = Render(kDefaultAssetsPath, settings, std::move(actions));
            AM_EXPECT(outcome.error.empty());
            AM_EXPECT(*started > 4096);
            AM_EXPECT_EQ(0, *refused);
        }
    };

    AM_REGISTER_TEST(fidelity_engine, long_lived_voices_do_not_block_new_ones);
} // namespace SparkyStudios::Audio::Amplitude::Tests
