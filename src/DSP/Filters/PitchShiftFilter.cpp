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

#include <SparkyStudios/Audio/Amplitude/Core/Memory.h>

#include <DSP/Filters/PitchShiftFilter.h>
#include <Utils/Utils.h>

namespace SparkyStudios::Audio::Amplitude
{
    static constexpr AmUInt32 kWindowSize = 1024;
    static constexpr AmUInt32 kHopSize = kWindowSize / 4;
    static constexpr AmUInt32 kBinCount = kWindowSize / 2 + 1;

    /// Squared Hann windows add up to 1.5 when each of them starts a quarter of a window after the previous one.
    static constexpr AmReal32 kOverlapGain = 1.0f / 1.5f;

    PitchShiftFilter::PitchShiftFilter()
        : Filter("PitchShift")
        , m_shiftSemitones(0.0f)
    {}

    AmResult PitchShiftFilter::Initialize(AmReal32 shiftSemitones)
    {
        if (shiftSemitones < -24.0f || shiftSemitones > 24.0f)
            return eErrorCode_InvalidParameter;

        m_shiftSemitones = shiftSemitones;
        return eErrorCode_Success;
    }

    AmUInt32 PitchShiftFilter::GetParameterCount() const
    {
        return ATTRIBUTE_LAST;
    }

    AmString PitchShiftFilter::GetParameterName(AmUInt32 index) const
    {
        if (index >= ATTRIBUTE_LAST)
            return "Unknown";

        static const AmString names[ATTRIBUTE_LAST] = { "Wet", "Pitch Shift" };

        return names[index];
    }

    eParameterType PitchShiftFilter::GetParameterType(AmUInt32 index) const
    {
        return eParameterType_Float;
    }

    AmReal32 PitchShiftFilter::GetParameterMax(AmUInt32 index) const
    {
        if (index >= ATTRIBUTE_LAST)
            return 0.0f;

        static const AmReal32 values[ATTRIBUTE_LAST] = { 1.0f, 24.0f };

        return values[index];
    }

    AmReal32 PitchShiftFilter::GetParameterMin(AmUInt32 index) const
    {
        if (index >= ATTRIBUTE_LAST)
            return 0.0f;

        static const AmReal32 values[ATTRIBUTE_LAST] = { 0.0f, -24.0f };

        return values[index];
    }

    std::shared_ptr<FilterInstance> PitchShiftFilter::CreateInstance()
    {
        return ampoolshared(eMemoryPoolKind_Filtering, PitchShiftFilterInstance, this);
    }

    PitchShiftFilterInstance::PitchShiftFilterInstance(PitchShiftFilter* parent)
        : FilterInstance(parent)
        , _frame(kWindowSize, 1)
        , _window(kWindowSize, 1)
        , _magnitudes(kBinCount, 1)
        , _input(kWindowSize, kAmMaxSupportedChannelCount)
        , _overlap(kWindowSize, kAmMaxSupportedChannelCount)
        , _wet(kHopSize, kAmMaxSupportedChannelCount)
        , _dry(kHopSize, kAmMaxSupportedChannelCount)
        , _previousRe(kBinCount, kAmMaxSupportedChannelCount)
        , _previousIm(kBinCount, kAmMaxSupportedChannelCount)
        , _rotations(kBinCount, kAmMaxSupportedChannelCount)
        , _positions()
    {
        Initialize(PitchShiftFilter::ATTRIBUTE_LAST);
        m_parameters[PitchShiftFilter::ATTRIBUTE_SHIFT] = parent->m_shiftSemitones;

        _fft.Initialize(kWindowSize);
        _spectrum.Resize(kBinCount, true);
        _shifted.Resize(kBinCount, true);

        for (AmUInt32 i = 0; i < kWindowSize; ++i)
            _window[0][i] = 0.5f - 0.5f * std::cos(2.0f * AM_PI32 * static_cast<AmReal32>(i) / static_cast<AmReal32>(kWindowSize));
    }

    void PitchShiftFilterInstance::ProcessChannel(
        const AudioBuffer& in, AudioBuffer& out, AmUInt16 channel, AmUInt64 frames, [[maybe_unused]] AmUInt32 sampleRate)
    {
        AMPLITUDE_ASSERT(channel < kAmMaxSupportedChannelCount);

        const AmReal32 wetAmount = m_parameters[PitchShiftFilter::ATTRIBUTE_WET];

        const AmReal32* input = in[channel].begin();
        AmReal32* output = out[channel].begin();

        AmReal32* newest = _input[channel].begin() + (kWindowSize - kHopSize);
        const AmReal32* wet = _wet[channel].begin();
        const AmReal32* dry = _dry[channel].begin();

        AmUInt32& position = _positions[channel];

        for (AmUInt64 f = 0; f < frames; ++f)
        {
            newest[position] = input[f];
            output[f] = dry[position] + (wet[position] - dry[position]) * wetAmount;

            if (++position == kHopSize)
            {
                RenderHop(channel);
                position = 0;
            }
        }
    }

    void PitchShiftFilterInstance::RenderHop(AmUInt16 channel)
    {
        AmReal32* input = _input[channel].begin();
        AmReal32* overlap = _overlap[channel].begin();
        AmReal32* frame = _frame[0].begin();
        const AmReal32* window = _window[0].begin();

        for (AmUInt32 i = 0; i < kWindowSize; ++i)
            frame[i] = input[i] * window[i];

        _fft.Forward(frame, _spectrum);
        ShiftSpectrum(channel, std::pow(2.0f, m_parameters[PitchShiftFilter::ATTRIBUTE_SHIFT] / 12.0f));
        _fft.Backward(frame, _shifted);

        for (AmUInt32 i = 0; i < kWindowSize; ++i)
            overlap[i] += frame[i] * window[i] * kOverlapGain;

        std::copy_n(overlap, kHopSize, _wet[channel].begin());
        std::copy_n(input, kHopSize, _dry[channel].begin());

        std::copy(overlap + kHopSize, overlap + kWindowSize, overlap);
        std::fill_n(overlap + (kWindowSize - kHopSize), kHopSize, 0.0f);
        std::copy(input + kHopSize, input + kWindowSize, input);
    }

    void PitchShiftFilterInstance::ShiftSpectrum(AmUInt16 channel, AmReal32 ratio)
    {
        constexpr auto kBins = static_cast<AmInt32>(kBinCount);

        // How much the phase of a partial advances in one hop, for each bin of its frequency.
        constexpr AmReal32 kPhasePerBin = 2.0f * AM_PI32 * static_cast<AmReal32>(kHopSize) / static_cast<AmReal32>(kWindowSize);

        const AmReal32* re = _spectrum.re();
        const AmReal32* im = _spectrum.im();
        AmReal32* shiftedRe = _shifted.re();
        AmReal32* shiftedIm = _shifted.im();
        AmReal32* previousRe = _previousRe[channel].begin();
        AmReal32* previousIm = _previousIm[channel].begin();
        AmReal32* rotations = _rotations[channel].begin();
        AmReal32* magnitudes = _magnitudes[0].begin();

        for (AmInt32 k = 0; k < kBins; ++k)
            magnitudes[k] = re[k] * re[k] + im[k] * im[k];

        _shifted.Clear();

        const auto findPeak = [magnitudes](AmInt32 from)
        {
            for (AmInt32 k = from; k < kBins; ++k)
            {
                const AmReal32 m = magnitudes[k];
                if (m > 0.0f && (k < 1 || m > magnitudes[k - 1]) && (k < 2 || m > magnitudes[k - 2]) &&
                    (k + 1 >= kBins || m >= magnitudes[k + 1]) && (k + 2 >= kBins || m >= magnitudes[k + 2]))
                    return k;
            }

            return kBins;
        };

        AmInt32 first = 0;
        for (AmInt32 peak = findPeak(0); peak < kBins;)
        {
            // The region of a peak ends at the quietest bin before the next one.
            const AmInt32 nextPeak = findPeak(peak + 1);
            const AmInt32 end =
                nextPeak < kBins ? static_cast<AmInt32>(std::min_element(magnitudes + peak, magnitudes + nextPeak) - magnitudes) : kBins;

            // The advance of the phase since the previous window tells where the partial is between two bins.
            AmReal32 advance = std::atan2(
                im[peak] * previousRe[peak] - re[peak] * previousIm[peak], re[peak] * previousRe[peak] + im[peak] * previousIm[peak]);

            // The rotations accumulate: a single invalid input would silence the filter for good.
            if (!std::isfinite(advance))
                advance = 0.0f;

            const AmReal32 deviation = std::remainder(advance - static_cast<AmReal32>(peak) * kPhasePerBin, 2.0f * AM_PI32) / kPhasePerBin;

            const AmReal32 shift = (static_cast<AmReal32>(peak) + deviation) * (ratio - 1.0f);
            const auto binShift = static_cast<AmInt32>(std::lround(shift));

            const AmReal32 rotation = std::remainder(rotations[peak] + shift * kPhasePerBin, 2.0f * AM_PI32);

            // Moving a window by an odd number of bins inverts its middle.
            const AmReal32 sign = (binShift & 1) != 0 ? -1.0f : 1.0f;
            const AmReal32 c = sign * std::cos(rotation);
            const AmReal32 s = sign * std::sin(rotation);

            for (AmInt32 k = std::max(first, -binShift), last = std::min(end, kBins - binShift); k < last; ++k)
            {
                shiftedRe[k + binShift] += re[k] * c - im[k] * s;
                shiftedIm[k + binShift] += re[k] * s + im[k] * c;
            }

            std::fill(rotations + first, rotations + end, rotation);

            first = end;
            peak = nextPeak;
        }

        std::copy_n(re, kBinCount, previousRe);
        std::copy_n(im, kBinCount, previousIm);
    }
} // namespace SparkyStudios::Audio::Amplitude
