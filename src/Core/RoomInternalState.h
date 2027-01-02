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

#ifndef _AM_IMPLEMENTATION_CORE_ROOM_INTERNAL_STATE_H
#define _AM_IMPLEMENTATION_CORE_ROOM_INTERNAL_STATE_H

#include <algorithm>

#include <SparkyStudios/Audio/Amplitude/Core/Common.h>
#include <SparkyStudios/Audio/Amplitude/Math/Orientation.h>
#include <SparkyStudios/Audio/Amplitude/Math/Shape.h>

#include <Core/Playback/ChannelInternalState.h>
#include <Utils/intrusive_list.h>

namespace SparkyStudios::Audio::Amplitude
{
    class RoomReflectionsProperties
    {
    public:
        RoomReflectionsProperties()
            : _shape(0.0f, 0.0f, 0.0f)
            , _cutOffFrequency(0.0f)
            , _coefficients{ 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f }
            , _gain(0)
        {}

        [[nodiscard]] const AmVector3& GetRoomLocation() const
        {
            return _shape.GetLocation();
        }

        AM_INLINE void SetRoomLocation(const AmVector3& location)
        {
            _shape.SetLocation(location);
        }

        [[nodiscard]] const Orientation& GetRoomOrientation() const
        {
            return _shape.GetOrientation();
        }

        AM_INLINE void SetRoomOrientation(const Orientation& orientation)
        {
            _shape.SetOrientation(orientation);
        }

        [[nodiscard]] AM_INLINE AmVector3 GetRoomDirection() const
        {
            return _shape.GetOrientation().GetForward();
        }

        [[nodiscard]] AM_INLINE AmVector3 GetRoomUp() const
        {
            return _shape.GetOrientation().GetUp();
        }

        [[nodiscard]] AM_INLINE AmReal32 GetRoomWidth() const
        {
            return _shape.GetWidth();
        }

        [[nodiscard]] AM_INLINE AmReal32 GetRoomDepth() const
        {
            return _shape.GetDepth();
        }

        [[nodiscard]] AM_INLINE AmReal32 GetRoomHeight() const
        {
            return _shape.GetHeight();
        }

        [[nodiscard]] AM_INLINE const BoxShape& GetRoomShape() const
        {
            return _shape;
        }

        [[nodiscard]] AM_INLINE BoxShape& GetRoomShape()
        {
            return _shape;
        }

        AM_INLINE void SetRoomShape(const BoxShape& shape)
        {
            _shape = shape;
        }

        [[nodiscard]] AM_INLINE AmReal32 GetCutOffFrequency() const
        {
            return _cutOffFrequency;
        }

        AM_INLINE void SetCutOffFrequency(AmReal32 frequency)
        {
            _cutOffFrequency = frequency;
        }

        [[nodiscard]] AM_INLINE AmReal32* GetCoefficients()
        {
            return _coefficients;
        }

        AM_INLINE const AmReal32* GetCoefficients() const
        {
            return _coefficients;
        }

        [[nodiscard]] AM_INLINE AmReal32 GetGain() const
        {
            return _gain;
        }

        AM_INLINE void SetGain(AmReal32 gain)
        {
            _gain = gain;
        }

    private:
        BoxShape _shape;
        AmReal32 _cutOffFrequency;
        AmReal32 _coefficients[6];
        AmReal32 _gain;
    };

    class RoomInternalState
    {
        friend class Room;

    public:
        RoomInternalState()
            : _id(kAmInvalidObjectId)
            , _reflectionsProperties()
            , _needUpdate(false)
            , _playingSoundList(&ChannelInternalState::room_node)
        {
            for (AmSize i = 0; i < kAmRoomSurfaceCount; i++)
                _materials[i] = RoomWallMaterial(eRoomWallMaterialType_Transparent);
        }

        /**
         * @brief Brings this room back to what a new one has, so a pooled state can be reused.
         *
         * Keeps the sounds being played in this room and the position in the Engine lists.
         */
        void Reset()
        {
            _id = kAmInvalidObjectId;
            _reflectionsProperties = RoomReflectionsProperties();
            _needUpdate = false;

            for (AmSize i = 0; i < kAmRoomSurfaceCount; i++)
                _materials[i] = RoomWallMaterial(eRoomWallMaterialType_Transparent);
        }

        /**
         * @brief Makes this state a copy of @p other for the audio thread, without its place in the engine's lists.
         *
         * @param[in] other The state to copy. When it is @c nullptr, this state becomes invalid.
         */
        void CopyFrom(const RoomInternalState* other)
        {
            _isCopy = true;

            if (other == nullptr)
            {
                _id = kAmInvalidObjectId;
                return;
            }

            _id = other->_id;
            _reflectionsProperties = other->_reflectionsProperties;
            _needUpdate = other->_needUpdate;
            std::copy_n(other->_materials, kAmRoomSurfaceCount, _materials);
        }

        /**
         * @brief Whether handles to this state are valid: it is one of the engine's, or a copy of one.
         */
        [[nodiscard]] AM_INLINE bool IsAlive() const
        {
            return _id != kAmInvalidObjectId && (_isCopy || node.in_list());
        }

        /**
         * @brief Gets the ID of this room.
         *
         * @return The room ID.
         */
        [[nodiscard]] AM_INLINE AmRoomID GetId() const
        {
            return _id;
        }

        /**
         * @brief Sets the ID of this room.
         *
         * @param id The room ID.
         */
        AM_INLINE void SetId(AmRoomID id)
        {
            _id = id;
        }

        /**
         * @brief Sets the location of this room.
         *
         * @param location The new location.
         */
        AM_INLINE void SetLocation(const AmVector3& location)
        {
            _reflectionsProperties.SetRoomLocation(location);
            _needUpdate = true;
        }

        /**
         * @brief Gets the current location of this Environment.
         *
         * @return The current location of this Environment.
         */
        [[nodiscard]] AM_INLINE const AmVector3& GetLocation() const
        {
            return _reflectionsProperties.GetRoomLocation();
        }

        /**
         * @brief Sets the orientation of this Environment.
         *
         * @param orientation The new orientation.
         */
        AM_INLINE void SetOrientation(const Orientation& orientation)
        {
            _reflectionsProperties.SetRoomOrientation(orientation);
            _needUpdate = true;
        }

        /**
         * @brief Gets the orientation of this Environment.
         *
         * @return The current orientation of this Environment.
         */
        [[nodiscard]] AM_INLINE const Orientation& GetOrientation() const
        {
            return _reflectionsProperties.GetRoomOrientation();
        }

        /**
         * @brief Get the direction vector of the Environment.
         *
         * @return The direction vector.
         */
        [[nodiscard]] AM_INLINE AmVector3 GetDirection() const
        {
            return _reflectionsProperties.GetRoomDirection();
        }

        /**
         * @brief Get the up vector of the Environment.
         *
         * @return The up vector.
         */
        [[nodiscard]] AM_INLINE AmVector3 GetUp() const
        {
            return _reflectionsProperties.GetRoomUp();
        }

        /**
         * @brief Sets the shape of this room.
         *
         * @param shape The new shape.
         */
        AM_INLINE void SetShape(const BoxShape& shape)
        {
            _reflectionsProperties.SetRoomShape(shape);
            _needUpdate = true;
        }

        /**
         * @brief Gets the shape of this room.
         *
         * @return The current shape.
         */
        [[nodiscard]] AM_INLINE const BoxShape& GetShape() const
        {
            return _reflectionsProperties.GetRoomShape();
        }

        /**
         * @brief Gets the shape of this room.
         *
         * @return The current shape.
         */
        [[nodiscard]] AM_INLINE BoxShape& GetShape()
        {
            return _reflectionsProperties.GetRoomShape();
        }

        AM_INLINE void SetWallMaterial(eRoomWall wall, const RoomWallMaterial& material)
        {
            _materials[static_cast<AmSize>(wall)] = material;
            _needUpdate = true;
        }

        [[nodiscard]] AM_INLINE const RoomWallMaterial& GetWallMaterial(eRoomWall wall) const
        {
            return _materials[static_cast<AmSize>(wall)];
        }

        [[nodiscard]] AM_INLINE AmVector3 GetDimensions() const
        {
            return { _reflectionsProperties.GetRoomWidth(), _reflectionsProperties.GetRoomDepth(), _reflectionsProperties.GetRoomHeight() };
        }

        AM_INLINE void SetDimensions(const AmVector3& dimensions)
        {
            auto& shape = _reflectionsProperties.GetRoomShape();
            shape.SetHalfWidth(dimensions.x * 0.5f);
            shape.SetHalfHeight(dimensions.z * 0.5f);
            shape.SetHalfDepth(dimensions.y * 0.5f);
            _needUpdate = true;
        }

        /**
         * @brief Sets the cut-off frequency of this room.
         *
         * @param frequency The new cut-off frequency.
         */
        AM_INLINE void SetCutOffFrequency(AmReal32 frequency)
        {
            _reflectionsProperties.SetCutOffFrequency(frequency);
            _needUpdate = true;
        }

        /**
         * @brief Gets the cut-off frequency of this room.
         *
         * @return The current cut-off frequency.
         */
        [[nodiscard]] AM_INLINE AmReal32 GetCutOffFrequency() const
        {
            return _reflectionsProperties.GetCutOffFrequency();
        }

        [[nodiscard]] AM_INLINE AmReal32 GetVolume() const
        {
            const auto& dimensions = GetDimensions();
            return dimensions.x * dimensions.y * dimensions.z;
        }

        [[nodiscard]] AM_INLINE AmReal32 GetSurfaceArea(eRoomWall wall) const
        {
            const auto& dimensions = GetDimensions();

            switch (wall)
            {
            case eRoomWall_Front:
            case eRoomWall_Back:
                return dimensions.x * dimensions.z;
            case eRoomWall_Left:
            case eRoomWall_Right:
                return dimensions.y * dimensions.z;
            case eRoomWall_Top:
            case eRoomWall_Bottom:
                return dimensions.x * dimensions.y;
            default:
                return 0.0f;
            }
        }

        [[nodiscard]] AM_INLINE AmReal32* GetCoefficients()
        {
            return _reflectionsProperties.GetCoefficients();
        }

        [[nodiscard]] const AmReal32* GetCoefficients() const
        {
            return _reflectionsProperties.GetCoefficients();
        }

        [[nodiscard]] AM_INLINE AmReal32 GetGain() const
        {
            return _reflectionsProperties.GetGain();
        }

        AM_INLINE void SetGain(AmReal32 gain)
        {
            _reflectionsProperties.SetGain(gain);
            _needUpdate = true;
        }

        /**
         * @brief Updates the reflection properties of this room.
         *
         * @note The Engine calls this method automatically on each frame update.
         *
         * @param[in] deltaTime The time elapsed since the last frame, in milliseconds.
         */
        void Update(AmTime deltaTime);

        [[nodiscard]] AM_INLINE bool NeedsUpdate() const
        {
            return _needUpdate;
        }

        ChannelList& GetPlayingSoundList()
        {
            return _playingSoundList;
        }

        [[nodiscard]] const ChannelList& GetPlayingSoundList() const
        {
            return _playingSoundList;
        }

        fplutil::intrusive_list_node node;

    private:
        AmRoomID _id;
        bool _isCopy = false;

        RoomWallMaterial _materials[kAmRoomSurfaceCount];
        RoomReflectionsProperties _reflectionsProperties;

        bool _needUpdate;

        ChannelList _playingSoundList;
    };
} // namespace SparkyStudios::Audio::Amplitude

#endif // _AM_IMPLEMENTATION_CORE_ROOM_INTERNAL_STATE_H
