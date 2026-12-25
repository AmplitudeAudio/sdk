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

#include <SparkyStudios/Audio/Amplitude/Core/Room.h>

#include <Core/EngineInternalState.h>
#include <Core/RoomInternalState.h>

namespace SparkyStudios::Audio::Amplitude
{
    // Built at load: the audio thread reads them.
    static const Orientation kDefaultOrientation = Orientation::Zero();
    static const BoxShape kDefaultShape(0.0f, 0.0f, 0.0f);
    static const RoomWallMaterial kDefaultMaterial{};

    bool RoomWallMaterial::operator==(const RoomWallMaterial& other) const
    {
        return std::memcmp(&m_absorptionCoefficients, &other.m_absorptionCoefficients, sizeof(AmReal32) * 9) == 0;
    }

    bool RoomWallMaterial::operator!=(const RoomWallMaterial& other) const
    {
        return !(*this == other);
    }

    Room::Room()
        : _state(nullptr)
    {}

    Room::Room(RoomInternalState* state)
        : _state(state)
    {}

    void Room::Clear()
    {
        _state = nullptr;
    }

    bool Room::Valid() const
    {
        return _state != nullptr && _state->IsAlive();
    }

    AmRoomID Room::GetId() const
    {
        return _state != nullptr ? _state->GetId() : kAmInvalidObjectId;
    }

    void Room::SetLocation(const AmVector3& location) const
    {
        if (!Valid())
            return;

        _state->SetLocation(location);
    }

    const AmVector3& Room::GetLocation() const
    {
        return Valid() ? _state->GetLocation() : kVector3Zero;
    }

    void Room::SetOrientation(const Orientation& orientation) const
    {
        if (!Valid())
            return;

        _state->SetOrientation(orientation);
    }

    const Orientation& Room::GetOrientation() const
    {
        return Valid() ? _state->GetOrientation() : kDefaultOrientation;
    }

    AmVector3 Room::GetDirection() const
    {
        return Valid() ? _state->GetDirection() : kVector3Zero;
    }

    AmVector3 Room::GetUp() const
    {
        return Valid() ? _state->GetUp() : kVector3Zero;
    }

    void Room::SetDimensions(AmVector3 dimensions) const
    {
        if (!Valid())
            return;

        _state->SetDimensions(dimensions);
    }

    void Room::SetShape(const BoxShape& shape) const
    {
        if (!Valid())
            return;

        _state->SetShape(shape);
    }

    const BoxShape& Room::GetShape() const
    {
        return Valid() ? _state->GetShape() : kDefaultShape;
    }

    void Room::SetWallMaterial(eRoomWall wall, const RoomWallMaterial& material) const
    {
        if (!Valid())
            return;

        _state->SetWallMaterial(wall, material);
    }

    void Room::SetAllWallMaterials(const RoomWallMaterial& material) const
    {
        if (!Valid())
            return;

        _state->SetWallMaterial(eRoomWall_Left, material);
        _state->SetWallMaterial(eRoomWall_Right, material);
        _state->SetWallMaterial(eRoomWall_Floor, material);
        _state->SetWallMaterial(eRoomWall_Ceiling, material);
        _state->SetWallMaterial(eRoomWall_Front, material);
        _state->SetWallMaterial(eRoomWall_Back, material);
    }

    void Room::SetWallMaterials(
        const RoomWallMaterial& leftWallMaterial,
        const RoomWallMaterial& rightWallMaterial,
        const RoomWallMaterial& floorMaterial,
        const RoomWallMaterial& ceilingMaterial,
        const RoomWallMaterial& frontWallMaterial,
        const RoomWallMaterial& backWallMaterial) const
    {
        if (!Valid())
            return;

        _state->SetWallMaterial(eRoomWall_Left, leftWallMaterial);
        _state->SetWallMaterial(eRoomWall_Right, rightWallMaterial);
        _state->SetWallMaterial(eRoomWall_Floor, floorMaterial);
        _state->SetWallMaterial(eRoomWall_Ceiling, ceilingMaterial);
        _state->SetWallMaterial(eRoomWall_Front, frontWallMaterial);
        _state->SetWallMaterial(eRoomWall_Back, backWallMaterial);
    }

    const RoomWallMaterial& Room::GetWallMaterial(eRoomWall wall) const
    {
        return Valid() ? _state->GetWallMaterial(wall) : kDefaultMaterial;
    }

    void Room::SetGain(AmReal32 gain) const
    {
        if (!Valid())
            return;

        _state->SetGain(gain);
    }

    AmReal32 Room::GetGain() const
    {
        return Valid() ? _state->GetGain() : 0.0f;
    }

    AmReal32 Room::GetVolume() const
    {
        return Valid() ? _state->GetVolume() : 0.0f;
    }

    AmVector3 Room::GetDimensions() const
    {
        return Valid() ? _state->GetDimensions() : kVector3Zero;
    }

    AmReal32 Room::GetSurfaceArea(eRoomWall wall) const
    {
        return Valid() ? _state->GetSurfaceArea(wall) : 0.0f;
    }

    void Room::Update(AmTime deltaTime) const
    {
        if (!Valid())
            return;

        _state->Update(deltaTime);
    }

    RoomInternalState* Room::GetState() const
    {
        return _state;
    }
} // namespace SparkyStudios::Audio::Amplitude
