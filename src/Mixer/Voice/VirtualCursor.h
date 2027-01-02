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

#ifndef _AM_IMPLEMENTATION_MIXER_VOICE_VIRTUAL_CURSOR_H
#define _AM_IMPLEMENTATION_MIXER_VOICE_VIRTUAL_CURSOR_H

#include <limits>

#include <SparkyStudios/Audio/Amplitude/Core/Common.h>

namespace SparkyStudios::Audio::Amplitude
{
    /**
     * @brief Where a sound would be if it were still playing: a source position anchored to an audio-clock frame.
     */
    class VirtualCursor
    {
    public:
        /// Sentinel meaning "no finite end": the cursor loops forever.
        static constexpr AmUInt64 kUnbounded = std::numeric_limits<AmUInt64>::max();

        /**
         * @brief Anchors the cursor: @p position is the source frame heard at audio-clock frame @p clock.
         *
         * @param position The source frame heard at @p clock.
         * @param clock The audio-clock frame at which @p position was heard.
         * @param sourceFramesPerOutputFrame How many source frames elapse per output frame (pitch times speed times
         * the source-to-output sample rate ratio); non-finite or non-positive values fall back to 1.0.
         * @param regionStart The first frame of the playable region.
         * @param regionEnd The first frame past the playable region.
         * @param loop Whether the region loops.
         * @param loopsRemaining Only meaningful when @p loop is true: how many full passes of the region remain,
         * counting the one @p position falls in; 0 means it loops forever (the engine's own convention).
         */
        void Anchor(
            AmUInt64 position,
            AmUInt64 clock,
            AmReal64 sourceFramesPerOutputFrame,
            AmUInt64 regionStart,
            AmUInt64 regionEnd,
            bool loop,
            AmUInt32 loopsRemaining = 0);

        /**
         * @brief Clears the anchor.
         */
        void Clear();

        [[nodiscard]] bool IsAnchored() const
        {
            return _anchored;
        }

        /**
         * @brief Gets the source frame the cursor would be at, at audio-clock frame @p clock.
         *
         * Clocks before the anchor do not rewind: the anchor position is returned. A finite loop count that ran out
         * by @p clock clamps at the end of its region, like a non-looping cursor.
         */
        [[nodiscard]] AmUInt64 PositionAt(AmUInt64 clock) const;

        /**
         * @brief Checks whether the cursor reached the end of its region (or of a finite loop count) by @p clock.
         */
        [[nodiscard]] bool HasEnded(AmUInt64 clock) const;

        /**
         * @brief Gets the first audio-clock frame at which HasEnded() is true, or kUnbounded if it never is.
         *
         * A cursor anchored at or past its end has ended on any clock, so this returns 0.
         */
        [[nodiscard]] AmUInt64 EndClock() const;

        /**
         * @brief Gets how many full passes of the region remain at audio-clock frame @p clock, counting a partial
         * one still in progress; 0 when the cursor loops forever or is not looping at all.
         */
        [[nodiscard]] AmUInt32 LoopsRemainingAt(AmUInt64 clock) const;

        [[nodiscard]] AmUInt64 GetAnchorPosition() const
        {
            return _position;
        }

        [[nodiscard]] AmUInt64 GetAnchorClock() const
        {
            return _clock;
        }

    private:
        [[nodiscard]] AmUInt64 Advanced(AmUInt64 clock) const;

        AmUInt64 _position = 0;
        AmUInt64 _clock = 0;
        AmReal64 _rate = 1.0;
        AmUInt64 _start = 0;
        AmUInt64 _end = 0;
        bool _loop = false;
        bool _anchored = false;

        // Absolute (unwrapped) frame at which a finite loop count runs out; kUnbounded when it never does.
        AmUInt64 _endUnwrapped = kUnbounded;
    };
} // namespace SparkyStudios::Audio::Amplitude

#endif // _AM_IMPLEMENTATION_MIXER_VOICE_VIRTUAL_CURSOR_H
