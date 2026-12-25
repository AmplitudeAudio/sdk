// Copyright (c) 2021-present Sparky Studios. All rights reserved.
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

#ifndef _AM_IMPLEMENTATION_CORE_ENVIRONMENT_INTERNAL_STATE_H
#define _AM_IMPLEMENTATION_CORE_ENVIRONMENT_INTERNAL_STATE_H

#include <SparkyStudios/Audio/Amplitude/Core/Common.h>

#include <SparkyStudios/Audio/Amplitude/Math/Shape.h>

#include <SparkyStudios/Audio/Amplitude/Sound/Effect.h>

#include <Utils/intrusive_list.h>

namespace SparkyStudios::Audio::Amplitude
{
    class EnvironmentInternalState
    {
    public:
        EnvironmentInternalState();

        /**
         * @brief Gets the ID of this Environment in game.
         *
         * @return The game Environment ID.
         */
        [[nodiscard]] AmEnvironmentID GetId() const;

        /**
         * @brief Brings this state back to what a new Environment has, so a pooled state can be reused.
         *
         * Keeps the position in the Engine lists.
         */
        void Reset();

        /**
         * @brief Sets the ID of this Environment in game.
         *
         * @param id The game Environment ID.
         */
        void SetId(AmEnvironmentID id);

        /**
         * @brief Sets the location of this Environment.
         *
         * @param location The new location.
         */
        void SetLocation(const AmVector3& location);

        /**
         * @brief Gets the current location of this Environment.
         *
         * @return The current location of this Environment.
         */
        [[nodiscard]] const AmVector3& GetLocation() const;

        /**
         * @brief Sets the orientation of this Environment.
         *
         * @param orientation The new orientation.
         */
        void SetOrientation(const Orientation& orientation);

        /**
         * @brief Gets the orientation of this Environment.
         *
         * @return The current orientation of this Environment.
         */
        [[nodiscard]] const Orientation& GetOrientation() const;

        /**
         * @brief Get the direction vector of the Environment.
         *
         * @return The direction vector.
         */
        [[nodiscard]] AmVector3 GetDirection() const;

        /**
         * @brief Get the up vector of the Environment.
         *
         * @return The up vector.
         */
        [[nodiscard]] AmVector3 GetUp() const;

        /**
         * @brief Get the Environment factor for the given location.
         *
         * @param location The location for which compute the environment factor.
         *
         * @return The environment factor.
         */
        [[nodiscard]] AmReal32 GetFactor(const AmVector3& location) const;

        /**
         * @brief Get the Environment factor for the given entity.
         *
         * @param entity The entity for which compute the environment factor.
         *
         * @return The environment factor.
         */
        [[nodiscard]] AmReal32 GetFactor(const Entity& entity) const;

        /**
         * @brief Set the Effect applied in the Environment.
         *
         * @param effect The effect to apply in the Environment.
         */
        void SetEffect(AmEffectID effect);

        /**
         * @brief Set the Effect applied in the Environment.
         *
         * @param effect The effect to apply in the Environment.
         */
        void SetEffect(const AmString& effect);

        /**
         * @brief Set the Effect applied in the Environment.
         *
         * @param effect The effect to apply in the Environment.
         */
        void SetEffect(const Effect* effect);

        /**
         * @brief Get the Effect linked to this environment.
         *
         * @return An Effect instance.
         */
        [[nodiscard]] const Effect* GetEffect() const;

        /**
         * @brief Identifies the last change of effect, over all environments. Unlike the address of the effect, it is never
         * reused.
         */
        [[nodiscard]] AM_INLINE AmUInt64 GetEffectVersion() const
        {
            return _effectVersion;
        }

        /**
         * @brief Set the Zone for this environment.
         *
         * @param zone The environment's zone.
         */
        void SetZone(std::shared_ptr<Zone> zone);

        /**
         * @brief Get the Zone linked to this environment.
         *
         * @return An Zone instance.
         */
        [[nodiscard]] std::shared_ptr<const Zone> GetZone() const;

        /**
         * @brief Get the Zone linked to this environment.
         *
         * @return An Zone instance.
         */
        [[nodiscard]] std::shared_ptr<Zone> GetZone();

        /**
         * @brief Updates the inverse matrix of this Environment.
         *
         * This method is called automatically by the Engine on
         * each frame update.
         *
         * @param[in] deltaTime The time elapsed since the last frame, in milliseconds.
         */
        void Update(AmTime deltaTime);

        /**
         * @brief Gets the version number of this Environment.
         *
         * The version is incremented whenever the environment changes (location, orientation, zone).
         * Used for cache invalidation per entity.
         *
         * @return The current version number.
         */
        [[nodiscard]] AM_INLINE AmUInt32 GetVersion() const
        {
            return _version;
        }

        fplutil::intrusive_list_node node;

    private:
        /**
         * @brief Increments the version counter to invalidate cached environment factors.
         */
        AM_INLINE void IncrementVersion()
        {
            ++_version;
        }

        AmEnvironmentID _id;

        std::shared_ptr<Zone> _zone;
        const Effect* _effect;
        AmUInt64 _effectVersion = 0;

        AmUInt32 _version;
    };
} // namespace SparkyStudios::Audio::Amplitude

#endif // _AM_IMPLEMENTATION_CORE_ENVIRONMENT_INTERNAL_STATE_H
