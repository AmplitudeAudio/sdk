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

#include <SparkyStudios/Audio/Amplitude/Core/Playback/Bus.h>

#include <Core/Playback/BusInternalState.h>

namespace SparkyStudios::Audio::Amplitude
{
    Bus::Bus()
        : _state(nullptr)
    {}

    Bus::Bus(BusInternalState* state)
        : _state(state)
    {}

    void Bus::Clear()
    {
        _state = nullptr;
    }

    bool Bus::Valid() const
    {
        return _state != nullptr;
    }

    AmBusID Bus::GetId() const
    {
        return Valid() ? _state->GetId() : kAmInvalidObjectId;
    }

    const std::string& Bus::GetName() const
    {
        static const std::string kDefault;
        return Valid() ? _state->GetName() : kDefault;
    }

    void Bus::SetGain(AmReal32 gain) const
    {
        if (!Valid())
            return;

        _state->SetUserGain(gain);
    }

    AmReal32 Bus::GetGain() const
    {
        return Valid() ? _state->GetUserGain() : 0.0f;
    }

    void Bus::FadeTo(AmReal32 gain, AmTime duration) const
    {
        if (!Valid())
            return;

        _state->FadeTo(gain, duration);
    }

    AmReal32 Bus::GetFinalGain() const
    {
        return Valid() ? _state->GetGain() : 0.0f;
    }

    void Bus::SetMute(bool mute) const
    {
        if (!Valid())
            return;

        _state->SetMute(mute);
    }

    bool Bus::IsMuted() const
    {
        return Valid() && _state->IsMute();
    }

    BusInternalState* Bus::GetState() const
    {
        return _state;
    }
} // namespace SparkyStudios::Audio::Amplitude
