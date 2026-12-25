// Copyright (c) 2021-present Sparky Studios. All rights reserved.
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

#pragma once

#ifndef _AM_IMPLEMENTATION_CORE_DRIVERS_MINIAUDIO_DRIVER_H
#define _AM_IMPLEMENTATION_CORE_DRIVERS_MINIAUDIO_DRIVER_H

#include <SparkyStudios/Audio/Amplitude/Amplitude.h>

#include <Utils/miniaudio/miniaudio_utils.h>

namespace SparkyStudios::Audio::Amplitude
{
    class Amplimix;

    class MiniAudioDriver final : public Driver
    {
    public:
        MiniAudioDriver();

        ~MiniAudioDriver() override;

        bool Open(const DeviceDescription& device) override;

        bool Close() override;

        bool EnumerateDevices(std::vector<DeviceDescription>& devices) override;

        /**
         * @brief Gets the cached mixer instance used by the audio callback.
         *
         * @return The mixer, or nullptr before Open() completes.
         */
        [[nodiscard]] AM_INLINE Amplimix* GetMixer() const
        {
            return _mixer;
        }

        /**
         * @brief Gets the device, which is only valid while the driver is open.
         */
        [[nodiscard]] AM_INLINE ma_device* GetDevice()
        {
            return &_device;
        }

    protected:
        friend void miniaudio_device_notification(const ma_device_notification* pNotification);

    private:
        /**
         * @brief Starts the device again after an interruption, unless the driver is closing.
         */
        void RestartAfterInterruption();

        bool _initialized;

        // The system tells about the end of an interruption from any thread, even while the driver releases the device.
        std::mutex _restartMutex;
        bool _canRestart;

        Amplimix* _mixer;
        ma_device _device;

        ma_log_callback _logCallback;
        ma_log _log;

        ma_context _context;
    };
} // namespace SparkyStudios::Audio::Amplitude

#endif // _AM_IMPLEMENTATION_CORE_DRIVERS_MINIAUDIO_DRIVER_H
