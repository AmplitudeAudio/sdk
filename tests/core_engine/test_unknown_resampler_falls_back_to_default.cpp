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
    AM_TEST_CASE(EngineTestCase, core_engine, unknown_resampler_falls_back_to_default)
    {
    public:
        void Run() override
        {
            AM_EXPECT(amEngine->GetResampler() == "default");

            // Every voice builds a resampler: without the fallback, nothing would be heard.
            const Entity entity = amEngine->AddEntity(1);
            const Channel channel = amEngine->Play("test_sound_01", entity);
            AM_EXPECT(channel.Valid());
            AM_EXPECT(WaitUntil(
                [&]
                {
                    return channel.GetPlaybackPosition() > 0.0;
                }));
        }

        [[nodiscard]] const AmOsChar* GetConfigFile() const override
        {
            return AM_OS_STRING("tests.invalid.unknown_resampler.config.amconfig");
        }
    };

    AM_REGISTER_TEST(core_engine, unknown_resampler_falls_back_to_default);
} // namespace SparkyStudios::Audio::Amplitude::Tests
