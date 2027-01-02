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

    AM_TEST_CASE(PureUnitTestCase, fidelity_engine, rtpc_starts_at_its_default)
    {
    public:
        void Run() override
        {
            // The range is 0.25 to 4, the default 1.
            auto value = std::make_shared<AmReal64>(0.0);
            const RenderOutcome outcome = Render(
                kDefaultAssetsPath, StereoSettings(2048),
                { { 800, "read", [=]()
                    {
                        *value = amEngine->GetRtpcHandle(kGlideRtpcName)->GetValue();
                    } } });
            AM_EXPECT(outcome.error.empty());
            AM_EXPECT_EQ(1.0, *value);
        }
    };

    AM_REGISTER_TEST(fidelity_engine, rtpc_starts_at_its_default);
} // namespace SparkyStudios::Audio::Amplitude::Tests
