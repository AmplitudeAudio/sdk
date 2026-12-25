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

#include <Core/Drivers/MiniAudio/Driver.h>

#include "MiniAudioEngineTestCase.h"
#include "TestRegistry.h"

using namespace SparkyStudios::Audio::Amplitude;

namespace SparkyStudios::Audio::Amplitude
{
    void miniaudio_device_notification(const ma_device_notification* pNotification);
}

namespace SparkyStudios::Audio::Amplitude::Tests
{
    AM_TEST_CASE(MiniAudioEngineTestCase, core_driver, miniaudio_driver_restarts_after_an_interruption)
    {
    public:
        void Run() override
        {
            const auto driver = amEngine->GetDriver();
            AM_EXPECT(driver != nullptr);
            if (driver == nullptr || std::string(driver->GetName()) != "miniaudio")
            {
                amLogWarning("Skipped: there is no audio device.");
                return;
            }

            ma_device* device = static_cast<MiniAudioDriver*>(driver.get())->GetDevice();
            AM_EXPECT(WaitForState(device, ma_device_state_started));

            // What the system does when a call comes in, then ends.
            AM_EXPECT_EQ(ma_device_stop(device), MA_SUCCESS);
            Notify(device, ma_device_notification_type_interruption_began);
            AM_EXPECT_EQ(ma_device_get_state(device), ma_device_state_stopped);

            Notify(device, ma_device_notification_type_interruption_ended);
            AM_EXPECT(WaitForState(device, ma_device_state_started));

            // Some interruptions do not stop the device.
            Notify(device, ma_device_notification_type_interruption_ended);
            AM_EXPECT_EQ(ma_device_get_state(device), ma_device_state_started);
        }

    private:
        static void Notify(ma_device* device, ma_device_notification_type type)
        {
            ma_device_notification notification = {};
            notification.pDevice = device;
            notification.type = type;
            miniaudio_device_notification(&notification);
        }

        static bool WaitForState(ma_device* device, ma_device_state state)
        {
            for (int i = 0; i < 2000 && ma_device_get_state(device) != state; ++i)
                Thread::Sleep(1);

            return ma_device_get_state(device) == state;
        }
    };

    AM_REGISTER_TEST(core_driver, miniaudio_driver_restarts_after_an_interruption);
} // namespace SparkyStudios::Audio::Amplitude::Tests
