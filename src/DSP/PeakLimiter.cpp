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

#include <DSP/PeakLimiter.h>
#include <Utils/Utils.h>

namespace SparkyStudios::Audio::Amplitude
{
    static AmReal32 SmoothingCoefficient(AmReal32 seconds, AmReal32 sampleRate)
    {
        const AmReal32 samples = seconds * sampleRate;
        return samples > 0.0f ? std::exp(-1.0f / samples) : 0.0f;
    }

    void PeakLimiter::SetTimes(AmReal32 attackSeconds, AmReal32 releaseSeconds, AmReal32 sampleRate)
    {
        _attackCoefficient = SmoothingCoefficient(attackSeconds, sampleRate);
        _releaseCoefficient = SmoothingCoefficient(releaseSeconds, sampleRate);
    }

    void PeakLimiter::Process(AudioBuffer& buffer, AmSize channels, AmUInt64 frames, AmReal32 threshold)
    {
        for (AmUInt64 i = 0; i < frames; ++i)
        {
            AmReal32 peak = 0.0f;
            for (AmSize c = 0; c < channels; ++c)
                peak = std::max(peak, std::abs(buffer[c][i]));

            // One such sample would stay in the envelope for good.
            if (!IsFinite(peak))
                continue;

            const AmReal32 coefficient = peak > _envelope ? _attackCoefficient : _releaseCoefficient;
            _envelope = peak + (_envelope - peak) * coefficient;

            if (_envelope <= threshold)
                continue;

            const AmReal32 gain = threshold / _envelope;
            for (AmSize c = 0; c < channels; ++c)
                buffer[c][i] *= gain;
        }
    }

    AmReal32 PeakLimiter::GetEnvelope() const
    {
        return _envelope;
    }

    void PeakLimiter::Reset()
    {
        _envelope = 0.0f;
    }
} // namespace SparkyStudios::Audio::Amplitude
