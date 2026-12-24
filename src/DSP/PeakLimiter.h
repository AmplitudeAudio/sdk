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

#ifndef _AM_IMPLEMENTATION_DSP_PEAK_LIMITER_H
#define _AM_IMPLEMENTATION_DSP_PEAK_LIMITER_H

#include <SparkyStudios/Audio/Amplitude/Core/AudioBuffer.h>
#include <SparkyStudios/Audio/Amplitude/Core/Common.h>

namespace SparkyStudios::Audio::Amplitude
{
    /**
     * @brief Lowers the gain of a signal while its peak is above a threshold.
     *
     * All channels share the same gain, so the spatial image does not move. Samples are left untouched, bit for bit, while
     * the peak envelope is within the threshold.
     */
    class PeakLimiter
    {
    public:
        /**
         * @brief Sets the time constants of the peak envelope, and keeps its current value.
         *
         * @param[in] attackSeconds With @c 0, the envelope follows the peaks at once and no sample exceeds the threshold.
         */
        void SetTimes(AmReal32 attackSeconds, AmReal32 releaseSeconds, AmReal32 sampleRate);

        /**
         * @brief Processes the first @p frames frames in place.
         *
         * @param[in] threshold The highest peak to let through, as a linear gain.
         */
        void Process(AudioBuffer& buffer, AmSize channels, AmUInt64 frames, AmReal32 threshold);

        /**
         * @brief Gets the peak level the limiter currently reacts to.
         */
        [[nodiscard]] AmReal32 GetEnvelope() const;

        /**
         * @brief Forgets the previous peaks.
         */
        void Reset();

    private:
        AmReal32 _envelope = 0.0f;
        AmReal32 _attackCoefficient = 0.0f;
        AmReal32 _releaseCoefficient = 0.0f;
    };
} // namespace SparkyStudios::Audio::Amplitude

#endif // _AM_IMPLEMENTATION_DSP_PEAK_LIMITER_H
