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

#include <SparkyStudios/Audio/Amplitude/Core/Common.h>

#include <SparkyStudios/Audio/Amplitude/Core/Listener.h>

#include <Core/ListenerInternalState.h>

namespace SparkyStudios::Audio::Amplitude
{
    Listener::Listener()
        : _state(nullptr)
    {}

    Listener::Listener(ListenerInternalState* state)
        : _state(state)
    {}

    void Listener::Clear()
    {
        _state = nullptr;
    }

    bool Listener::Valid() const
    {
        return _state != nullptr && _state->IsAlive();
    }

    AmListenerID Listener::GetId() const
    {
        return _state != nullptr ? _state->GetId() : kAmInvalidObjectId;
    }

    const AmVector3& Listener::GetVelocity() const
    {
        return Valid() ? _state->GetVelocity() : kVector3Zero;
    }

    void Listener::SetOrientation(const Orientation& orientation) const
    {
        if (!Valid())
            return;

        _state->SetOrientation(orientation);
    }

    Orientation Listener::GetOrientation() const
    {
        return Valid() ? _state->GetOrientation() : Orientation::Zero();
    }

    void Listener::SetDirectivity(AmReal32 directivity, AmReal32 sharpness) const
    {
        if (!Valid())
            return;

        _state->SetDirectivity(directivity, sharpness);
    }

    AmReal32 Listener::GetDirectivity() const
    {
        return Valid() ? _state->GetDirectivity() : 0.0f;
    }

    AmReal32 Listener::GetDirectivitySharpness() const
    {
        return Valid() ? _state->GetDirectivitySharpness() : 0.0f;
    }

    const AmMatrix4& Listener::GetInverseMatrix() const
    {
        return Valid() ? _state->GetInverseMatrix() : kMatrix4Identity;
    }

    const AmVector3& Listener::GetLocation() const
    {
        return Valid() ? _state->GetLocation() : kVector3Zero;
    }

    void Listener::SetLocation(const AmVector3& location) const
    {
        if (!Valid())
            return;

        _state->SetLocation(location);
    }

    AmVector3 Listener::GetDirection() const
    {
        return Valid() ? _state->GetDirection() : kVector3Zero;
    }

    AmVector3 Listener::GetUp() const
    {
        return Valid() ? _state->GetUp() : kVector3Zero;
    }

    void Listener::Update(AmTime deltaTime) const
    {
        if (!Valid())
            return;

        _state->Update(deltaTime);
    }

    ListenerInternalState* Listener::GetState() const
    {
        return _state;
    }
} // namespace SparkyStudios::Audio::Amplitude
