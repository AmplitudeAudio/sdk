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

#include <SparkyStudios/Audio/Amplitude/Core/Entity.h>

#include <Core/EntityInternalState.h>

namespace SparkyStudios::Audio::Amplitude
{
    // Built at load: the audio thread reads them.
    static const Orientation kDefaultOrientation = Orientation::Zero();
    static const std::unordered_map<AmEnvironmentID, AmReal32> kNoEnvironments{};

    Entity::Entity()
        : _state(nullptr)
    {}

    Entity::Entity(EntityInternalState* state)
        : _state(state)
    {}

    void Entity::Clear()
    {
        _state = nullptr;
    }

    bool Entity::Valid() const
    {
        return _state != nullptr && _state->IsAlive();
    }

    AmEntityID Entity::GetId() const
    {
        return _state != nullptr ? _state->GetId() : kAmInvalidObjectId;
    }

    const AmVector3& Entity::GetVelocity() const
    {
        return Valid() ? _state->GetVelocity() : kVector3Zero;
    }

    void Entity::SetLocation(const AmVector3& location) const
    {
        if (!Valid())
            return;

        _state->SetLocation(location);
    }

    const AmVector3& Entity::GetLocation() const
    {
        return Valid() ? _state->GetLocation() : kVector3Zero;
    }

    void Entity::SetOrientation(const Orientation& orientation) const
    {
        if (!Valid())
            return;

        _state->SetOrientation(orientation);
    }

    AmVector3 Entity::GetDirection() const
    {
        return Valid() ? _state->GetDirection() : kVector3Zero;
    }

    AmVector3 Entity::GetUp() const
    {
        return Valid() ? _state->GetUp() : kVector3Zero;
    }

    const Orientation& Entity::GetOrientation() const
    {
        return Valid() ? _state->GetOrientation() : kDefaultOrientation;
    }

    void Entity::Update(AmTime deltaTime) const
    {
        if (!Valid())
            return;

        _state->Update(deltaTime);
    }

    void Entity::SetObstruction(AmReal32 obstruction) const
    {
        if (!Valid())
            return;

        _state->SetObstruction(obstruction);
    }

    void Entity::SetOcclusion(AmReal32 occlusion) const
    {
        if (!Valid())
            return;

        _state->SetOcclusion(occlusion);
    }

    void Entity::SetDirectivity(AmReal32 directivity, AmReal32 sharpness) const
    {
        if (!Valid())
            return;

        _state->SetDirectivity(directivity, sharpness);
    }

    AmReal32 Entity::GetObstruction() const
    {
        return Valid() ? _state->GetObstruction() : 0.0f;
    }

    AmReal32 Entity::GetOcclusion() const
    {
        return Valid() ? _state->GetOcclusion() : 0.0f;
    }

    AmReal32 Entity::GetDirectivity() const
    {
        return Valid() ? _state->GetDirectivity() : 0.0f;
    }

    AmReal32 Entity::GetDirectivitySharpness() const
    {
        return Valid() ? _state->GetDirectivitySharpness() : 0.0f;
    }

    void Entity::SetEnvironmentFactor(AmEnvironmentID environment, AmReal32 factor) const
    {
        if (!Valid())
            return;

        _state->SetEnvironmentFactor(environment, factor);
    }

    AmReal32 Entity::GetEnvironmentFactor(AmEnvironmentID environment) const
    {
        return Valid() ? _state->GetEnvironmentFactor(environment) : 0.0f;
    }

    const std::unordered_map<AmEnvironmentID, AmReal32>& Entity::GetEnvironments() const
    {
        return Valid() ? _state->GetEnvironments() : kNoEnvironments;
    }

    void Entity::SetRoom(const Room& room) const
    {
        if (!Valid())
            return;

        _state->SetRoom(room);
    }

    Room Entity::GetRoom() const
    {
        return Valid() ? _state->GetRoom() : Room();
    }

    AmUInt64 Entity::GetActiveChannelCount() const
    {
        return Valid() ? _state->GetPlayingSoundList().size() : 0;
    }

    EntityInternalState* Entity::GetState() const
    {
        return _state;
    }
} // namespace SparkyStudios::Audio::Amplitude
