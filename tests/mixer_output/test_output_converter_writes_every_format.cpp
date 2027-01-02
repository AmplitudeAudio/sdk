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

#include <cmath>
#include <cstring>
#include <vector>

#include <SparkyStudios/Audio/Amplitude/Amplitude.h>

#include <Mixer/OutputConverter.h>

#include "ComponentTestCase.h"
#include "TestRegistry.h"

using namespace SparkyStudios::Audio::Amplitude;

namespace SparkyStudios::Audio::Amplitude::Tests
{
    AM_TEST_CASE(ComponentTestCase, mixer_output, output_converter_writes_every_format)
    {
    public:
        void Run() override
        {
            // Step: the value of one integer step. Error: the largest difference allowed, in steps, dither included.
            CheckFormat(PlaybackOutputFormat::UInt8, 1, 1.0 / 128.0, 1.5);
            CheckFormat(PlaybackOutputFormat::Int16, 2, 1.0 / 32768.0, 1.5);
            CheckFormat(PlaybackOutputFormat::Int24, 3, 1.0 / 8388608.0, 0.5);
            CheckFormat(PlaybackOutputFormat::Int32, 4, 1.0 / 2147483648.0, 0.5);
            CheckFormat(PlaybackOutputFormat::Float32, 4, 1.0, 0.0);

            CheckDither();
        }

    private:
        static AmReal64 Read(const AmUInt8* bytes, PlaybackOutputFormat format)
        {
            switch (format)
            {
            case PlaybackOutputFormat::UInt8:
                return (bytes[0] - 128) / 128.0;
            case PlaybackOutputFormat::Int16:
                {
                    AmInt16 value;
                    std::memcpy(&value, bytes, sizeof(value));
                    return value / 32768.0;
                }
            case PlaybackOutputFormat::Int24:
                {
                    AmInt32 value = bytes[0] | bytes[1] << 8 | bytes[2] << 16;
                    if (value >= 1 << 23)
                        value -= 1 << 24;
                    return value / 8388608.0;
                }
            case PlaybackOutputFormat::Int32:
                {
                    AmInt32 value;
                    std::memcpy(&value, bytes, sizeof(value));
                    return value / 2147483648.0;
                }
            default:
                {
                    AmReal32 value;
                    std::memcpy(&value, bytes, sizeof(value));
                    return value;
                }
            }
        }

        void CheckFormat(PlaybackOutputFormat format, AmSize sampleSize, AmReal64 step, AmReal64 maxError)
        {
            constexpr AmUInt64 kFrames = 259;
            constexpr AmSize kGuard = 64;

            AM_EXPECT_EQ(sampleSize, OutputConverter::GetSampleSize(format));

            for (const AmUInt16 channels : { 1, 2, 6 })
            {
                AudioBuffer mix(kFrames, channels);
                for (AmUInt16 c = 0; c < channels; ++c)
                    for (AmUInt64 i = 0; i < kFrames; ++i)
                        mix[c][i] = std::sin(0.05f * static_cast<AmReal32>(i) + static_cast<AmReal32>(c));

                // Both ends of the scale: they must saturate, not wrap around.
                mix[0][0] = 1.0f;
                mix[0][1] = -1.0f;

                const AmSize size = kFrames * channels * sampleSize;
                std::vector<AmUInt8> output(size + kGuard, 0xCD);

                OutputConverter converter;
                converter.Convert(mix, output.data(), format, channels, kFrames);

                bool close = true;
                for (AmUInt64 i = 0; i < kFrames; ++i)
                    for (AmUInt16 c = 0; c < channels; ++c)
                    {
                        const AmReal64 value = Read(&output[(i * channels + c) * sampleSize], format);
                        const AmReal64 allowed = i == 0 && c == 0 ? 3.0 : maxError;
                        close = close && std::abs(value - mix[c][i]) <= allowed * step + 1e-12;
                    }
                AM_EXPECT(close);

                OutputConverter::Silence(output.data(), format, channels, kFrames);
                bool silent = true;
                for (AmSize i = 0; i < size; i += sampleSize)
                    silent = silent && Read(&output[i], format) == 0.0;
                AM_EXPECT(silent);

                bool guarded = true;
                for (AmSize i = size; i < output.size(); ++i)
                    guarded = guarded && output[i] == 0xCD;
                AM_EXPECT(guarded);
            }
        }

        /// A constant between two 16-bit steps would round to one of them: with dither, its average survives.
        void CheckDither()
        {
            constexpr AmUInt64 kFrames = 40000;

            AudioBuffer mix(kFrames, 1);
            for (AmUInt64 i = 0; i < kFrames; ++i)
                mix[0][i] = 0.3f / 32768.0f;

            std::vector<AmInt16> output(kFrames);
            OutputConverter converter;
            converter.Convert(mix, output.data(), PlaybackOutputFormat::Int16, 1, kFrames);

            AmReal64 sum = 0.0;
            for (const AmInt16 value : output)
                sum += value;
            AM_EXPECT(std::abs(sum / static_cast<AmReal64>(kFrames) - 0.3) < 0.03);
        }
    };

    AM_REGISTER_TEST(mixer_output, output_converter_writes_every_format);
} // namespace SparkyStudios::Audio::Amplitude::Tests
