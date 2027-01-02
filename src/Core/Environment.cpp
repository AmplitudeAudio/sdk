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

#include <SparkyStudios/Audio/Amplitude/Core/Environment.h>

#include <Core/EngineInternalState.h>
#include <Core/EnvironmentInternalState.h>

namespace SparkyStudios::Audio::Amplitude
{
    // Built at load: the audio thread reads them.
    static const Orientation kDefaultOrientation = Orientation::Zero();

    Environment::Environment()
        : _state(nullptr)
    {}

    Environment::Environment(EnvironmentInternalState* state)
        : _state(state)
    {}

    void Environment::Clear()
    {
        _state = nullptr;
    }

    bool Environment::Valid() const
    {
        return _state != nullptr && _state->GetId() != kAmInvalidObjectId && _state->node.in_list();
    }

    AmEnvironmentID Environment::GetId() const
    {
        return _state != nullptr ? _state->GetId() : kAmInvalidObjectId;
    }

    void Environment::SetLocation(const AmVector3& location) const
    {
        if (!Valid())
            return;

        _state->SetLocation(location);
    }

    const AmVector3& Environment::GetLocation() const
    {
        return Valid() ? _state->GetLocation() : kVector3Zero;
    }

    void Environment::SetOrientation(const Orientation& orientation) const
    {
        if (!Valid())
            return;

        _state->SetOrientation(orientation);
    }

    const Orientation& Environment::GetOrientation() const
    {
        return Valid() ? _state->GetOrientation() : kDefaultOrientation;
    }

    AmVector3 Environment::GetDirection() const
    {
        return Valid() ? _state->GetDirection() : kVector3Zero;
    }

    AmVector3 Environment::GetUp() const
    {
        return Valid() ? _state->GetUp() : kVector3Zero;
    }

    AmReal32 Environment::GetFactor(const AmVector3& location) const
    {
        return Valid() ? _state->GetFactor(location) : 0.0f;
    }

    AmReal32 Environment::GetFactor(const Entity& entity) const
    {
        return Valid() ? _state->GetFactor(entity) : 0.0f;
    }

    void Environment::SetEffect(AmEffectID effect) const
    {
        if (!Valid())
            return;

        _state->SetEffect(effect);
    }

    void Environment::SetEffect(const std::string& effect) const
    {
        if (!Valid())
            return;

        _state->SetEffect(effect);
    }

    void Environment::SetEffect(const Effect* effect) const
    {
        if (!Valid())
            return;

        _state->SetEffect(effect);
    }

    const Effect* Environment::GetEffect() const
    {
        return Valid() ? _state->GetEffect() : nullptr;
    }

    void Environment::SetZone(std::shared_ptr<Zone> zone) const
    {
        if (!Valid())
            return;

        _state->SetZone(zone);
    }

    std::shared_ptr<Zone> Environment::GetZone() const
    {
        return Valid() ? _state->GetZone() : nullptr;
    }

    EnvironmentInternalState* Environment::GetState() const
    {
        return _state;
    }

    void Environment::Update(AmTime deltaTime) const
    {
        if (!Valid())
            return;

        _state->Update(deltaTime);
    }
} // namespace SparkyStudios::Audio::Amplitude
