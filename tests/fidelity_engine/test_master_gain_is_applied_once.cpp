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

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, master_gain_is_applied_once)
    {
    public:
        void Run() override
        {
            const float full = PeakAt(1.0f);
            AM_EXPECT(full > 0.1f);
            AM_EXPECT(std::abs(PeakAt(0.5f) - 0.5f * full) < 1e-3f);
            AM_EXPECT_EQ(0.0f, PeakAt(0.0f));
        }

    private:
        float PeakAt(float gain)
        {
            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, StereoSettings(20480),
                { { 800, "play", [gain]()
                    {
                        amEngine->SetMasterGain(gain);
                        AM_UNUSED(amEngine->Play(amEngine->GetSoundHandle(kPositionalSineName), AmVector3{ 0.0f, 1.0f, 0.0f }));
                    } } });
            AM_EXPECT(outcome.error.empty());
            return PeakBetween(outcome, 10000, 20480);
        }
    };

    AM_REGISTER_TEST(fidelity_engine, master_gain_is_applied_once);
} // namespace SparkyStudios::Audio::Amplitude::Tests
