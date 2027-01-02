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

#include "MiniAudioEngineTestCase.h"
#include "TestRegistry.h"

using namespace SparkyStudios::Audio::Amplitude;

namespace SparkyStudios::Audio::Amplitude::Tests
{
    AM_TEST_CASE(MiniAudioEngineTestCase, core_driver, miniaudio_driver_enumerate_devices_when_initialized)
    {
    public:
        void Run() override
        {
            auto miniaudioDriver = amEngine->GetDriver();
            AM_EXPECT(miniaudioDriver != nullptr);
            if (miniaudioDriver == nullptr)
                return;

            // Skip MiniAudio-specific tests if the engine fell back to null driver
            // (e.g., in CI environments without audio hardware)
            if (std::string(miniaudioDriver->GetName()) != "miniaudio")
            {
                amLogWarning("Skipped: there is no audio device.");
                return;
            }

            std::vector<DeviceDescription> devices;
            bool result = miniaudioDriver->EnumerateDevices(devices);

            AM_EXPECT(result);
            AM_EXPECT_NOT(devices.empty());

            // A device can accept any format, or be too busy to answer, but not all of them.
            bool hasDetails = false;
            for (const auto& device : devices)
            {
                AM_EXPECT(!device.mDeviceName.empty());
                hasDetails |= device.mDeviceOutputSampleRate > 0 && device.mDeviceOutputChannels != PlaybackOutputChannels::Default;
            }
            AM_EXPECT(hasDetails);

            // Asking again starts from a new list.
            const std::size_t count = devices.size();
            AM_EXPECT(miniaudioDriver->EnumerateDevices(devices));
            AM_EXPECT_EQ(devices.size(), count);

            AM_EXPECT(Deinitialize());

            AM_EXPECT_NOT(miniaudioDriver->EnumerateDevices(devices));
        }
    };

    AM_REGISTER_TEST(core_driver, miniaudio_driver_enumerate_devices_when_initialized);
} // namespace SparkyStudios::Audio::Amplitude::Tests
