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

#include <stdexcept>

#include <SparkyStudios/Audio/Amplitude/Amplitude.h>

#include "LightEngineTestCase.h"
#include "StaticTestPlugin.h"
#include "TestRegistry.h"

using namespace SparkyStudios::Audio::Amplitude;

namespace SparkyStudios::Audio::Amplitude::Tests
{
    namespace
    {
        bool RegisterOk(const PluginHost*)
        {
            return true;
        }

        bool UnregisterOk(const PluginHost*)
        {
            return true;
        }

        const PluginDescriptor kNoInterfaceDescriptor = {
            .abiVersion = AM_PLUGIN_ABI_VERSION,
            .structSize = sizeof(PluginDescriptor),
            .name = "No Interface Plugin",
            .version = "1.0.0",
            .Register = RegisterOk,
            .Unregister = UnregisterOk,
            .GetInterface = nullptr,
        };

        const void* ThrowingGetInterface(const char*, AmUInt32, AmSize)
        {
            throw std::runtime_error("GetInterface failed");
        }

        const PluginDescriptor kThrowingDescriptor = {
            .abiVersion = AM_PLUGIN_ABI_VERSION,
            .structSize = sizeof(PluginDescriptor),
            .name = "Throwing Interface Plugin",
            .version = "1.0.0",
            .Register = RegisterOk,
            .Unregister = UnregisterOk,
            .GetInterface = ThrowingGetInterface,
        };

        // Registers the static test plugin, which exposes StaticTestPlugin::kInterfaceName.
        bool RegisterStaticTestPlugin()
        {
            StaticTestPlugin::Reset();
            return Engine::RegisterStaticPlugins();
        }

        const void* Lookup(const AmString& plugin, const AmString& name, AmUInt32 version, AmSize size)
        {
            return Engine::GetPluginInterface(plugin, name, version, size);
        }
    } // namespace

    AM_TEST_CASE(LightEngineTestCase, core_plugin, plugin_interface_is_found)
    {
    public:
        void Run() override
        {
            AM_EXPECT(RegisterStaticTestPlugin());
            AM_EXPECT(
                Lookup(StaticTestPlugin::kName, StaticTestPlugin::kInterfaceName, 1, sizeof(int)) == &StaticTestPlugin::gInterface);
        }
    };

    AM_TEST_CASE(LightEngineTestCase, core_plugin, plugin_interface_unknown_plugin_or_name_is_null)
    {
    public:
        void Run() override
        {
            AM_EXPECT(RegisterStaticTestPlugin());
            AM_EXPECT(Lookup("No Such Plugin", StaticTestPlugin::kInterfaceName, 1, sizeof(int)) == nullptr);
            AM_EXPECT(Lookup(StaticTestPlugin::kName, "Other", 1, sizeof(int)) == nullptr);
        }
    };

    AM_TEST_CASE(LightEngineTestCase, core_plugin, plugin_interface_refused_version_is_null)
    {
    public:
        void Run() override
        {
            AM_EXPECT(RegisterStaticTestPlugin());
            AM_EXPECT(Lookup(StaticTestPlugin::kName, StaticTestPlugin::kInterfaceName, 2, sizeof(int)) == nullptr);
        }
    };

    AM_TEST_CASE(LightEngineTestCase, core_plugin, plugin_interface_rejects_empty_arguments)
    {
    public:
        void Run() override
        {
            AM_EXPECT(RegisterStaticTestPlugin());
            AM_EXPECT(Lookup("", StaticTestPlugin::kInterfaceName, 1, sizeof(int)) == nullptr);
            AM_EXPECT(Lookup(StaticTestPlugin::kName, "", 1, sizeof(int)) == nullptr);
            AM_EXPECT(Lookup(StaticTestPlugin::kName, StaticTestPlugin::kInterfaceName, 0, sizeof(int)) == nullptr);
            AM_EXPECT(Lookup(StaticTestPlugin::kName, StaticTestPlugin::kInterfaceName, 1, 0) == nullptr);
        }
    };

    AM_TEST_CASE(LightEngineTestCase, core_plugin, plugin_without_get_interface_is_null)
    {
    public:
        void Run() override
        {
            AM_EXPECT(Engine::RegisterPlugin(&kNoInterfaceDescriptor));
            AM_EXPECT(Lookup(kNoInterfaceDescriptor.name, StaticTestPlugin::kInterfaceName, 1, sizeof(int)) == nullptr);
        }
    };

    AM_TEST_CASE(LightEngineTestCase, core_plugin, plugin_interface_that_throws_is_null)
    {
    public:
        void Run() override
        {
            AM_EXPECT(Engine::RegisterPlugin(&kThrowingDescriptor));
            AM_EXPECT(Lookup(kThrowingDescriptor.name, "Anything", 1, sizeof(int)) == nullptr);
        }
    };

    AM_TEST_CASE(LightEngineTestCase, core_plugin, plugin_interface_is_gone_after_unregister)
    {
    public:
        void Run() override
        {
            AM_EXPECT(RegisterStaticTestPlugin());
            AM_EXPECT(Lookup(StaticTestPlugin::kName, StaticTestPlugin::kInterfaceName, 1, sizeof(int)) != nullptr);

            amEngine->DestroyInstance();

            AM_EXPECT(!Engine::IsPluginRegistered(StaticTestPlugin::kName));
            AM_EXPECT(Lookup(StaticTestPlugin::kName, StaticTestPlugin::kInterfaceName, 1, sizeof(int)) == nullptr);
        }
    };

    AM_REGISTER_TEST(core_plugin, plugin_interface_is_found);
    AM_REGISTER_TEST(core_plugin, plugin_interface_unknown_plugin_or_name_is_null);
    AM_REGISTER_TEST(core_plugin, plugin_interface_refused_version_is_null);
    AM_REGISTER_TEST(core_plugin, plugin_interface_rejects_empty_arguments);
    AM_REGISTER_TEST(core_plugin, plugin_without_get_interface_is_null);
    AM_REGISTER_TEST(core_plugin, plugin_interface_that_throws_is_null);
    AM_REGISTER_TEST(core_plugin, plugin_interface_is_gone_after_unregister);
} // namespace SparkyStudios::Audio::Amplitude::Tests
