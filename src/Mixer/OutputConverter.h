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

#pragma once

#ifndef _AM_IMPLEMENTATION_MIXER_OUTPUT_CONVERTER_H
#define _AM_IMPLEMENTATION_MIXER_OUTPUT_CONVERTER_H

#include <SparkyStudios/Audio/Amplitude/Core/AudioBuffer.h>
#include <SparkyStudios/Audio/Amplitude/Core/Common.h>
#include <SparkyStudios/Audio/Amplitude/Core/Device.h>

namespace SparkyStudios::Audio::Amplitude
{
    /**
     * @brief Turns the 32-bit float mix into the interleaved samples a driver asked for. Used on the audio thread.
     *
     * Integer samples are little-endian and full scale maps to 2^(bits - 1), as the codecs read them: a 16-bit sound
     * played as is comes out with the same samples, give or take the dither. The 8 and 16-bit formats are dithered with
     * triangular noise, which keeps quiet passages and fade tails free of quantization distortion. Int24 is packed in
     * 3 bytes.
     */
    class OutputConverter
    {
    public:
        /**
         * @brief Gets the size in bytes of one sample. @c Default must have been resolved.
         */
        [[nodiscard]] static AmSize GetSampleSize(PlaybackOutputFormat format);

        /**
         * @brief Fills an interleaved buffer with silence.
         */
        static void Silence(AmVoidPtr out, PlaybackOutputFormat format, AmUInt16 channels, AmUInt64 frames);

        /**
         * @brief Interleaves and converts the first @p frames frames of @p in.
         */
        void Convert(const AudioBuffer& in, AmVoidPtr out, PlaybackOutputFormat format, AmUInt16 channels, AmUInt64 frames);

    private:
        AmReal32 NextDither();

        AmUInt32 _ditherState = 1;
    };
} // namespace SparkyStudios::Audio::Amplitude

#endif // _AM_IMPLEMENTATION_MIXER_OUTPUT_CONVERTER_H
