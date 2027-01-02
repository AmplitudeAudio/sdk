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
    // The mixer writes the device buffer in its own idea of the format and channels: a driver that opened the device with
    // others would let it write past the end.
    AM_TEST_CASE(MiniAudioEngineTestCase, core_driver, miniaudio_driver_opens_the_requested_format)
    {
    public:
        void Run() override
        {
            AM_EXPECT(Deinitialize());

            amEngine->StartOpenFileSystem();
            while (!amEngine->TryFinalizeOpenFileSystem())
                Thread::Sleep(1);

            const bool native = Check(AM_OS_STRING("tests.default_format.config.amconfig"), PlaybackOutputFormat::Default);
            const bool int16 = Check(AM_OS_STRING("tests.int16.config.amconfig"), PlaybackOutputFormat::Int16);

            // Without an audio device neither opens. With one, both do.
            AM_EXPECT_EQ(native, int16);
            if (!native)
                amLogWarning("No audio device: the output formats of the miniaudio driver are not tested.");
        }

    private:
        /// Returns false if the engine moved on to the null driver.
        bool Check(const AmOsString& config, PlaybackOutputFormat requested)
        {
            // The driver these files name is not registered here: the default one, miniaudio, takes over.
            const bool initialized = amEngine->Initialize(config);
            AM_EXPECT(initialized);
            if (!initialized)
                return false;

            const bool opened = amEngine->GetDriver()->GetName() == "miniaudio";
            if (opened)
            {
                const DeviceDescription& driver = amEngine->GetDriver()->GetDeviceDescription();
                const DeviceDescription& mixer = amEngine->GetMixer()->GetDeviceDescription();

                AM_EXPECT(driver.mRequestedOutputFormat == mixer.mRequestedOutputFormat);
                AM_EXPECT(driver.mRequestedOutputChannels == mixer.mRequestedOutputChannels);
                AM_EXPECT(
                    mixer.mRequestedOutputFormat == (requested == PlaybackOutputFormat::Default ? driver.mDeviceOutputFormat : requested));

                // Lets the device ask for a few blocks.
                Thread::Sleep(100);
            }

            AM_EXPECT(amEngine->Deinitialize());
            return opened;
        }
    };

    AM_REGISTER_TEST(core_driver, miniaudio_driver_opens_the_requested_format);
} // namespace SparkyStudios::Audio::Amplitude::Tests
