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

#ifndef _AM_IMPLEMENTATION_MIXER_OUTPUT_STAGE_H
#define _AM_IMPLEMENTATION_MIXER_OUTPUT_STAGE_H

#include <SparkyStudios/Audio/Amplitude/Core/AudioBuffer.h>
#include <SparkyStudios/Audio/Amplitude/Core/Common.h>

#include <DSP/PeakLimiter.h>

namespace SparkyStudios::Audio::Amplitude
{
    /**
     * @brief Last step of the mix, run on the audio thread: keeps the output within full scale and fades it when the
     * engine is paused or resumed.
     *
     * A mix that stays within full scale is left untouched, bit for bit. Above it, all channels share one gain that drops
     * at once and recovers smoothly. Non-finite samples are replaced with silence.
     */
    class OutputStage
    {
    public:
        /**
         * @brief Processes the mixed block in place.
         *
         * @param[in,out] buffer The mix.
         * @param[in] channels The number of channels to process.
         * @param[in] frames The number of frames to process.
         * @param[in] sampleRate The output sample rate.
         * @param[in] paused Whether the engine is paused: the output fades out, and back in once it is resumed.
         */
        void Process(AudioBuffer& buffer, AmUInt16 channels, AmUInt64 frames, AmUInt32 sampleRate, bool paused);

        /**
         * @brief Whether the pause fade reached silence.
         */
        [[nodiscard]] bool IsFadedOut() const;

        /**
         * @brief Forgets the pause fade and the limiter gain. Only when nothing is sounding.
         */
        void Reset();

    private:
        void Limit(AudioBuffer& buffer, AmUInt16 channels, AmUInt64 frames, AmUInt32 sampleRate);
        void Fade(AudioBuffer& buffer, AmUInt16 channels, AmUInt64 frames, AmUInt32 sampleRate, bool paused);

        PeakLimiter _limiter;
        AmUInt32 _sampleRate = 0;
        AmReal32 _fadeGain = 1.0f;
    };
} // namespace SparkyStudios::Audio::Amplitude

#endif // _AM_IMPLEMENTATION_MIXER_OUTPUT_STAGE_H
