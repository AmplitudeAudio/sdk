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
#include <cstring>

#include <Mixer/OutputConverter.h>
#include <Utils/Utils.h>

namespace SparkyStudios::Audio::Amplitude
{
    constexpr AmReal64 kScale8 = 128.0;
    constexpr AmReal64 kScale16 = 32768.0;
    constexpr AmReal64 kScale24 = 8388608.0;
    constexpr AmReal64 kScale32 = 2147483648.0;

    static AmInt32 Quantize(AmReal32 sample, AmReal64 scale, AmReal32 dither = 0.0f)
    {
        const AmReal64 value = std::clamp(static_cast<AmReal64>(sample) * scale + dither, -scale, scale - 1.0);
        return static_cast<AmInt32>(std::floor(value + 0.5));
    }

    AmSize OutputConverter::GetSampleSize(PlaybackOutputFormat format)
    {
        switch (format)
        {
        case PlaybackOutputFormat::UInt8:
            return 1;
        case PlaybackOutputFormat::Int16:
            return 2;
        case PlaybackOutputFormat::Int24:
            return 3;
        default:
            return 4;
        }
    }

    void OutputConverter::Silence(AmVoidPtr out, PlaybackOutputFormat format, AmUInt16 channels, AmUInt64 frames)
    {
        // Unsigned samples are centered on 128.
        std::memset(out, format == PlaybackOutputFormat::UInt8 ? 0x80 : 0, frames * channels * GetSampleSize(format));
    }

    void OutputConverter::Convert(const AudioBuffer& in, AmVoidPtr out, PlaybackOutputFormat format, AmUInt16 channels, AmUInt64 frames)
    {
        const auto forEachSample = [&](auto&& write)
        {
            for (AmUInt16 c = 0; c < channels; ++c)
            {
                const AmReal32* samples = in[c].begin();
                for (AmUInt64 i = 0; i < frames; ++i)
                    write(i * channels + c, samples[i]);
            }
        };

        switch (format)
        {
        case PlaybackOutputFormat::UInt8:
            forEachSample(
                [this, samples = static_cast<AmUInt8*>(out)](AmUInt64 i, AmReal32 sample)
                {
                    samples[i] = static_cast<AmUInt8>(Quantize(sample, kScale8, NextDither()) + 128);
                });
            break;

        case PlaybackOutputFormat::Int16:
            forEachSample(
                [this, samples = static_cast<AmInt16*>(out)](AmUInt64 i, AmReal32 sample)
                {
                    samples[i] = static_cast<AmInt16>(Quantize(sample, kScale16, NextDither()));
                });
            break;

        case PlaybackOutputFormat::Int24:
            forEachSample(
                [bytes = static_cast<AmUInt8*>(out)](AmUInt64 i, AmReal32 sample)
                {
                    const auto value = static_cast<AmUInt32>(Quantize(sample, kScale24));
                    bytes[3 * i] = static_cast<AmUInt8>(value);
                    bytes[3 * i + 1] = static_cast<AmUInt8>(value >> 8);
                    bytes[3 * i + 2] = static_cast<AmUInt8>(value >> 16);
                });
            break;

        case PlaybackOutputFormat::Int32:
            forEachSample(
                [samples = static_cast<AmInt32*>(out)](AmUInt64 i, AmReal32 sample)
                {
                    samples[i] = Quantize(sample, kScale32);
                });
            break;

        default:
            Interleave(&in, 0, static_cast<AmReal32*>(out), 0, static_cast<AmInt32>(frames), channels);
            break;
        }
    }

    AmReal32 OutputConverter::NextDither()
    {
        const auto uniform = [this]()
        {
            _ditherState = _ditherState * 1664525u + 1013904223u;
            return static_cast<AmReal32>(_ditherState >> 8) / 16777216.0f;
        };

        // The difference of two uniform values: triangular, within one step on each side.
        const AmReal32 first = uniform();
        return first - uniform();
    }
} // namespace SparkyStudios::Audio::Amplitude
