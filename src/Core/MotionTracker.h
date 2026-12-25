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

#ifndef _AM_IMPLEMENTATION_CORE_MOTION_TRACKER_H
#define _AM_IMPLEMENTATION_CORE_MOTION_TRACKER_H

#include <SparkyStudios/Audio/Amplitude/Core/Common.h>

#include <Math/LinearAlgebra.h>

namespace SparkyStudios::Audio::Amplitude
{
    /**
     * @brief Measures the velocity of an object from where it is on each engine frame.
     */
    class MotionTracker
    {
    public:
        /**
         * @brief Tells that the game gave the object a location.
         *
         * Until then, the object is not anywhere: reaching its first location is not a movement.
         */
        AM_INLINE void Place()
        {
            _placed = true;
        }

        /**
         * @brief Updates the velocity.
         *
         * @param[in] location The location of the object on this frame.
         * @param[in] delta The time elapsed since the last frame, in milliseconds. Nothing changes when there is none.
         */
        AM_INLINE void Update(const AmVector3& location, AmTime delta)
        {
            if (!_tracking)
            {
                _tracking = _placed;
                _lastLocation = location;
                return;
            }

            if (delta <= 0.0)
                return;

            _velocity = Scale(Sub(location, _lastLocation), static_cast<AmReal32>(kAmSecond / delta));
            _lastLocation = location;
        }

        /**
         * @brief Forgets where the object was, for it to not cross at once the distance it covered while nobody was looking.
         */
        AM_INLINE void Restart()
        {
            _tracking = false;
        }

        /**
         * @brief Gets the velocity of the object, in units per second.
         */
        [[nodiscard]] AM_INLINE const AmVector3& GetVelocity() const
        {
            return _velocity;
        }

    private:
        AmVector3 _lastLocation = kVector3Zero;
        AmVector3 _velocity = kVector3Zero;
        bool _placed = false;
        bool _tracking = false;
    };
} // namespace SparkyStudios::Audio::Amplitude

#endif // _AM_IMPLEMENTATION_CORE_MOTION_TRACKER_H
