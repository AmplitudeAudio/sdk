// Copyright (c) 2024-present Sparky Studios. All rights reserved.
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

#ifndef _AM_IMPLEMENTATION_UTILS_AUDIO_REVERB_ROOM_DECAY_H
#define _AM_IMPLEMENTATION_UTILS_AUDIO_REVERB_ROOM_DECAY_H

#include <algorithm>
#include <cmath>

#include <SparkyStudios/Audio/Amplitude/Core/Common.h>

namespace SparkyStudios::Audio::Amplitude::Internal
{
    /// Longer than any room in a game, and still stable for every reverb.
    constexpr AmReal32 kMaxReverbTime = 10.0f;

    /**
     * @brief Gets the time the reverberation of a room takes to lose 60 dB, from the Norris-Eyring formula.
     *
     * @param[in] roomSize The mean distance between two walls, in meters.
     * @param[in] absorption The part of the energy the walls absorb, from 0 to 1.
     *
     * @return The time in seconds, 0 when nothing is reflected.
     */
    inline AmReal32 GetReverbTime(AmReal32 roomSize, AmReal32 absorption)
    {
        constexpr AmReal32 kSpeedOfSound = 343.0f;
        constexpr AmReal32 kDecay = 13.8155f; // ln(10^6): 60 dB of energy

        if (roomSize <= 0.0f || absorption >= 1.0f)
            return 0.0f;

        if (absorption <= 0.0f)
            return kMaxReverbTime;

        return std::min(kMaxReverbTime, kDecay * roomSize / (kSpeedOfSound * -std::log1p(-absorption)));
    }

    /**
     * @brief Gets the gain which makes a feedback loop lose 60 dB in the given time.
     *
     * @param[in] delay The length of the loop, in seconds.
     * @param[in] reverbTime The time in seconds.
     */
    inline AmReal32 GetDecayGain(AmReal32 delay, AmReal32 reverbTime)
    {
        return reverbTime > 0.0f ? std::pow(10.0f, -3.0f * delay / reverbTime) : 0.0f;
    }
} // namespace SparkyStudios::Audio::Amplitude::Internal

#endif // _AM_IMPLEMENTATION_UTILS_AUDIO_REVERB_ROOM_DECAY_H
