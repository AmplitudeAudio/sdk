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

#include "EngineRenderUtils.h"
#include "PureUnitTestCase.h"
#include "TestRegistry.h"

namespace SparkyStudios::Audio::Amplitude::Tests
{
    using namespace SparkyStudios::Audio::Amplitude::Fidelity;

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, collection_entry_gain_and_pitch_are_applied)
    {
    public:
        void Run() override
        {
            const RenderOutcome reference = RenderPlay(
                []()
                {
                    AM_UNUSED(amEngine->Play(amEngine->GetCollectionHandle(kPlayAllCollectionName)));
                });

            Check(reference, []()
                {
                    AM_UNUSED(amEngine->Play(amEngine->GetCollectionHandle(kCollectionEntryName)));
                });

            // The same when a switch container plays the collection.
            Check(reference, []()
                {
                    amEngine->GetSwitchHandle(kSwitchName)->SetState(AmString(kFirstSwitchStateName));
                    AM_UNUSED(amEngine->Play(amEngine->GetSwitchContainerHandle(kCollectionSwitchContainerName)));
                });
        }

    private:
        void Check(const RenderOutcome& reference, const std::function<void()>& play)
        {
            const RenderOutcome entry = RenderPlay(play);
            const std::size_t start = FirstSample(entry);
            AM_EXPECT(start > 0);

            // The entry has its gain and its pitch from its first sample on, not from the next frame.
            const std::size_t referenceStart = FirstSample(reference);
            const float ratio = PeakBetween(entry, start, start + 4000) / PeakBetween(reference, referenceStart, referenceStart + 4000);
            AM_EXPECT(std::abs(ratio - static_cast<float>(kCollectionEntryGain)) < 0.01f);

            const auto crossings = static_cast<double>(ZeroCrossings(entry, start, start + 960));
            const auto referenceCrossings = static_cast<double>(ZeroCrossings(reference, referenceStart, referenceStart + 960));
            AM_EXPECT(std::abs(crossings - kCollectionEntryPitch * referenceCrossings) <= 2.0);
        }

        RenderOutcome RenderPlay(const std::function<void()>& play)
        {
            RenderOutcome outcome = Render(kDefaultAssetsPath, StereoSettings(12288), { { 800, "play", play } });
            AM_EXPECT(outcome.error.empty());
            return outcome;
        }

        /// Index of the first sample which is not silent, or 0.
        static std::size_t FirstSample(const RenderOutcome& outcome)
        {
            if (outcome.capture.channels.empty())
                return 0;

            const auto& samples = outcome.capture.channels[0];
            for (std::size_t i = 0; i < samples.size(); ++i)
                if (samples[i] != 0.0f)
                    return i;

            return 0;
        }
    };

    AM_REGISTER_TEST(fidelity_engine, collection_entry_gain_and_pitch_are_applied);
} // namespace SparkyStudios::Audio::Amplitude::Tests
