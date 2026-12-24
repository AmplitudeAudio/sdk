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

#include <algorithm>
#include <mutex>
#include <vector>

#include <SparkyStudios/Audio/Amplitude/Amplitude.h>

#include "MiniAudioEngineTestCase.h"
#include "TestRegistry.h"

using namespace SparkyStudios::Audio::Amplitude;

namespace SparkyStudios::Audio::Amplitude::Tests
{
    struct ReceivedNotification
    {
        eDeviceNotification notification;
        AmString deviceName;
        Driver* driver;
    };

    // The device notifies from a thread of its own.
    static std::mutex sNotificationsMutex;
    static std::vector<ReceivedNotification> sNotifications;

    static std::vector<ReceivedNotification> GetNotifications()
    {
        const std::lock_guard lock(sNotificationsMutex);
        return sNotifications;
    }

    static void TestMiniAudioDeviceNotificationCallback(eDeviceNotification notification, const DeviceDescription& device, Driver* driver)
    {
        const std::lock_guard lock(sNotificationsMutex);
        sNotifications.push_back({ notification, device.mDeviceName, driver });
    }

    AM_TEST_CASE(MiniAudioEngineTestCase, core_driver, miniaudio_driver_device_notifications)
    {
    public:
        void SetUp() override
        {
            {
                const std::lock_guard lock(sNotificationsMutex);
                sNotifications.clear();
            }

            RegisterDeviceNotificationCallback(TestMiniAudioDeviceNotificationCallback);

            MiniAudioEngineTestCase::SetUp();
        }

        void TearDown() override
        {
            MiniAudioEngineTestCase::TearDown();

            UnregisterDeviceNotificationCallback();
        }

        void Run() override
        {
            auto driver = amEngine->GetDriver();
            AM_EXPECT(driver != nullptr);
            if (driver == nullptr)
                return;

            // Skip MiniAudio-specific tests if the engine fell back to null driver
            // (e.g., in CI environments without audio hardware)
            if (std::string(driver->GetName()) != "miniaudio")
            {
                amLogWarning("Skipped: there is no audio device.");
                return;
            }

            const auto hasStarted = []
            {
                const auto received = GetNotifications();
                return std::any_of(
                    received.begin(), received.end(),
                    [](const auto& item)
                    {
                        return item.notification == eDeviceNotification_Started;
                    });
            };

            // The Started notification can come a little after the device started, and the system can reroute it before.
            for (AmUInt32 i = 0; i < 1000 && !hasStarted(); ++i)
                Thread::Sleep(1);

            AM_EXPECT(hasStarted());

            const auto opening = GetNotifications();
            AM_EXPECT_NOT(opening.empty());
            if (opening.empty())
                return;

            AM_EXPECT(opening.front().notification == eDeviceNotification_Opened);
            for (const auto& received : opening)
            {
                AM_EXPECT(received.driver == driver.get());
                AM_EXPECT(!received.deviceName.empty());
            }

            AM_EXPECT(Deinitialize());

            AM_EXPECT(GetNotifications().back().notification == eDeviceNotification_Stopped);
        }
    };

    AM_REGISTER_TEST(core_driver, miniaudio_driver_device_notifications);
} // namespace SparkyStudios::Audio::Amplitude::Tests
