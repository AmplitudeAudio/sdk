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

#include <utility>

#include <atomic>

#include <SparkyStudios/Audio/Amplitude/Core/Common.h>
#include <SparkyStudios/Audio/Amplitude/Core/Playback/Channel.h>

#include <Core/Playback/ChannelInternalState.h>

namespace SparkyStudios::Audio::Amplitude
{
    static std::atomic<AmUInt64> globalStateId{ 0 };

    Channel::Channel()
        : _state(nullptr)
        , _stateId(0)
    {}

    Channel::Channel(ChannelInternalState* state)
        : _state(state)
        , _stateId(0)
    {
        if (state == nullptr)
            return;

        if (state->GetChannelStateId() > 0)
        {
            _stateId = state->GetChannelStateId();
        }
        else
        {
            _stateId = globalStateId.fetch_add(1, std::memory_order_relaxed) + 1;
            state->SetChannelStateId(_stateId);
        }
    }

    void Channel::Clear()
    {
        _state = nullptr;
        _stateId = 0;
    }

    bool Channel::Valid() const
    {
        return _state != nullptr && _stateId != 0;
    }

    AmUInt64 Channel::GetId() const
    {
        return _stateId;
    }

    bool Channel::Playing() const
    {
        if (IsValidStateId())
            return _state->Playing();

        return false;
    }

    void Channel::Stop(AmTime duration) const
    {
        if (!IsValidStateId())
            return;

        if (_state->Stopped())
            return;

        if (duration == 0.0)
            _state->Halt();
        else
            _state->FadeOut(duration, eChannelPlaybackState_Stopped);
    }

    void Channel::Pause(AmTime duration) const
    {
        if (!IsValidStateId())
            return;

        if (_state->Paused())
            return;

        if (duration == 0.0)
            _state->Pause();
        else
            _state->FadeOut(duration, eChannelPlaybackState_Paused);
    }

    void Channel::Resume(AmTime duration) const
    {
        if (!IsValidStateId())
            return;

        if (_state->Playing() || _state->Stopped())
            return;

        if (duration == 0.0)
            _state->Resume();
        else
            _state->FadeIn(duration);
    }

    void Channel::Stop(AmTime duration, AmUInt64 clock) const
    {
        if (!IsValidStateId() || _state->Stopped())
            return;

        _state->FadeOut(duration, eChannelPlaybackState_Stopped, clock);
    }

    void Channel::Pause(AmTime duration, AmUInt64 clock) const
    {
        if (!IsValidStateId() || _state->Paused())
            return;

        _state->FadeOut(duration, eChannelPlaybackState_Paused, clock);
    }

    void Channel::Resume(AmTime duration, AmUInt64 clock) const
    {
        if (!IsValidStateId() || _state->Playing() || _state->Stopped())
            return;

        _state->FadeIn(duration, clock);
    }

    bool Channel::SetPlaybackPosition(AmTime position, AmUInt64 clock) const
    {
        return IsValidStateId() && _state->SetPlaybackPosition(position, clock);
    }

    bool Channel::ScheduleStart(AmUInt64 clock) const
    {
        return IsValidStateId() && _state->ScheduleStart(clock);
    }

    bool Channel::SetPlaybackPosition(AmTime position) const
    {
        if (!IsValidStateId())
            return false;

        return _state->SetPlaybackPosition(position);
    }

    AmTime Channel::GetPlaybackPosition() const
    {
        if (IsValidStateId())
            return _state->GetPlaybackPosition();

        return 0.0;
    }

    const AmVector3& Channel::GetLocation() const
    {
        if (IsValidStateId())
            return _state->GetLocation();

        return kVector3Zero;
    }

    void Channel::SetLocation(const AmVector3& location) const
    {
        if (IsValidStateId())
            _state->SetLocation(location);
    }

    void Channel::SetGain(const AmReal32 gain) const
    {
        if (IsValidStateId())
            _state->SetUserGain(gain);
    }

    AmReal32 Channel::GetGain() const
    {
        if (IsValidStateId())
            return _state->GetUserGain();

        return 0.0f;
    }

    eChannelPlaybackState Channel::GetPlaybackState() const
    {
        return IsValidStateId() ? _state->GetChannelState() : eChannelPlaybackState_Stopped;
    }

    Entity Channel::GetEntity() const
    {
        return IsValidStateId() ? _state->GetEntity() : Entity();
    }

    Listener Channel::GetListener() const
    {
        return IsValidStateId() ? _state->GetListener() : Listener();
    }

    Room Channel::GetRoom() const
    {
        return IsValidStateId() ? _state->GetRoom() : Room();
    }

    ChannelInternalState* Channel::GetState() const
    {
        return _state;
    }

    void Channel::On(const eChannelEvent event, ChannelEventCallback callback, void* userData) const
    {
        if (!IsValidStateId())
            return;

        _state->On(event, std::move(callback), userData);
    }

    Channel::Channel(ChannelInternalState* state, const AmUInt64 id)
        : _state(state)
        , _stateId(id)
    {
        if (_state != nullptr)
            _state->SetChannelStateId(_stateId);
    }

    bool Channel::IsValidStateId() const
    {
        return Valid() && _state->GetChannelStateId() == _stateId;
    }

    void Channel::EnableInstancing(eChannelInstanceMode mode) const
    {
        if (!IsValidStateId())
            return;

        _state->EnableInstancing(mode);
    }

    void Channel::DisableInstancing() const
    {
        if (!IsValidStateId())
            return;

        _state->DisableInstancing();
    }

    bool Channel::IsInstancingEnabled() const
    {
        if (!IsValidStateId())
            return false;

        return _state->IsInstancingEnabled();
    }

    eChannelInstanceMode Channel::GetInstancingMode() const
    {
        if (!IsValidStateId())
            return eChannelInstanceMode_Blended;

        return _state->GetInstancingMode();
    }

    ChannelInstance Channel::AddInstance(const AmVector3& location) const
    {
        if (!IsValidStateId())
            return ChannelInstance();

        ChannelInstanceInternalState* state = _state->AddInstance(location);
        return ChannelInstance(state);
    }

    void Channel::RemoveInstance(AmChannelInstanceID instanceId) const
    {
        if (!IsValidStateId())
            return;

        _state->RemoveInstance(instanceId);
    }

    void Channel::ClearInstances() const
    {
        if (!IsValidStateId())
            return;

        _state->ClearInstances();
    }

    ChannelInstance Channel::GetInstance(AmChannelInstanceID instanceId) const
    {
        if (!IsValidStateId())
            return ChannelInstance();

        ChannelInstanceInternalState* state = _state->GetInstance(instanceId);
        return ChannelInstance(state);
    }

    AmSize Channel::GetInstanceCount() const
    {
        if (!IsValidStateId())
            return 0;

        return _state->GetInstanceCount();
    }
} // namespace SparkyStudios::Audio::Amplitude
