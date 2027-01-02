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
#include <span>

#include <Mixer/OutputStage.h>
#include <Utils/Utils.h>

namespace SparkyStudios::Audio::Amplitude
{
    constexpr AmReal32 kFullScale = 1.0f;
    constexpr AmReal32 kLimiterReleaseSeconds = 0.1f;
    constexpr AmReal32 kPauseFadeSeconds = 0.005f;

    void OutputStage::Process(AudioBuffer& buffer, AmUInt16 channels, AmUInt64 frames, AmUInt32 sampleRate, bool paused)
    {
        if (frames == 0 || sampleRate == 0)
            return;

        Limit(buffer, channels, frames, sampleRate);
        Fade(buffer, channels, frames, sampleRate, paused);
    }

    bool OutputStage::IsFadedOut() const
    {
        return _fadeGain <= 0.0f;
    }

    void OutputStage::Reset()
    {
        _limiter.Reset();
        _fadeGain = 1.0f;
    }

    void OutputStage::Limit(AudioBuffer& buffer, AmUInt16 channels, AmUInt64 frames, AmUInt32 sampleRate)
    {
        AmReal32 blockPeak = 0.0f;
        for (AmUInt16 c = 0; c < channels; ++c)
        {
            AmReal32* samples = buffer[c].begin();
            for (AmUInt64 i = 0; i < frames; ++i)
            {
                if (!IsFinite(samples[i]))
                    samples[i] = 0.0f;

                blockPeak = std::max(blockPeak, std::abs(samples[i]));
            }
        }

        if (blockPeak <= kFullScale && _limiter.GetEnvelope() <= kFullScale)
            return;

        if (sampleRate != _sampleRate)
        {
            _sampleRate = sampleRate;
            _limiter.SetTimes(0.0f, kLimiterReleaseSeconds, static_cast<AmReal32>(sampleRate));
        }

        _limiter.Process(buffer, channels, frames, kFullScale);

        // The rounding of the gain can leave a peak a hair above full scale.
        for (AmUInt16 c = 0; c < channels; ++c)
            for (AmReal32& sample : std::span(buffer[c].begin(), frames))
                sample = std::clamp(sample, -kFullScale, kFullScale);
    }

    void OutputStage::Fade(AudioBuffer& buffer, AmUInt16 channels, AmUInt64 frames, AmUInt32 sampleRate, bool paused)
    {
        const AmReal32 target = paused ? 0.0f : 1.0f;
        if (_fadeGain == target)
        {
            if (paused)
                for (AmUInt16 c = 0; c < channels; ++c)
                    std::fill_n(buffer[c].begin(), frames, 0.0f);

            return;
        }

        // At least one block long, so that no part of a rendered block is lost to silence.
        const AmReal32 length = std::max(kPauseFadeSeconds * static_cast<AmReal32>(sampleRate), static_cast<AmReal32>(frames));
        const AmReal32 step = (paused ? -1.0f : 1.0f) / length;
        const AmReal32 start = _fadeGain;

        for (AmUInt16 c = 0; c < channels; ++c)
        {
            AmReal32* samples = buffer[c].begin();
            for (AmUInt64 i = 0; i < frames; ++i)
                samples[i] *= std::clamp(start + step * static_cast<AmReal32>(i + 1), 0.0f, 1.0f);
        }

        _fadeGain = std::clamp(start + step * static_cast<AmReal32>(frames), 0.0f, 1.0f);

        // Rounding must not leave the fade a hair short of its end.
        if (std::abs(_fadeGain - target) < 1e-4f)
            _fadeGain = target;
    }
} // namespace SparkyStudios::Audio::Amplitude
