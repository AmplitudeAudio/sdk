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
#include <cmath>
#include <cstdlib>
#include <vector>

#include <SparkyStudios/Audio/Amplitude/Amplitude.h>

#include "LightEngineTestCase.h"
#include "TestRegistry.h"

using namespace SparkyStudios::Audio::Amplitude;

namespace SparkyStudios::Audio::Amplitude::Tests
{
    namespace
    {
        /// A driver whose device is natively Int24, and which leaves the mixing to the test.
        class FormatProbeDriver final : public Driver
        {
        public:
            FormatProbeDriver()
                : Driver("format_probe")
            {}

            bool Open(const DeviceDescription& device) override
            {
                m_deviceDescription = device;
                amEngine->GetMixer()->UpdateDevice(
                    0, "probe", device.mRequestedOutputSampleRate, device.mRequestedOutputChannels, PlaybackOutputFormat::Int24);
                return true;
            }

            bool Close() override
            {
                return true;
            }

            bool EnumerateDevices(std::vector<DeviceDescription>&) override
            {
                return true;
            }
        };
    } // namespace

    AM_TEST_CASE(LightEngineTestCase, mixer_output, driver_receives_the_requested_format)
    {
    public:
        void Run() override
        {
            auto driver = Engine::RegisterExtension<FormatProbeDriver>();

            Check(AM_OS_STRING("tests.int16.config.amconfig"), PlaybackOutputFormat::Int16, 2);

            // Default takes the native format of the device.
            Check(AM_OS_STRING("tests.default_format.config.amconfig"), PlaybackOutputFormat::Int24, 3);

            Engine::UnregisterExtension(driver);
        }

    private:
        void Check(const AmOsString& config, PlaybackOutputFormat format, AmSize sampleSize)
        {
            constexpr AmUInt64 kFrames = 1024;
            constexpr AmSize kChannels = 2;
            constexpr AmSize kGuard = 4096;

            InitializeConfig(config);
            AM_EXPECT(amEngine->IsInitialized());

            Amplimix* mixer = amEngine->GetMixer();
            AM_EXPECT(mixer->GetDeviceDescription().mRequestedOutputFormat == format);
            AM_EXPECT(mixer->GetDeviceDescription().mDeviceOutputFormat == PlaybackOutputFormat::Int24);

            LoadSoundBank(AM_OS_STRING("tests.init.ambank"));
            amEngine->StartLoadSoundFiles();
            while (!amEngine->TryFinalizeLoadSoundFiles())
                Thread::Sleep(1);

            const AmSize size = kFrames * kChannels * sampleSize;
            std::vector<AmUInt8> output(size + kGuard, 0xCD);

            // Nothing plays: the whole buffer is still filled.
            AM_EXPECT_EQ(0ULL, mixer->MixInterleaved(output.data(), kFrames));
            AM_EXPECT(std::all_of(output.begin(), output.begin() + size, [](AmUInt8 byte) { return byte == 0; }));

            const Channel channel = amEngine->Play("test_sound_06");
            AM_EXPECT(channel.Valid());

            AmInt32 peak = 0;
            for (int block = 0; block < 20; ++block)
            {
                amEngine->AdvanceFrame(16.0);
                mixer->MixInterleaved(output.data(), kFrames);

                // The most significant byte of each sample is enough to tell a signal from the dither.
                for (AmSize i = sampleSize - 1; i < size; i += sampleSize)
                    peak = std::max(peak, std::abs(static_cast<AmInt32>(static_cast<AmInt8>(output[i]))));
            }
            AM_EXPECT(peak > 1);

            AM_EXPECT(std::all_of(output.begin() + size, output.end(), [](AmUInt8 byte) { return byte == 0xCD; }));

            channel.Stop(0.0);
            AM_EXPECT(amEngine->Deinitialize());
        }
    };

    AM_REGISTER_TEST(mixer_output, driver_receives_the_requested_format);
} // namespace SparkyStudios::Audio::Amplitude::Tests
