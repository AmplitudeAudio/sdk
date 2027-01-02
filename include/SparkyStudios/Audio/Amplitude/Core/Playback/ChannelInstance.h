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

#ifndef _AM_CORE_PLAYBACK_CHANNEL_INSTANCE_H
#define _AM_CORE_PLAYBACK_CHANNEL_INSTANCE_H

#include <SparkyStudios/Audio/Amplitude/Core/Common.h>
#include <SparkyStudios/Audio/Amplitude/Core/Room.h>
#include <SparkyStudios/Audio/Amplitude/Math/Orientation.h>

namespace SparkyStudios::Audio::Amplitude
{
    class ChannelInstanceInternalState;

    /**
     * @brief Defines how channel instances share audio data.
     *
     * This determines the playback behavior when a channel has multiple position instances.
     *
     * @ingroup engine
     */
    enum eChannelInstanceMode : AmUInt8
    {
        /**
         * @brief All instances share the same playback cursor.
         *
         * Sound is perceived from multiple points with weighted-blend attenuation.
         * Use this mode for continuous, ambient sounds that should be perceived as
         * coming from multiple locations simultaneously.
         *
         * @par Example
         * A river heard from multiple points along its path.
         */
        eChannelInstanceMode_Blended = 0,

        /**
         * @brief Instances share decoded audio data but have independent cursors.
         *
         * Each instance plays the same sound but with independent timing.
         * Use this mode for sounds that should play independently at different locations,
         * with natural variation in their timing.
         *
         * @par Example
         * Multiple torches with the same fire sound but unsynchronized.
         */
        eChannelInstanceMode_Separate = 1,
    };

    /**
     * @brief Represents a single position instance within a multi-position channel.
     *
     * A @c ChannelInstance stores per-position spatialization data including world location,
     * per-instance room/environment associations, and instance-specific attenuation weights.
     *
     * Channel instances enable a single sound channel to emit from multiple world positions
     * simultaneously, similar to instanced rendering in graphics where one mesh is rendered
     * at multiple transforms.
     *
     * @note The @c ChannelInstance class is a lightweight wrapper around the internal
     * @c ChannelInstanceInternalState class.
     *
     * @see Channel::AddInstance
     * @see eChannelInstanceMode
     *
     * @ingroup engine
     */
    class AM_API_PUBLIC ChannelInstance
    {
    public:
        /**
         * @brief Creates an uninitialized channel instance.
         *
         * @note An uninitialized channel instance cannot have its data set or queried.
         */
        ChannelInstance();

        /**
         * @brief Creates a wrapper instance over the provided state.
         *
         * @param[in] state The internal state to wrap.
         *
         * @warning This constructor is for internal usage only.
         */
        explicit ChannelInstance(ChannelInstanceInternalState* state);

        /**
         * @brief Uninitializes this channel instance.
         *
         * @note This does not remove the instance from its parent channel, it just
         * removes this reference to the internal state.
         *
         * @note To completely remove the instance, use the @c Channel::RemoveInstance method.
         */
        void Clear();

        /**
         * @brief Checks whether this channel instance has been initialized.
         *
         * Calling the other methods of a channel instance that is not valid is safe: setters do nothing, and getters return
         * default values.
         *
         * @return @c true if this instance has been initialized with a valid state, @c false otherwise.
         */
        [[nodiscard]] bool Valid() const;

        /**
         * @brief Gets the unique ID of this instance within its parent channel.
         *
         * @return The instance's unique ID.
         */
        [[nodiscard]] AmChannelInstanceID GetId() const;

        /**
         * @brief Gets the world location of this instance.
         *
         * @return The world-space position of this instance.
         */
        [[nodiscard]] const AmVector3& GetLocation() const;

        /**
         * @brief Sets the world location of this instance.
         *
         * @param[in] location The new world-space position.
         */
        void SetLocation(const AmVector3& location) const;

        /**
         * @brief Gets the orientation of this instance.
         *
         * Until an orientation is set with @c SetOrientation, this is the orientation of the entity
         * the channel is played on, or a zero orientation when the channel has no entity.
         *
         * @return The orientation used to render this instance.
         */
        [[nodiscard]] const Orientation& GetOrientation() const;

        /**
         * @brief Sets the orientation of this instance.
         *
         * The orientation is used by the orientation-based parts of the rendering, such as the cone,
         * box and capsule attenuation shapes and the directivity applied by occlusion. In
         * @c eChannelInstanceMode_Blended mode, only instances with an orientation set use it.
         *
         * @param[in] orientation The new world-space orientation.
         */
        void SetOrientation(const Orientation& orientation) const;

        /**
         * @brief Makes this instance follow the orientation of the channel's entity again.
         */
        void ResetOrientation() const;

        /**
         * @brief Gets the direction vector of this instance.
         *
         * @return The forward vector of the instance's orientation.
         */
        [[nodiscard]] AmVector3 GetDirection() const;

        /**
         * @brief Gets the up vector of this instance.
         *
         * @return The up vector of the instance's orientation.
         */
        [[nodiscard]] AmVector3 GetUp() const;

        /**
         * @brief Gets the obstruction applied to this instance.
         *
         * Until an obstruction is set with @c SetObstruction, this is the obstruction of the entity the channel is
         * played on, or 0 when the channel has no entity.
         *
         * @return The obstruction amount.
         */
        [[nodiscard]] AmReal32 GetObstruction() const;

        /**
         * @brief Sets the obstruction of this instance.
         *
         * Once set, the instance is obstructed by this value only: the obstruction of the entity no longer applies
         * to it. This lets each position of a multi-position channel have its own line of sight to the listener.
         *
         * In @c eChannelInstanceMode_Separate mode, each instance is processed on its own with its obstruction.
         * In @c eChannelInstanceMode_Blended mode, the instances are one sound: the obstruction applied is the
         * average of the instances' obstructions, weighted by how much each one contributes to what the listener
         * hears, which is its weight scaled by the attenuation at its distance to the listener. An instance without
         * an obstruction of its own counts with the entity's.
         *
         * @param[in] obstruction The obstruction amount.
         *
         * @see Entity::SetObstruction
         */
        void SetObstruction(AmReal32 obstruction) const;

        /**
         * @brief Makes this instance follow the obstruction of the channel's entity again.
         */
        void ResetObstruction() const;

        /**
         * @brief Gets the occlusion applied to this instance.
         *
         * Until an occlusion is set with @c SetOcclusion, this is the occlusion of the entity the channel is
         * played on, or 0 when the channel has no entity.
         *
         * @return The occlusion amount.
         */
        [[nodiscard]] AmReal32 GetOcclusion() const;

        /**
         * @brief Sets the occlusion of this instance.
         *
         * It follows the same rules as @c SetObstruction: once set, the entity's occlusion no longer applies to
         * the instance, and in @c eChannelInstanceMode_Blended mode the occlusions of the instances are averaged,
         * weighted by their contribution to what the listener hears.
         *
         * @param[in] occlusion The occlusion amount.
         *
         * @see Entity::SetOcclusion
         */
        void SetOcclusion(AmReal32 occlusion) const;

        /**
         * @brief Makes this instance follow the occlusion of the channel's entity again.
         */
        void ResetOcclusion() const;

        /**
         * @brief Gets the room associated with this instance.
         *
         * The room is used for per-instance environmental effects such as
         * early reflections and reverberation.
         *
         * @return The room associated with this instance, or an uninitialized Room if none.
         */
        [[nodiscard]] Room GetRoom() const;

        /**
         * @brief Sets the room associated with this instance.
         *
         * Setting a room enables per-instance environmental effects. Each instance
         * can be in a different room, allowing for spatially-accurate reverb and reflections.
         *
         * @param[in] room The room to associate with this instance.
         */
        void SetRoom(const Room& room) const;

        /**
         * @brief Makes this instance get its room from the Engine again.
         *
         * An instance whose room was set with @c SetRoom keeps it. After this call, the instance is given the
         * room of its entity when the game tracks rooms, or the room it is in otherwise, from the next frame.
         */
        void ResetRoom() const;

        /**
         * @brief Gets the attenuation weight for blended mode.
         *
         * The weight determines how much this instance contributes to the final
         * blended output. Higher weights result in more contribution from this instance.
         *
         * @note This value is primarily used in @c eChannelInstanceMode_Blended mode.
         * In @c eChannelInstanceMode_Separate mode, each instance plays independently.
         *
         * @return The weight value (default is 1.0).
         */
        [[nodiscard]] AmReal32 GetWeight() const;

        /**
         * @brief Sets the attenuation weight for blended mode.
         *
         * @param[in] weight The weight (0.0 to any positive value). Values are clamped to be non-negative.
         * Higher values result in more contribution from this instance.
         *
         * @note This value is primarily used in @c eChannelInstanceMode_Blended mode.
         */
        void SetWeight(AmReal32 weight) const;

        /**
         * @brief Gets the internal state of the channel instance.
         *
         * @return The internal state.
         *
         * @warning This method is for internal usage only.
         */
        [[nodiscard]] ChannelInstanceInternalState* GetState() const;

    private:
        /**
         * @brief The internal state of the channel instance.
         *
         * @internal
         */
        ChannelInstanceInternalState* _state;

        /**
         * @brief The instance id captured when this handle was created.
         *
         * @internal
         */
        AmChannelInstanceID _id;

        /**
         * @brief The state generation captured when this handle was created.
         *
         * Used together with @c _id to detect that the state has been recycled
         * by the memory pool after the instance was removed.
         *
         * @internal
         */
        AmUInt64 _generation;
    };
} // namespace SparkyStudios::Audio::Amplitude

#endif // _AM_CORE_PLAYBACK_CHANNEL_INSTANCE_H
