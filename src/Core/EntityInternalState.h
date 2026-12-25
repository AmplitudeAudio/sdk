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

#ifndef _AM_IMPLEMENTATION_CORE_ENTITY_INTERNAL_STATE_H
#define _AM_IMPLEMENTATION_CORE_ENTITY_INTERNAL_STATE_H

#include <SparkyStudios/Audio/Amplitude/Core/Common.h>

#include <Core/MotionTracker.h>
#include <Core/Playback/ChannelInternalState.h>
#include <Math/LinearAlgebra.h>
#include <Utils/intrusive_list.h>

namespace SparkyStudios::Audio::Amplitude
{
    class EntityInternalState
    {
    public:
        EntityInternalState();

        /**
         * @brief Gets the ID of this Entity in the game.
         *
         * @return The game Entity ID.
         */
        [[nodiscard]] AM_INLINE AmEntityID GetId() const
        {
            return _id;
        }

        /**
         * @brief Sets the ID of this Entity in the game.
         *
         * @param id The game Entity ID.
         */
        AM_INLINE void SetId(AmEntityID id)
        {
            _id = id;
        }

        /**
         * @brief Gets the velocity of the Entity.
         *
         * @return The Entity's velocity.
         */
        [[nodiscard]] AM_INLINE const AmVector3& GetVelocity() const
        {
            return _motion.GetVelocity();
        }

        /**
         * @brief Sets the location of this Entity.
         *
         * @param location The new location.
         */
        void SetLocation(const AmVector3& location);

        /**
         * @brief Gets the current location of this Entity.
         *
         * @return The current location of this Entity.
         */
        [[nodiscard]] AM_INLINE const AmVector3& GetLocation() const
        {
            return _location;
        }

        /**
         * @brief Sets the orientation of this Entity.
         *
         * @param orientation The new orientation.
         */
        AM_INLINE void SetOrientation(const Orientation& orientation)
        {
            _orientation = orientation;
        }

        /**
         * @brief Get the direction vector of the Entity.
         *
         * @return The direction vector.
         */
        [[nodiscard]] AM_INLINE AmVector3 GetDirection() const
        {
            return _orientation.GetForward();
        }

        /**
         * @brief Get the up vector of the Entity.
         *
         * @return The up vector.
         */
        [[nodiscard]] AM_INLINE AmVector3 GetUp() const
        {
            return _orientation.GetUp();
        }

        /**
         * @brief Get the right vector of the Entity.
         *
         * @return The orientation of this Entity.
         */
        [[nodiscard]] AM_INLINE const Orientation& GetOrientation() const
        {
            return _orientation;
        }

        /**
         * @brief Returns the inverse transformation matrix of this Entity.
         *
         * @return The inverse transformation matrix.
         */
        [[nodiscard]] AM_INLINE const AmMatrix4& GetInverseMatrix() const
        {
            return _inverseMatrix;
        }

        /**
         * @brief Sets the directivity of sounds played by this Entity.
         *
         * @param directivity The directivity of the sound.
         * @param directivitySharpness The sharpness of the directivity.
         */
        void SetDirectivity(AmReal32 directivity, AmReal32 directivitySharpness);

        /**
         * @brief Get the directivity of sounds played by this Entity.
         *
         * @return The directivity.
         */
        [[nodiscard]] AM_INLINE AmReal32 GetDirectivity() const
        {
            return _directivity;
        }

        /**
         * @brief Get the sharpness for the directivity of sounds played by this Entity.
         *
         * @return The directivity sharpness.
         */
        [[nodiscard]] AM_INLINE AmReal32 GetDirectivitySharpness() const
        {
            return _directivitySharpness;
        }

        /**
         * @brief Set the obstruction level of sounds played by this Entity.
         *
         * @param obstruction The obstruction amount. This is provided by the
         * game engine.
         */
        void SetObstruction(AmReal32 obstruction);

        /**
         * @brief Set the occlusion level of sounds played by this Entity.
         *
         * @param occlusion The occlusion amount. This is provided by the
         * game engine.
         */
        void SetOcclusion(AmReal32 occlusion);

        /**
         * @brief Get the obstruction level of sounds played by this Entity.
         *
         * @return The obstruction amount.
         */
        [[nodiscard]] AM_INLINE AmReal32 GetObstruction() const
        {
            return _obstruction;
        }

        /**
         * @brief Get the occlusion level of sounds played by this Entity.
         *
         * @return The occlusion amount.
         */
        [[nodiscard]] AM_INLINE AmReal32 GetOcclusion() const
        {
            return _occlusion;
        }

        /**
         * @brief Sets the environment factor for this Entity in the given environment.
         *
         * @param environment The environment ID.
         * @param factor The environment factor.
         */
        void SetEnvironmentFactor(AmEnvironmentID environment, AmReal32 factor);

        /**
         * @brief Gets the environment factor of this Entity for the given environment.
         *
         * @param environment The environment ID.
         *
         * @return The environment factor.
         */
        [[nodiscard]] AmReal32 GetEnvironmentFactor(AmEnvironmentID environment);

        /**
         * @brief Get the list of environments where this Entity belongs or has visited.
         *
         * @return The list of environments where this Entity belongs or has visited.
         */
        [[nodiscard]] AM_INLINE const std::unordered_map<AmEnvironmentID, AmReal32>& GetEnvironments() const
        {
            return _environmentFactors;
        }

        /**
         * @brief Sets the room this Entity belongs to.
         *
         * The Engine only reads this room when the game is tracking rooms. Otherwise, the room is
         * computed from the Entity location and the shapes of the registered rooms.
         *
         * @param room The room of this Entity.
         */
        AM_INLINE void SetRoom(const Room& room)
        {
            _room = room;
            _roomId = room.GetId();
        }

        /**
         * @brief Gets the room this Entity belongs to.
         *
         * @return The room of this Entity. May be invalid if the game is not tracking rooms, or if the room was
         * removed since it was set: rooms are pooled, so the handle alone could now name another room.
         */
        [[nodiscard]] AM_INLINE Room GetRoom() const
        {
            return _room.Valid() && _room.GetId() == _roomId ? _room : Room();
        }

        /**
         * @brief Brings this state back to what a new Entity has, so a pooled state can be reused.
         *
         * Keeps the sounds being played on this Entity and the position in the Engine lists.
         */
        void Reset();

        /**
         * @brief Makes this state a copy of @p other for the audio thread, without its place in the engine's lists.
         *
         * @param[in] other The state to copy. When it is @c nullptr, this state becomes invalid.
         */
        void CopyFrom(const EntityInternalState* other);

        /**
         * @brief Whether handles to this state are valid: it is one of the engine's, or a copy of one.
         */
        [[nodiscard]] AM_INLINE bool IsAlive() const
        {
            return _id != kAmInvalidObjectId && (_isCopy || node.in_list());
        }

        /**
         * @brief Updates the velocity and the inverse matrix of this Entity.
         *
         * The Engine calls this method automatically on
         * each frame update.
         *
         * @param[in] deltaTime The time elapsed since the last frame, in milliseconds.
         */
        void Update(AmTime deltaTime);

        /**
         * @brief Measures the velocity from the next location on, and not from the last one.
         */
        AM_INLINE void RestartMotion()
        {
            _motion.Restart();
        }

        ChannelList& GetPlayingSoundList()
        {
            return _playingSoundList;
        }

        [[nodiscard]] const ChannelList& GetPlayingSoundList() const
        {
            return _playingSoundList;
        }

        /**
         * @brief Checks if environment factors need recalculation.
         *
         * @return true if any environment factor cache is dirty.
         */
        [[nodiscard]] AM_INLINE bool AreEnvironmentFactorsDirty() const
        {
            return _environmentFactorsDirty;
        }

        /**
         * @brief Marks environment factor cache as clean.
         */
        AM_INLINE void MarkEnvironmentFactorsClean()
        {
            _environmentFactorsDirty = false;
        }

        /**
         * @brief Invalidates all cached environment factors.
         */
        AM_INLINE void InvalidateEnvironmentFactors()
        {
            _environmentFactorsDirty = true;
        }

        /**
         * @brief Checks if an environment's cached version is current.
         *
         * @param[in] id The environment ID.
         * @param[in] version The environment's current version.
         *
         * @return true if the cached version matches the current version.
         */
        [[nodiscard]] bool IsEnvironmentVersionCurrent(AmEnvironmentID id, AmUInt32 version) const
        {
            auto it = _environmentVersions.find(id);
            return it != _environmentVersions.end() && it->second == version;
        }

        /**
         * @brief Updates the cached version for an environment.
         *
         * @param[in] id The environment ID.
         * @param[in] version The new version to cache.
         */
        void UpdateEnvironmentVersion(AmEnvironmentID id, AmUInt32 version)
        {
            _environmentVersions[id] = version;
        }

        fplutil::intrusive_list_node node;

    private:
        AmEntityID _id;
        bool _isCopy = false;

        MotionTracker _motion;

        AmVector3 _location;
        Orientation _orientation;

        AmMatrix4 _inverseMatrix;

        AmReal32 _obstruction;
        AmReal32 _occlusion;

        AmReal32 _directivity;
        AmReal32 _directivitySharpness;

        std::unordered_map<AmEnvironmentID, AmReal32> _environmentFactors;

        Room _room;
        AmRoomID _roomId;

        // Cache invalidation for environment factors
        bool _environmentFactorsDirty;
        std::unordered_map<AmEnvironmentID, AmUInt32> _environmentVersions;

        // Keeps track of how many sounds are being played on this entity.
        ChannelList _playingSoundList;
    };
} // namespace SparkyStudios::Audio::Amplitude

#endif // _AM_IMPLEMENTATION_CORE_ENTITY_INTERNAL_STATE_H
