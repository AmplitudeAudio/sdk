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

#ifndef _AM_IMPLEMENTATION_DSP_FILTERS_PITCH_SHIFT_FILTER_H
#define _AM_IMPLEMENTATION_DSP_FILTERS_PITCH_SHIFT_FILTER_H

#include <array>

#include <SparkyStudios/Audio/Amplitude/Core/AudioBuffer.h>
#include <SparkyStudios/Audio/Amplitude/DSP/FFT.h>
#include <SparkyStudios/Audio/Amplitude/DSP/Filter.h>
#include <SparkyStudios/Audio/Amplitude/DSP/SplitComplex.h>

namespace SparkyStudios::Audio::Amplitude
{
    class PitchShiftFilter;

    class PitchShiftFilterInstance final : public FilterInstance
    {
    public:
        explicit PitchShiftFilterInstance(PitchShiftFilter* parent);
        ~PitchShiftFilterInstance() override = default;

    protected:
        void ProcessChannel(const AudioBuffer& in, AudioBuffer& out, AmUInt16 channel, AmUInt64 frames, AmUInt32 sampleRate) override;

    private:
        /// Replaces the hop @p channel has played by the next one, made from its last window of input.
        void RenderHop(AmUInt16 channel);

        /// Moves the partials of @c _spectrum to where @p ratio puts them, into @c _shifted.
        void ShiftSpectrum(AmUInt16 channel, AmReal32 ratio);

        FFT _fft;
        SplitComplex _spectrum;
        SplitComplex _shifted;
        AudioBuffer _frame;
        AudioBuffer _window;
        AudioBuffer _magnitudes;

        // One channel each, as in the processed buffers.
        AudioBuffer _input; ///< The last window of input.
        AudioBuffer _overlap; ///< The windows still being added together.
        AudioBuffer _wet; ///< The hop being played.
        AudioBuffer _dry; ///< The input the hop being played was made from.
        AudioBuffer _previousRe; ///< The spectrum of the previous window.
        AudioBuffer _previousIm;
        AudioBuffer _rotations; ///< The phase added so far to the partial each bin belongs to.

        std::array<AmUInt32, kAmMaxSupportedChannelCount> _positions; ///< The next frame of the hop being played.
    };

    /**
     * @brief Phase vocoder pitch shifter, with the shift expressed in semitones.
     *
     * Each peak of the spectrum is moved, with the bins around it, to its frequency multiplied by 2^(shift/12), and
     * its phase follows the new frequency from one window to the next (J. Laroche and M. Dolson, "New phase-vocoder
     * techniques for pitch-shifting, harmonizing and other exotic effects", 1999).
     *
     * The output, dry part included, is 1024 frames late.
     */
    class PitchShiftFilter final : public Filter
    {
        friend class PitchShiftFilterInstance;

    public:
        enum ATTRIBUTE
        {
            ATTRIBUTE_WET = 0,
            ATTRIBUTE_SHIFT,
            ATTRIBUTE_LAST
        };

        PitchShiftFilter();

        /**
         * @brief Initializes the filter with the given pitch shift.
         *
         * @param[in] shiftSemitones The pitch shift in semitones, in the range [-24, +24].
         *
         * @return @c eErrorCode_Success on success, @c eErrorCode_InvalidParameter when
         * the shift is out of range.
         */
        AmResult Initialize(AmReal32 shiftSemitones);

        [[nodiscard]] AmUInt32 GetParameterCount() const override;

        [[nodiscard]] AmString GetParameterName(AmUInt32 index) const override;

        [[nodiscard]] eParameterType GetParameterType(AmUInt32 index) const override;

        [[nodiscard]] AmReal32 GetParameterMax(AmUInt32 index) const override;

        [[nodiscard]] AmReal32 GetParameterMin(AmUInt32 index) const override;

        std::shared_ptr<FilterInstance> CreateInstance() override;

    protected:
        AmReal32 m_shiftSemitones;
    };
} // namespace SparkyStudios::Audio::Amplitude

#endif // _AM_IMPLEMENTATION_DSP_FILTERS_PITCH_SHIFT_FILTER_H
