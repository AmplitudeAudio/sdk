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

#include <SparkyStudios/Audio/Amplitude/Core/Playback/ChannelInstance.h>

#include <Core/Playback/ChannelInstanceInternalState.h>

namespace SparkyStudios::Audio::Amplitude
{
    // Built at load: the audio thread reads them.
    static const Orientation kDefaultOrientation = Orientation::Zero();

    ChannelInstance::ChannelInstance()
        : _state(nullptr)
        , _id(kAmInvalidObjectId)
        , _generation(0)
    {}

    ChannelInstance::ChannelInstance(ChannelInstanceInternalState* state)
        : _state(state)
        , _id(state != nullptr ? state->GetId() : kAmInvalidObjectId)
        , _generation(state != nullptr ? state->GetGeneration() : 0)
    {}

    void ChannelInstance::Clear()
    {
        _state = nullptr;
        _id = kAmInvalidObjectId;
        _generation = 0;
    }

    bool ChannelInstance::Valid() const
    {
        return _state != nullptr && _id != kAmInvalidObjectId && _state->GetId() == _id && _state->GetGeneration() == _generation;
    }

    AmChannelInstanceID ChannelInstance::GetId() const
    {
        return _id;
    }

    const AmVector3& ChannelInstance::GetLocation() const
    {
        return Valid() ? _state->GetLocation() : kVector3Zero;
    }

    void ChannelInstance::SetLocation(const AmVector3& location) const
    {
        if (!Valid())
            return;

        _state->SetLocation(location);
    }

    const Orientation& ChannelInstance::GetOrientation() const
    {
        return Valid() ? _state->GetOrientation() : kDefaultOrientation;
    }

    void ChannelInstance::SetOrientation(const Orientation& orientation) const
    {
        if (!Valid())
            return;

        _state->SetOrientation(orientation);
    }

    void ChannelInstance::ResetOrientation() const
    {
        if (!Valid())
            return;

        _state->ResetOrientation();
    }

    AmVector3 ChannelInstance::GetDirection() const
    {
        return Valid() ? _state->GetOrientation().GetForward() : kVector3Zero;
    }

    AmVector3 ChannelInstance::GetUp() const
    {
        return Valid() ? _state->GetOrientation().GetUp() : kVector3Zero;
    }

    AmReal32 ChannelInstance::GetObstruction() const
    {
        return Valid() ? _state->GetObstruction() : 0.0f;
    }

    void ChannelInstance::SetObstruction(AmReal32 obstruction) const
    {
        if (!Valid())
            return;

        _state->SetObstruction(obstruction);
    }

    void ChannelInstance::ResetObstruction() const
    {
        if (!Valid())
            return;

        _state->ResetObstruction();
    }

    AmReal32 ChannelInstance::GetOcclusion() const
    {
        return Valid() ? _state->GetOcclusion() : 0.0f;
    }

    void ChannelInstance::SetOcclusion(AmReal32 occlusion) const
    {
        if (!Valid())
            return;

        _state->SetOcclusion(occlusion);
    }

    void ChannelInstance::ResetOcclusion() const
    {
        if (!Valid())
            return;

        _state->ResetOcclusion();
    }

    Room ChannelInstance::GetRoom() const
    {
        return Valid() ? _state->GetRoom() : Room();
    }

    void ChannelInstance::SetRoom(const Room& room) const
    {
        if (!Valid())
            return;

        _state->SetRoom(room);
    }

    void ChannelInstance::ResetRoom() const
    {
        if (!Valid())
            return;

        _state->ResetRoom();
    }

    AmReal32 ChannelInstance::GetWeight() const
    {
        return Valid() ? _state->GetWeight() : 0.0f;
    }

    void ChannelInstance::SetWeight(AmReal32 weight) const
    {
        if (!Valid())
            return;

        _state->SetWeight(weight);
    }

    ChannelInstanceInternalState* ChannelInstance::GetState() const
    {
        return _state;
    }
} // namespace SparkyStudios::Audio::Amplitude
