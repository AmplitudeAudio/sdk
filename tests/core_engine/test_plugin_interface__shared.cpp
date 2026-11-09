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

#include "ComponentTestCase.h"
#include "TestRegistry.h"

using namespace SparkyStudios::Audio::Amplitude;

namespace SparkyStudios::Audio::Amplitude::Tests
{
    AM_TEST_CASE(ComponentTestCase, core_engine, plugin_interface_from_a_shared_plugin)
    {
    public:
        void Run() override
        {
            AM_EXPECT(Engine::LoadPlugin(AM_OS_STRING("test_plugin")) != nullptr);

            const auto* value = static_cast<const int*>(Engine::GetPluginInterface("Test Plugin", "TestInterface", 1, sizeof(int)));
            AM_EXPECT(value != nullptr);
            AM_EXPECT(value != nullptr && *value == 42);

            AM_EXPECT(Engine::GetPluginInterface("Test Plugin", "TestInterface", 2, sizeof(int)) == nullptr);
        }
    };

    AM_REGISTER_TEST(core_engine, plugin_interface_from_a_shared_plugin);
} // namespace SparkyStudios::Audio::Amplitude::Tests
