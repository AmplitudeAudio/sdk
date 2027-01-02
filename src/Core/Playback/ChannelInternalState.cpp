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

#include <algorithm>
#include <atomic>
#include <functional>
#include <iterator>
#include <ranges>
#include <string>
#include <utility>

#include <SparkyStudios/Audio/Amplitude/Amplitude.h>

#include <Core/Engine.h>
#include <Core/EntityInternalState.h>
#include <Core/Playback/BusInternalState.h>
#include <Core/Playback/ChannelInternalState.h>
#include <Mixer/LayerScene.h>
#include <Sound/TagSet.h>

#include <Utils/intrusive_list.h>
#include <Utils/Utils.h>

#include "collection_definition_generated.h"
#include "sound_definition_generated.h"
#include "switch_container_definition_generated.h"

namespace SparkyStudios::Audio::Amplitude
{
    static std::atomic<AmUInt64> gChannelInstanceGeneration{ 1 };

    /// The clock to read a cursor that does not advance at: before its anchor, it is where it was anchored.
    static constexpr AmUInt64 kFrozenClock = 0;

    /// The time constant of the Doppler factors, in milliseconds.
    static constexpr AmTime kDopplerSmoothingTime = 100.0;

    /// How long a sound has to stay out of range before it loses its real channel, in milliseconds. Its tails ring out meanwhile.
    static constexpr AmTime kCullDelay = 500.0;

    /// Whether a sound can keep its place while nothing renders it: its file may still be loading.
    static bool IsSoundAnchorable(const SoundImpl* sound)
    {
        return sound != nullptr && sound->IsLoaded() && sound->GetFormat().GetSampleRate() != 0 && sound->GetFormat().GetFramesCount() != 0;
    }

    // Removes this channel state from all lists.
    void ChannelInternalState::Remove()
    {
        free_node.remove();
        priority_node.remove();
        bus_node.remove();
        entity_node.remove();
        room_node.remove();
        listener_node.remove();
    }

    void ChannelInternalState::Reset()
    {
        _realChannel._layers.clear();
        _realChannel._playedSounds.clear();
        _realChannel._pitch = 1.0f;
        _realChannel._playSpeed = 1.0f;
        ClearVirtualLayers();
        _outOfRange = false;
        _outOfRangeTime = 0.0;

        _motion = {};
        _dopplerFactors.clear();
        _channelState = eChannelPlaybackState_Stopped;
        _switchContainer = nullptr;
        _collection = nullptr;
        _sound = nullptr;
        _faderName = "";
        _targetFadeOutState = eChannelPlaybackState_Stopped;
        _fadeInEndTime = 0.0;
        _scheduledStartFrame = kVoiceAsap;
        _stopEventPending = false;
        _stopFired = false;
        _begun = false;
        _startExpected = false;
        _awaitsRealChannel = false;
        _startFadeIn = 0.0;
        _pendingEvents.clear();
        _deferredEvents = 0;
        _virtualPaused = false;
        _hasScheduledCommand = false;
        _scheduledCommandFrame = kVoiceAsap;
        _entity = Entity();
        _userGain = 0.0f;
        _gain = 0.0f;
        _realGain = 0.0f;
        _distanceGain.reset();
        _priorityDirty = true;
        _pitch = 1.0f;
        _pitchWithoutDoppler = 1.0f;
        _obstruction = 0.0f;
        _occlusion = 0.0f;
        _roomGains.clear();
        _playingSwitchContainerStateId = kAmInvalidObjectId;
        _previousSwitchContainerStateId = kAmInvalidObjectId;
        _location = kVector3Zero;
        _channelStateId = 0;

        for (auto& listener : _eventsMap | std::views::values)
            listener = nullptr;

        _eventsMap.clear();

        // A recycled channel must publish that it is no longer instanced, not only drop its instances.
        DisableInstancing();

        _room = Room();
        _activeListener = Listener();
    }

    void ChannelInternalState::SetSwitchContainer(SwitchContainerImpl* switchContainer)
    {
        if (_switchContainer && _switchContainer->GetBus().Valid())
            bus_node.remove();

        if (_switchContainer != switchContainer)
        {
            _switchContainer = switchContainer;
            _priorityDirty = true;
        }

        if (_switchContainer && _switchContainer->GetBus().Valid())
            _switchContainer->GetBus().GetState()->GetPlayingSoundList().push_front(*this);
    }

    void ChannelInternalState::SetCollection(CollectionImpl* collection)
    {
        if (_collection && _collection->GetBus().Valid())
            bus_node.remove();

        if (_collection != collection)
        {
            _collection = collection;
            _priorityDirty = true;
        }

        if (_collection && _collection->GetBus().Valid())
            _collection->GetBus().GetState()->GetPlayingSoundList().push_front(*this);
    }

    void ChannelInternalState::SetSound(SoundImpl* sound)
    {
        if (_sound && _sound->GetBus().Valid())
            bus_node.remove();

        if (_sound != sound)
        {
            _sound = sound;
            _priorityDirty = true;
        }

        if (_sound && _sound->GetBus().Valid())
            _sound->GetBus().GetState()->GetPlayingSoundList().push_front(*this);
    }

    void ChannelInternalState::SetEntity(const Entity& entity)
    {
        if (entity.GetState() == _entity.GetState())
            return;

        if (_entity.Valid())
            entity_node.remove();

        _entity = entity;

        if (_entity.Valid())
        {
            _entity.GetState()->GetPlayingSoundList().push_front(*this);

            // The entity only tells the channels it already has when these change.
            SetObstruction(_entity.GetObstruction());
            SetOcclusion(_entity.GetOcclusion());
        }
    }

    void ChannelInternalState::SetListener(const Listener& listener)
    {
        if (listener.GetState() == _activeListener.GetState())
            return;

        if (_activeListener.Valid())
            listener_node.remove();

        _activeListener = listener;

        if (_activeListener.Valid())
            _activeListener.GetState()->GetPlayingSoundList().push_front(*this);
    }

    void ChannelInternalState::SetRoom(const Room& room)
    {
        if (room.GetState() == _room.GetState())
            return;

        if (_room.Valid())
            room_node.remove();

        _room = room;

        if (_room.Valid())
            _room.GetState()->GetPlayingSoundList().push_front(*this);
    }

    void ChannelInternalState::ExpectStart()
    {
        _startExpected = true;
    }

    bool ChannelInternalState::StartExpected()
    {
        if (!_startExpected || Paused())
            return true;

        // The clock reached the scheduled command first: there is nothing to start.
        if (HasDueCommand())
        {
            _hasScheduledCommand = false;

            if (_scheduledTarget == eChannelPlaybackState_Stopped)
                Halt();
            else
                Pause();

            return true;
        }

        return Play();
    }

    void ChannelInternalState::ResumeExpectedStart(AmTime fadeIn, AmUInt64 clock)
    {
        _virtualPaused = false;

        // The shortest fade is there to avoid a click, which the beginning of a sound does not need.
        _startFadeIn = fadeIn > kMinFadeDuration ? fadeIn : 0.0;

        if (clock != kVoiceAsap)
            _scheduledStartFrame = clock;

        // No voice starts while the engine is paused: this one waits for its next frame, as if it had just been played.
        if (_engine->IsPaused())
        {
            _channelState = eChannelPlaybackState_Pending;
            _engine->StartOnNextFrame(this, "resumed object", std::to_string(GetPlayingObjectId()));
            TriggerOnNextFrame(eChannelEvent_Resume);
            return;
        }

        if (!Play())
        {
            SettleStopped();
            return;
        }

        TriggerOnNextFrame(eChannelEvent_Resume);
    }

    void ChannelInternalState::AttachScheduledCommand(RealChannelPlayOptions& options) const
    {
        if (!_hasScheduledCommand)
            return;

        options.commandKind = _scheduledTarget == eChannelPlaybackState_Stopped ? eVoiceCommandKind::Stop : eVoiceCommandKind::Pause;
        options.commandFrame = _scheduledCommandFrame;
        options.commandFade = _scheduledCommandFade;
    }

    RealChannelPlayOptions ChannelInternalState::TakeStartOptions()
    {
        RealChannelPlayOptions options;
        options.startFrame = std::exchange(_scheduledStartFrame, kVoiceAsap);
        options.fadeIn = std::exchange(_startFadeIn, 0.0);
        AttachScheduledCommand(options);
        return options;
    }

    bool ChannelInternalState::Play()
    {
        _stopFired = false;
        _startExpected = false;
        _awaitsRealChannel = false;

        if (_engine->IsStopping())
            return false;

        if (_switchContainer != nullptr)
            return PlaySwitchContainer();

        if (_collection != nullptr)
            return PlayCollection();

        if (_sound != nullptr)
            return PlaySound();

        amLogError("Cannot play a channel. Neither a sound, a collection, nor a switch container was defined.");
        return false;
    }

    bool ChannelInternalState::Playing() const
    {
        return _channelState == eChannelPlaybackState_Playing;
    }

    bool ChannelInternalState::Stopped() const
    {
        return _channelState == eChannelPlaybackState_Stopped;
    }

    bool ChannelInternalState::Paused() const
    {
        return _channelState == eChannelPlaybackState_Paused;
    }

    void ChannelInternalState::Halt()
    {
        if (Stopped())
            return;

        HaltInternal();

        if (_collection == nullptr)
            return;

        if (_entity.Valid())
            _collection->ResetEntityScopeScheduler(_entity);
        else
            _collection->ResetWorldScopeScheduler();
    }

    void ChannelInternalState::Pause()
    {
        // A stopped channel keeps its voices for a last short fade: pausing them would bring it back.
        if (Stopped())
            return;

        // Nothing started yet: resuming it is its first start.
        if (_awaitsRealChannel)
        {
            _awaitsRealChannel = false;
            _startExpected = true;
        }

        if (_startExpected && !Paused())
        {
            _virtualPaused = !IsReal();
            _channelState = eChannelPlaybackState_Paused;
            TriggerOnNextFrame(eChannelEvent_Pause);
            return;
        }

        if (!Valid())
            return PauseVirtual();

        if (Paused() || IsFadingOutToStopped())
            return;

        if (_realChannel.Pause())
        {
            _channelState = eChannelPlaybackState_Paused;
            TriggerOnNextFrame(eChannelEvent_Pause);
        }
    }

    void ChannelInternalState::PauseVirtual()
    {
        if (Paused() || Stopped() || !IsAlive() || !_virtual)
            return;

        BeginVirtual();

        // Same as a demoted paused channel: the layers are frozen here until the game resumes them.
        const AmUInt64 clock = GetVirtualClock();
        LandSeeks(clock);
        for (VirtualLayer& layer : _virtualLayers)
            ReanchorLayer(layer, clock);

        _virtualPaused = true;
        _channelState = eChannelPlaybackState_Paused;
        TriggerOnNextFrame(eChannelEvent_Pause);
    }

    void ChannelInternalState::Resume()
    {
        if (_startExpected && Paused())
            return ResumeExpectedStart(0.0, kVoiceAsap);

        if (_virtualPaused && Paused() && IsAlive())
        {
            AM_UNUSED(ResumeFrozen(kStealFade, kVoiceAsap));
            return;
        }

        if (Playing() || !Valid() || IsFadingOutToStopped())
            return;

        if (_realChannel.Resume())
        {
            _channelState = eChannelPlaybackState_Playing;
            TriggerOnNextFrame(eChannelEvent_Resume);
        }
    }

    bool ChannelInternalState::SetPlaybackPosition(AmTime position, AmUInt64 clock)
    {
        if (!_virtual && !Valid())
            return false;

        if (_instancingEnabled && _instancingMode == eChannelInstanceMode_Separate)
        {
            amLogWarning(
                "Cannot seek channel " AM_ID_CHAR_FMT ". Separate instanced rendering uses divergent playback cursors.", _channelStateId);
            return false;
        }

        // First: a virtual channel has no voice to seek, even if it was given a real channel.
        return _virtual ? SeekVirtual(position, clock) : _realChannel.Seek(position, clock);
    }

    AmTime ChannelInternalState::GetPlaybackPosition() const
    {
        if (!_virtual && !Valid())
            return 0.0;

        if (_instancingEnabled && _instancingMode == eChannelInstanceMode_Separate)
        {
            amLogWarning(
                "Cannot query playback position for channel " AM_ID_CHAR_FMT
                ". Separate instanced rendering uses divergent playback cursors.",
                _channelStateId);
            return 0.0;
        }

        return _virtual ? GetVirtualPosition() : _realChannel.GetPlaybackPosition();
    }

    bool ChannelInternalState::ScheduleStart(AmUInt64 clock)
    {
        if (_channelState != eChannelPlaybackState_Pending && !_startExpected)
        {
            amLogWarning("Cannot schedule the start of channel " AM_ID_CHAR_FMT ": it already started.", _channelStateId);
            return false;
        }

        _scheduledStartFrame = clock;
        return true;
    }

    void ChannelInternalState::FadeIn(AmTime duration, AmUInt64 clock)
    {
        if (_startExpected && Paused())
            return ResumeExpectedStart(duration, clock);

        if (_virtualPaused && Paused() && IsAlive())
        {
            AM_UNUSED(ResumeFrozen(duration, clock));
            return;
        }

        if (Playing() || !Valid() || _channelState == eChannelPlaybackState_FadingIn || IsFadingOutToStopped())
            return;

        _realChannel.SetGain(_gain);
        _realGain = _gain;

        if (!_realChannel.ResumeWithFade(duration, clock))
        {
            if (WaitsForSwitch())
                Resume();

            return;
        }

        EnterFadeIn(duration, clock);
        TriggerOnNextFrame(eChannelEvent_Resume);
    }

    void ChannelInternalState::EnterFadeIn(AmTime duration, AmUInt64 clock)
    {
        AmTime delay = 0.0;
        if (clock != kVoiceAsap)
        {
            const AmUInt64 now = _engine->GetAudioClock();
            delay = static_cast<AmTime>(clock > now ? clock - now : 0) * kAmSecond / static_cast<AmTime>(_engine->GetAudioClockRate());
        }

        _channelState = eChannelPlaybackState_FadingIn;
        _fadeInEndTime = _engine->GetTotalTime() + delay + AM_MAX(duration, kDeclickFade);
    }

    void ChannelInternalState::FadeOut(AmTime duration, eChannelPlaybackState targetState, AmUInt64 clock)
    {
        if (Stopped())
            return;

        // Nothing sounds while paused, so there is nothing to fade: a stop takes effect at once. Pausing again is a no-op.
        if (Paused())
        {
            if (targetState == eChannelPlaybackState_Stopped)
                Halt();

            return;
        }

        // A stop fade overriding a pause fade: layers may already be paused, and a paused voice finishes without
        // posting FadedOut{Stopped}. Checked before the guard below changes _channelState.
        const bool overridingPauseFade = _channelState == eChannelPlaybackState_FadingOut &&
            _targetFadeOutState == eChannelPlaybackState_Paused && targetState == eChannelPlaybackState_Stopped;

        // A stop fade in progress is never interrupted (by another stop fade or by a pause fade); a pause fade in
        // progress may be overridden by a stop fade, which lets the voice restart its fade from the current gain.
        if (_channelState == eChannelPlaybackState_FadingOut &&
            (_targetFadeOutState == eChannelPlaybackState_Stopped || targetState == eChannelPlaybackState_Paused))
            return;

        const bool scheduled = clock != kVoiceAsap && clock > _engine->GetAudioClock();

        const auto keepScheduledCommand = [&]()
        {
            _hasScheduledCommand = true;
            _scheduledTarget = targetState;
            _scheduledCommandFrame = clock;
            _scheduledCommandFade = duration;
        };

        // No voice can take the command yet: keep it for the next one that starts.
        if (scheduled && (_startExpected || !Valid() || WaitsForSwitch()))
        {
            keepScheduledCommand();
            return;
        }

        // A channel that has not started has nothing to fade.
        if (_startExpected || (clock == kVoiceAsap && _realGain <= kEpsilon) || !Valid() || WaitsForSwitch())
        {
            if (targetState == eChannelPlaybackState_Stopped)
                return Halt();

            if (targetState == eChannelPlaybackState_Paused)
                return Pause();

            return;
        }

        const eVoiceCommandKind kind = targetState == eChannelPlaybackState_Stopped ? eVoiceCommandKind::Stop : eVoiceCommandKind::Pause;
        if (!_realChannel.FadeOut(duration, kind, clock))
            return;

        // A command for a later frame does not change the channel yet: it keeps playing (and following its emitter) until
        // the clock gets there. A stop that is not scheduled overrides a scheduled one.
        if (scheduled)
        {
            keepScheduledCommand();
            return;
        }

        if (targetState == eChannelPlaybackState_Stopped)
            _hasScheduledCommand = false;

        if (overridingPauseFade)
            // Clear the stale paused flags so RealChannel::Playing() reads the voices' own state: the channel stays
            // FadingOut until every voice is forgotten, and SettleStopped() covers a paused voice that finishes without
            // FadedOut{Stopped}. The layers are not marked stopping: Playing() would skip them and settle the channel a
            // whole fade early.
            _realChannel.ClearAllLayersPaused();

        _channelState = eChannelPlaybackState_FadingOut;
        _targetFadeOutState = targetState;
        _stopEventPending = targetState == eChannelPlaybackState_Stopped;
    }

    void ChannelInternalState::ActivateScheduledCommand()
    {
        if (!_hasScheduledCommand)
            return;

        if (Stopped())
        {
            _hasScheduledCommand = false;
            return;
        }

        // A channel that lost its real channel since the command was scheduled has nothing rendering to fade, and the
        // voice that carried the command is gone: resolve the command here. It is cleared last, for BeginVirtual() to know
        // whether the channel started before it.
        if (!Valid() || WaitsForSwitch())
        {
            if (_scheduledTarget == eChannelPlaybackState_Stopped)
            {
                HaltInternal();
                return;
            }

            Pause();
            _hasScheduledCommand = false;
            return;
        }

        _hasScheduledCommand = false;

        if (_scheduledTarget == eChannelPlaybackState_Stopped)
        {
            // Paused channels have nothing to fade: they stop at once.
            if (Paused())
            {
                Halt();
                return;
            }

            if (IsFadingOutToStopped())
                return;

            // The stop overrides a pause fade the same way an immediate one does.
            if (_channelState == eChannelPlaybackState_FadingOut)
                _realChannel.ClearAllLayersPaused();

            _channelState = eChannelPlaybackState_FadingOut;
            _targetFadeOutState = eChannelPlaybackState_Stopped;
            _stopEventPending = true;
            return;
        }

        if (Paused() || IsFadingOutToStopped() || _channelState == eChannelPlaybackState_FadingOut)
            return;

        _channelState = eChannelPlaybackState_FadingOut;
        _targetFadeOutState = eChannelPlaybackState_Paused;
    }

    void ChannelInternalState::SetGain(const AmReal32 gain)
    {
        if (_channelState == eChannelPlaybackState_FadingOut || _channelState == eChannelPlaybackState_FadingIn ||
            _channelState == eChannelPlaybackState_SwitchingState)
            // Do not update gain when fading...
            return;

        if (_gain != gain)
        {
            _gain = gain;
            _priorityDirty = true;
        }

        _realGain = gain;

        if (!Valid())
            return;

        _realChannel.SetGain(gain);
    }

    void ChannelInternalState::SetPitch(AmReal32 pitch, AmReal32 dopplerFactor)
    {
        _pitch = pitch * dopplerFactor;
        _pitchWithoutDoppler = pitch;

        if (!Valid())
            return;

        _realChannel.SetPitch(_pitch);
    }

    AmReal32 ChannelInternalState::GetPitch() const
    {
        return _pitch;
    }

    void ChannelInternalState::Devirtualize(ChannelInternalState* other)
    {
        AMPLITUDE_ASSERT(!_realChannel.Valid());
        AMPLITUDE_ASSERT(other->_realChannel.Valid());

        // The other channel's voices fade out on their own layers, which keep their id until they finish.
        other->Demote();

        // Transfer the real channel id to this channel.
        std::swap(_realChannel._channelId, other->_realChannel._channelId);

        // A paused channel gets its real channel but no voice: Resume() starts it from its frozen position.
        if (Playing())
            Promote();
        else if (_channelState == eChannelPlaybackState_FadingIn)
            Promote(AM_MAX(kStealFade, _fadeInEndTime - _engine->GetTotalTime())); // The rest of the fade.
    }

    void ChannelInternalState::SetOutOfRange(bool outOfRange, AmTime delta)
    {
        // It starts to count from the first frame out of range.
        _outOfRangeTime = _outOfRange && outOfRange ? _outOfRangeTime + delta : 0.0;
        _outOfRange = outOfRange;
    }

    bool ChannelInternalState::ShouldCull() const
    {
        return _outOfRange && _outOfRangeTime >= kCullDelay && Playing() && Valid();
    }

    bool ChannelInternalState::CanVirtualize() const
    {
        if (_startExpected)
        {
            if (_sound != nullptr)
                return IsSoundAnchorable(_sound);

            if (_collection != nullptr)
                return AreSoundsAnchorable(*_collection);

            // One that is silent until its switch changes has no sound to look at.
            const std::vector<SwitchContainerItem>& items = _switchContainer->GetSoundObjects(GetStartingSwitchState());
            if (items.empty())
                return _switchContainer->GetDefinition()->update_behavior() == SwitchContainerUpdateBehavior_UpdateOnChange;

            return std::ranges::all_of(
                items,
                [this](const SwitchContainerItem& item)
                {
                    if (const auto* collection = static_cast<const CollectionImpl*>(_engine->GetCollectionHandle(item.m_id)))
                        return AreSoundsAnchorable(*collection);

                    return IsSoundAnchorable(static_cast<const SoundImpl*>(_engine->GetSoundHandle(item.m_id)));
                });
        }

        // The same layers as CaptureLayers(). Without any, a collection may be about to start its next sound.
        bool hasLayers = false;
        for (const RealChannel::LayerData& data : _realChannel._layers | std::views::values)
        {
            if (data.stopping || data.soundInstance == nullptr)
                continue;

            AmUInt64 position = 0;
            if (!IsSoundAnchorable(data.soundInstance->GetSoundImpl()) ||
                !_realChannel._mixer->GetVoicePosition(_realChannel._channelId, data.mixerLayerId, position))
                return false;

            hasLayers = true;
        }

        return hasLayers || WaitsForSwitch();
    }

    bool ChannelInternalState::AreSoundsAnchorable(const CollectionImpl& collection) const
    {
        return std::ranges::all_of(
            collection.GetSounds(),
            [this](const AmSoundID sound)
            {
                return IsSoundAnchorable(static_cast<const SoundImpl*>(_engine->GetSoundHandle(sound)));
            });
    }

    bool ChannelInternalState::HasDueCommand() const
    {
        return _hasScheduledCommand && _engine->GetAudioClock() >= _scheduledCommandFrame;
    }

    void ChannelInternalState::Virtualize(ChannelInternalState* freeVirtual)
    {
        AMPLITUDE_ASSERT(_realChannel.Valid());
        AMPLITUDE_ASSERT(!freeVirtual->_realChannel.Valid());

        Demote();
        std::swap(_realChannel._channelId, freeVirtual->_realChannel._channelId);
    }

    EngineImpl* ChannelInternalState::ResolveEngine()
    {
        return amEngine;
    }

    bool ChannelInternalState::AnchorLayer(VirtualLayer& layer, AmUInt64 position, AmUInt64 clock)
    {
        if (!AnchorCursor(layer, layer.cursor, position, clock, layer.passesLeft))
            return false;

        layer.releasedLayerId = kAmInvalidObjectId;
        return true;
    }

    bool ChannelInternalState::AnchorCursor(
        const VirtualLayer& layer, VirtualCursor& cursor, AmUInt64 position, AmUInt64 clock, std::optional<AmUInt32> passesLeft) const
    {
        const SoundImpl* sound = layer.GetSound();
        const AmUInt32 outputRate = _engine->GetMixer()->GetOutputSampleRate();
        if (!IsSoundAnchorable(sound) || outputRate == 0)
            return false;

        const SoundFormat& format = sound->GetFormat();

        // The pitch of the real channel is not updated while virtual. The Doppler effect is left out: the one of the movement that
        // took the sound out of range would last until it comes back. The lower bound is the one of a voice.
        const AmReal32 speed = AM_MAX(WithEntryPitch(layer.GetSettings(), _pitchWithoutDoppler) * _realChannel._playSpeed, 0.001f);
        const AmReal64 rate = static_cast<AmReal64>(format.GetSampleRate()) * speed / static_cast<AmReal64>(outputRate);

        // 0 loops forever. A finite loop always has the pass the position falls in left.
        AmUInt32 passes = sound->GetLoopCount();
        if (passes != 0 && passesLeft)
            passes = AM_MAX(*passesLeft, 1U);

        cursor.Anchor(position, clock, rate, 0, format.GetFramesCount(), sound->IsLoop(), passes);
        return true;
    }

    void ChannelInternalState::MoveAnchor(VirtualLayer& layer, AmUInt64 heardClock, AmUInt64 clock)
    {
        if (layer.GetSound()->GetLoopCount() != 0)
            layer.passesLeft = layer.cursor.LoopsRemainingAt(heardClock);

        AM_UNUSED(AnchorLayer(layer, layer.cursor.PositionAt(heardClock), clock));
    }

    void ChannelInternalState::ReanchorLayer(VirtualLayer& layer, AmUInt64 clock)
    {
        const AmUInt64 heardClock = _virtualPaused ? kFrozenClock : clock;
        for (VirtualCursor& cursor : layer.instances | std::views::values)
            AM_UNUSED(AnchorCursor(layer, cursor, cursor.PositionAt(heardClock), clock, cursor.LoopsRemainingAt(heardClock)));

        MoveAnchor(layer, layer.instances.empty() ? heardClock : kFrozenClock, clock);
    }

    std::optional<VirtualCursor> ChannelInternalState::SeekCursor(const VirtualLayer& layer, AmUInt64 position, AmUInt64 clock) const
    {
        const AmUInt64 heardClock = _virtualPaused ? kFrozenClock : clock;
        if (!layer.justStarted && layer.cursor.HasEnded(heardClock))
            return std::nullopt;

        VirtualCursor cursor;
        const AmUInt64 anchorClock = AM_MAX(clock, layer.cursor.GetAnchorClock());
        if (!AnchorCursor(layer, cursor, position, anchorClock, layer.cursor.LoopsRemainingAt(heardClock)))
            return std::nullopt;

        return cursor;
    }

    std::optional<VirtualCursor> ChannelInternalState::GetLandedSeek(const VirtualLayer& layer, AmUInt64 clock) const
    {
        if (!layer.seek || layer.seek->clock > clock || !layer.instances.empty())
            return std::nullopt;

        return SeekCursor(layer, layer.seek->position, layer.seek->clock);
    }

    void ChannelInternalState::ApplySeek(VirtualLayer& layer, const VirtualCursor& cursor)
    {
        const AmUInt64 clock = cursor.GetAnchorClock();
        layer.fadeIn = GetFadeLeft(layer, clock);
        if (layer.GetSound()->GetLoopCount() != 0)
            layer.passesLeft = cursor.LoopsRemainingAt(clock);

        layer.cursor = cursor;
        layer.releasedLayerId = kAmInvalidObjectId;
    }

    void ChannelInternalState::LandSeeks(AmUInt64 clock)
    {
        for (VirtualLayer& layer : _virtualLayers)
        {
            if (!layer.seek || layer.seek->clock > clock)
                continue;

            if (const std::optional<VirtualCursor> cursor = GetLandedSeek(layer, clock))
                ApplySeek(layer, *cursor);

            layer.seek.reset();
        }
    }

    bool ChannelInternalState::SeekVirtual(AmTime position, AmUInt64 clock)
    {
        // The clock reached all of this since the last UpdateState(): the seek is for what plays now.
        const AmUInt64 now = GetVirtualClock();
        BeginVirtual();
        LandSeeks(now);
        AdvanceVirtualLayers(_virtualPaused ? kFrozenClock : now);

        if (_virtualLayers.size() != 1)
        {
            amLogWarning(
                "Cannot seek virtual channel " AM_ID_CHAR_FMT ". Seeking is only supported on single-layer channels.", _channelStateId);
            return false;
        }

        VirtualLayer& layer = _virtualLayers.front();
        const SoundImpl* sound = layer.GetSound();
        if (!sound->IsLoaded() || sound->GetFormat().GetFramesCount() == 0)
            return false;

        // A voice seeks to the last frame at most: it still ends, or starts its next pass, on its own.
        const SoundFormat& format = sound->GetFormat();
        const AmUInt64 frame = RealChannel::ToSourceFrame(position, format, format.GetFramesCount() - 1);

        if (clock != kVoiceAsap && clock > now)
        {
            layer.seek = { frame, clock };
            return true;
        }

        const std::optional<VirtualCursor> cursor = SeekCursor(layer, frame, now);
        if (!cursor)
            return false;

        ApplySeek(layer, *cursor);

        // As on a real channel: a streamed voice only keeps its newest seek.
        if (sound->IsStream())
            layer.seek.reset();

        return true;
    }

    AmTime ChannelInternalState::GetVirtualPosition() const
    {
        if (_virtualLayers.size() != 1)
        {
            amLogWarning(
                "Cannot query playback position for virtual channel " AM_ID_CHAR_FMT
                ". Playback position is only supported on single-layer channels.",
                _channelStateId);
            return 0.0;
        }

        const VirtualLayer& layer = _virtualLayers.front();
        const SoundImpl* sound = layer.GetSound();
        if (!sound->IsLoaded() || sound->GetFormat().GetSampleRate() == 0)
            return 0.0;

        // A seek that landed since the last frame is only applied on the next one.
        const AmUInt64 now = _engine->GetMixer()->GetAudioClock();
        const VirtualCursor cursor = GetLandedSeek(layer, now).value_or(layer.cursor);
        const AmUInt64 frame = cursor.PositionAt(_virtualPaused ? kFrozenClock : now);

        return static_cast<AmTime>(frame) * kAmSecond / static_cast<AmTime>(sound->GetFormat().GetSampleRate());
    }

    AmTime ChannelInternalState::GetFadeLeft(const VirtualLayer& layer, AmUInt64 clock) const
    {
        const AmUInt64 anchorClock = layer.cursor.GetAnchorClock();
        const AmUInt64 elapsed = clock > anchorClock ? clock - anchorClock : 0;
        const AmTime duration = static_cast<AmTime>(elapsed) * kAmSecond / static_cast<AmTime>(_engine->GetMixer()->GetOutputSampleRate());

        return AM_MAX(layer.fadeIn - duration, 0.0);
    }

    bool ChannelInternalState::PlaysInstances() const
    {
        return _instancingEnabled && _instancingMode == eChannelInstanceMode_Separate && !_instancesMap.empty();
    }

    void ChannelInternalState::AnchorInstances(VirtualLayer& layer, AmUInt64 clock)
    {
        const std::lock_guard<std::recursive_mutex> lock(_instanceSnapshotState.mutex);

        // Over already, and dropped on the next update: an instance does not bring it back.
        const AmUInt64 heardClock = _virtualPaused ? kFrozenClock : clock;
        if (!layer.justStarted && layer.HasEnded(heardClock))
            return;

        const bool wasInstanced = !layer.instances.empty();
        std::erase_if(
            layer.instances,
            [this](const auto& entry)
            {
                return !PlaysInstances() || !_instancesMap.contains(entry.first);
            });

        const AmUInt64 layerClock = layer.cursor.GetAnchorClock();
        if (PlaysInstances())
            for (const AmChannelInstanceID id : _instancesMap | std::views::keys)
                if (const auto [it, added] = layer.instances.try_emplace(id); added)
                    AM_UNUSED(AnchorCursor(layer, it->second, 0, AM_MAX(clock, layerClock)));

        // The sound of the channel stops where it is, or goes on from there.
        if (!wasInstanced && !layer.instances.empty())
            MoveAnchor(layer, heardClock, layerClock);
        else if (wasInstanced && layer.instances.empty())
            MoveAnchor(layer, kFrozenClock, AM_MAX(clock, layerClock));
    }

    void ChannelInternalState::UpdateVirtualInstances()
    {
        if (_virtualLayers.empty())
            return;

        const AmUInt64 now = _engine->GetMixer()->GetAudioClock();
        LandSeeks(now);
        for (VirtualLayer& layer : _virtualLayers)
            AnchorInstances(layer, now);
    }

    void ChannelInternalState::RestoreInstanceCursors(const VirtualLayer& layer, AmUInt64 clock)
    {
        const std::lock_guard<std::recursive_mutex> lock(_instanceSnapshotState.mutex);

        for (const auto& [id, cursor] : layer.instances)
            if (const auto it = _instancesMap.find(id); it != _instancesMap.end())
                it->second->SetCursor(cursor.PositionAt(clock));

        if (_instanceSnapshotState.cursors == nullptr)
            return;

        for (AmSize i = 0; i < kAmMaxChannelInstances; ++i)
        {
            ChannelInstanceCursorSlot& slot = _instanceSnapshotState.cursors[i];
            if (const auto it = layer.instances.find(slot.id.load(std::memory_order_acquire)); it != layer.instances.end())
                slot.cursor.store(it->second.PositionAt(clock), std::memory_order_release);
        }
    }

    void ChannelInternalState::ClearVirtualLayers()
    {
        _virtualLayers.clear();
        _virtual = false;
    }

    /// The passes a voice has left, counting the one it is in, once it played some. Empty when its sound loops forever, or does
    /// not loop.
    static std::optional<AmUInt32> GetPassesLeft(const SoundInstance& instance, AmUInt32 done)
    {
        const AmUInt32 total = instance.GetSettings().m_loopCount;
        if (total == 0)
            return std::nullopt;

        return done < total ? total - done : 1;
    }

    bool ChannelInternalState::CaptureLayers()
    {
        const std::lock_guard<std::recursive_mutex> lock(_instanceSnapshotState.mutex);

        for (const RealChannel::LayerData& data : _realChannel._layers | std::views::values)
        {
            // On its way out, or left from before the last promotion: not what the channel plays.
            if (data.stopping || data.soundInstance == nullptr)
                continue;

            // A voice still waiting for its scheduled start is not heard before that frame.
            AmUInt64 clock = _realChannel._mixer->GetAudioClock();
            if (data.requestedStartFrame != kVoiceAsap)
                clock = AM_MAX(clock, data.requestedStartFrame);

            const SoundInstance& instance = *data.soundInstance;
            VirtualLayer layer(instance.GetSoundImpl(), instance.GetSettings(), instance.GetEffectImpl(), instance.GetCollection());
            // Its fade did not begin either: the next voice needs all of it.
            if (data.requestedStartFrame != kVoiceAsap && data.requestedStartFrame == clock)
                layer.fadeIn = data.requestedFadeIn;

            // The channel keeps the place of everything it plays, or none.
            const auto voicePlace = _realChannel._mixer->GetVoicePlace(_realChannel._channelId, data.mixerLayerId);
            if (voicePlace)
                layer.passesLeft = GetPassesLeft(instance, voicePlace->passesDone);

            if (!voicePlace || !AnchorLayer(layer, voicePlace->position, clock))
            {
                ClearVirtualLayers();
                return false;
            }

            if (PlaysInstances())
            {
                for (const AmChannelInstanceID id : _instancesMap | std::views::keys)
                {
                    const InstanceStart place = data.GetInstancePlace(id);
                    AM_UNUSED(AnchorCursor(layer, layer.instances[id], place.position, clock, place.loopCount));
                }
            }

            layer.releasedLayerId = data.mixerLayerId;
            layer.seek = _realChannel.GetPendingSeek(data);
            _virtualLayers.push_back(std::move(layer));
        }

        return true;
    }

    void ChannelInternalState::Demote()
    {
        // Playing, fading-in and paused channels stay virtual with their layers; a paused one keeps them frozen until the
        // game resumes it. A channel fading toward a stop or a pause gets none: UpdateState() settles it Stopped, with
        // one Stop event, once its real channel is gone, since the fade cannot finish without a voice.
        // Provisional anchors from what the game thread knows; the Released event of each voice refines them to the exact
        // frame once its fade-out actually finishes rendering.
        const bool paused = _channelState == eChannelPlaybackState_Paused;
        const bool keepsPlace = paused || _channelState == eChannelPlaybackState_Playing || _channelState == eChannelPlaybackState_FadingIn;

        ClearVirtualLayers();

        // A switch container that is silent until its switch changes has no layer to capture, but is still there.
        if (keepsPlace)
            _virtual = CaptureLayers() && (!_virtualLayers.empty() || WaitsForSwitch());

        _virtualPaused = paused;

        _realChannel.Release();
    }

    bool ChannelInternalState::ResumeFrozen(AmTime fadeIn, AmUInt64 clock)
    {
        // The layers were frozen while paused: they run again from here, or from the frame the game asked for.
        const AmUInt64 now = _engine->GetMixer()->GetAudioClock();
        const bool scheduled = clock != kVoiceAsap && clock > now;
        LandSeeks(now);
        for (VirtualLayer& layer : _virtualLayers)
        {
            ReanchorLayer(layer, scheduled ? clock : now);
            layer.fadeIn = fadeIn; // For the voice it gets if it is promoted meanwhile.
        }

        _virtualPaused = false;

        // As on a real channel: it does not follow its switch before it is heard, and one without any sound does not wait.
        if (scheduled && !_virtualLayers.empty())
            EnterFadeIn(fadeIn, clock);
        else
            _channelState = eChannelPlaybackState_Playing;

        // It starts over, without any layer to resume.
        if (!_virtual)
        {
            _startFadeIn = fadeIn;
            if (scheduled)
                _scheduledStartFrame = clock;
        }

        if (!IsReal())
            _awaitsRealChannel = !_virtual;
        else if (!Promote(fadeIn))
        {
            SettleStopped();
            return false;
        }

        TriggerOnNextFrame(eChannelEvent_Resume);
        return true;
    }

    bool ChannelInternalState::Promote(AmTime fadeIn)
    {
        // The real channel did not follow the changes made while virtual.
        _realChannel._defaultGain = _gain;
        _realChannel._pitch = _pitch;

        // One that never got a place, because it was given a real channel right away, starts here.
        return _virtual ? ResumeVirtualLayers(fadeIn) : Play();
    }

    bool ChannelInternalState::ResumeVirtualLayers(AmTime fadeIn)
    {
        // The switch may have changed, and the clock reached the start or the end of a layer, since the last UpdateState().
        BeginVirtual();
        FollowSwitch();
        const AmUInt64 now = GetVirtualClock();
        LandSeeks(now);
        AdvanceVirtualLayers(now);
        if (DropEndedLayers(now))
        {
            EndVirtual();
            return false;
        }

        std::vector<RealChannelPlayOptions> options;
        for (VirtualLayer& layer : _virtualLayers)
        {
            const AmUInt64 anchorClock = layer.cursor.GetAnchorClock();

            RealChannelPlayOptions& layerOptions = options.emplace_back();
            layerOptions.seek = layer.seek;
            const AmUInt64 instanceClock = layer.justStarted ? kFrozenClock : now;
            for (const auto& [id, cursor] : layer.instances)
            {
                // 0 loops forever. One that is over still needs a pass, to end on its last frame.
                AmUInt32 passes = cursor.LoopsRemainingAt(instanceClock);
                if (layer.GetSound()->GetLoopCount() != 0)
                    passes = AM_MAX(passes, 1U);

                layerOptions.instanceStarts[id] = { cursor.PositionAt(instanceClock), passes };
            }

            RestoreInstanceCursors(layer, instanceClock);

            // With separate instances, the sound of the channel waits where it is.
            const AmUInt64 heardClock = layer.instances.empty() ? now : kFrozenClock;
            layerOptions.startPosition = layer.cursor.PositionAt(heardClock);
            if (layer.justStarted && anchorClock <= now)
            {
                // Its actual start: nothing to catch up with, and no fade but the one of the game.
                layerOptions.startPosition = layer.cursor.GetAnchorPosition();
                layerOptions.fadeIn = layer.fadeIn;
                AttachScheduledCommand(layerOptions);
                continue;
            }

            if (anchorClock > now)
            {
                // Scheduled to start later: the voice starts it then, as if the channel had always been real. One that starts in
                // the middle of a sound, because it was paused there, fades in shortly at least, not to click.
                const auto startsInside = [](const auto& instance)
                {
                    return instance.second.position != 0;
                };
                const bool resumes = layerOptions.startPosition != 0 || std::ranges::any_of(layerOptions.instanceStarts, startsInside);
                layerOptions.startPositionClock = anchorClock;
                layerOptions.startFrame = anchorClock;
                layerOptions.fadeIn = resumes ? AM_MAX(layer.fadeIn, kStealFade) : layer.fadeIn;
            }
            else
            {
                // The voice may run at another rate than the cursor did: it only catches up from here.
                layerOptions.startPositionClock = now;
                layerOptions.fadeIn = AM_MAX(fadeIn, GetFadeLeft(layer, now));
            }

            AttachScheduledCommand(layerOptions);

            // A finite loop count keeps counting down while virtual: resume with the passes left now, not the full count.
            if (layer.GetSound()->IsLoop() && layer.GetSound()->GetLoopCount() != 0)
                layer.passesLeft = AM_MAX(layer.cursor.LoopsRemainingAt(heardClock), 1U);
        }

        if (PlaysInstances())
            PublishInstanceSnapshot();

        // Without any layer, the switch container still waits for its switch, on a real channel now.
        std::vector<VirtualLayer> layers = std::exchange(_virtualLayers, {});
        _virtual = false;
        if (layers.empty() || StartVoices(layers, options))
            return true;

        return PlaysAll() && StartNextVoice(std::move(layers.front()), std::move(options.front()));
    }

    bool ChannelInternalState::StartNextVoice(VirtualLayer failed, RealChannelPlayOptions options)
    {
        // Whether the collection was about to start with this sound: the next one then starts in its place.
        const bool starts = failed.justStarted || options.startFrame != kVoiceAsap;
        if (!starts)
            options.fadeIn = 0.0;

        options.startPosition = 0;
        options.startPositionClock = kVoiceAsap;
        options.instanceStarts.clear();
        options.seek.reset();

        std::optional<VirtualLayer> next = SelectNextLayer(failed.GetSound());
        while (next)
        {
            std::vector<VirtualLayer> layers;
            layers.push_back(std::move(*next));
            if (StartVoices(layers, { options }))
                return true;

            next = SelectNextLayer(layers.front().GetSound());
        }

        // It played some of its sounds, and has no other left: that is its natural end.
        if (!starts)
            EndVirtual();

        return false;
    }

    bool ChannelInternalState::StartVoices(const std::vector<VirtualLayer>& layers, const std::vector<RealChannelPlayOptions>& options)
    {
        std::vector<SoundInstance*> instances;
        instances.reserve(layers.size());
        for (const VirtualLayer& layer : layers)
            instances.push_back(layer.CreateInstance());

        // On failure the layers that already started own (and delete) their instances: destroy only the others.
        std::vector<SoundInstance*> owned;
        const bool success = _realChannel.Play(instances, options, &owned);
        if (!success)
            for (SoundInstance* instance : instances)
                if (std::ranges::find(owned, instance) == owned.end())
                    SoundImpl::DestroyInstance(instance);

        return success;
    }

    bool ChannelInternalState::StartVirtual(std::vector<VirtualLayer> layers)
    {
        ClearVirtualLayers();

        _virtual = AddVirtualLayers(std::move(layers));
        return _virtual;
    }

    bool ChannelInternalState::AddVirtualLayers(std::vector<VirtualLayer> layers)
    {
        // A scheduled start is not heard before its frame.
        AmUInt64 clock = _engine->GetMixer()->GetAudioClock();
        if (_scheduledStartFrame != kVoiceAsap)
            clock = AM_MAX(clock, _scheduledStartFrame);

        for (VirtualLayer& layer : layers)
        {
            if (!AnchorLayer(layer, 0, clock))
                return false;

            layer.justStarted = true;
            layer.fadeIn = _startFadeIn;
            AnchorInstances(layer, clock);
        }

        // Without any layer, the channel has not started yet.
        if (!layers.empty())
        {
            _scheduledStartFrame = kVoiceAsap;
            _startFadeIn = 0.0;
        }

        std::ranges::move(layers, std::back_inserter(_virtualLayers));
        return true;
    }

    void ChannelInternalState::OnRealChannelsAssigned()
    {
        for (VirtualLayer& layer : _virtualLayers)
            layer.justStarted = false;
    }

    bool ChannelInternalState::PlaysAll() const
    {
        return _collection != nullptr && _collection->GetDefinition()->play_mode() == CollectionPlayMode_PlayAll;
    }

    void ChannelInternalState::AdvanceVirtualLayers(AmUInt64 clock)
    {
        if (!PlaysAll())
            return;

        // Several sounds may elapse at once. Without a next one, the last layer is left as it is: ended.
        while (!_virtualLayers.empty() && !_virtualLayers.front().justStarted && _virtualLayers.front().HasEnded(clock))
        {
            VirtualLayer& layer = _virtualLayers.front();
            const AmUInt64 endClock = layer.EndClock();

            // A sound that cannot keep its place does not take the rest of the collection with it.
            std::optional<VirtualLayer> next = SelectNextLayer(layer.GetSound());
            while (next && !AnchorLayer(*next, 0, endClock))
                next = SelectNextLayer(next->GetSound());

            if (!next)
                return;

            layer = std::move(*next);
            AnchorInstances(layer, endClock);
        }
    }

    bool ChannelInternalState::DropEndedLayers(AmUInt64 clock)
    {
        std::erase_if(
            _virtualLayers,
            [clock](const VirtualLayer& layer)
            {
                return !layer.justStarted && layer.HasEnded(clock);
            });

        return _virtualLayers.empty() && !WaitsForSwitch();
    }

    AmUInt64 ChannelInternalState::GetVirtualClock() const
    {
        const AmUInt64 now = _engine->GetMixer()->GetAudioClock();
        return _hasScheduledCommand ? AM_MIN(now, _scheduledCommandFrame) : now;
    }

    void ChannelInternalState::BeginVirtual()
    {
        if (_begun || !_virtual || (!Playing() && _channelState != eChannelPlaybackState_FadingIn))
            return;

        // A layer that just started may still get a voice in this frame, which then tells when it begins. A scheduled command
        // that comes first prevents the start, even when the clock went past both of them.
        const AmUInt64 now = _engine->GetMixer()->GetAudioClock();
        _begun = std::ranges::any_of(
            _virtualLayers,
            [this, now](const VirtualLayer& layer)
            {
                const AmUInt64 start = layer.cursor.GetAnchorClock();
                return !layer.justStarted && start <= now && (!_hasScheduledCommand || start < _scheduledCommandFrame);
            });

        // Deferred: this can run while the channel list is walked, and a callback may call Play(), which can evict a channel.
        if (_begun)
            TriggerOnNextFrame(eChannelEvent_Begin);
    }

    void ChannelInternalState::EndVirtual()
    {
        // Exactly like the natural end of a real channel (End then Stop): there is no voice to tell that it is done.
        _channelState = eChannelPlaybackState_Stopped;
        ClearVirtualLayers();
        TriggerOnNextFrame(eChannelEvent_End);
        TriggerStopOnce();
    }

    const SoundObject* ChannelInternalState::GetPlayingObject() const
    {
        if (_switchContainer != nullptr)
            return static_cast<const SwitchContainer*>(_switchContainer);
        if (_collection != nullptr)
            return static_cast<const Collection*>(_collection);

        return static_cast<const Sound*>(_sound);
    }

    const ChannelPriority& ChannelInternalState::Priority() const
    {
        if (_priorityDirty)
        {
            const SoundObject* object = GetPlayingObject();
            AMPLITUDE_ASSERT(object != nullptr); // Should never fall in this case...
            _cachedPriority = {};
            if (object != nullptr)
                _cachedPriority = { object->GetPriority().GetValue(), GetGain() * _distanceGain.value_or(1.0f) };

            _priorityDirty = false;
        }

        return _cachedPriority;
    }

    void ChannelInternalState::UpdatePriority(AmReal32 distanceGain)
    {
        // Two moving sounds at about the same distance would otherwise take the real channel of each other all the time.
        constexpr AmReal32 kMinChange = 0.1f;

        if (!_distanceGain ||
            (distanceGain != *_distanceGain &&
             (distanceGain <= 0.0f || std::abs(distanceGain - *_distanceGain) >= kMinChange * *_distanceGain)))
        {
            _distanceGain = distanceGain;
            _priorityDirty = true;
        }

        const SoundObject* object = GetPlayingObject();
        if (object != nullptr && object->GetPriority().GetValue() != _cachedPriority.priority)
            _priorityDirty = true;
    }

    void ChannelInternalState::UpdateDopplerFactors(AmTime deltaTime)
    {
        // The instances of a channel are at locations of their own, but all of them play at the pitch of the channel.
        if (_instancingEnabled)
        {
            _dopplerFactors.clear();
            return;
        }

        const AmReal32 soundSpeed = _engine->GetSoundSpeed();
        const AmVector3 velocity = _entity.Valid() ? _entity.GetVelocity() : _motion.GetVelocity();

        // Games often move their objects at another rate than the engine frames, which makes the velocities uneven.
        const auto smoothing = static_cast<AmReal32>(1.0 - std::exp(-deltaTime / kDopplerSmoothingTime));

        for (auto&& listener : _engine->GetState()->listener_list)
        {
            if (listener.GetId() == kAmInvalidObjectId)
                continue;

            // Faster than sound: the game most likely placed one of them somewhere else, which should not be heard as a movement.
            const bool teleported = Length(velocity) > soundSpeed || Length(listener.GetVelocity()) > soundSpeed;

            AmReal32 target = 1.0f;
            if (!teleported)
                target = ComputeDopplerFactor(
                    Sub(GetLocation(), listener.GetLocation()), velocity, listener.GetVelocity(), soundSpeed, _engine->GetDopplerFactor());

            if (const auto [it, inserted] = _dopplerFactors.try_emplace(listener.GetId(), target); !inserted)
                it->second += (target - it->second) * smoothing;
        }
    }

    void ChannelInternalState::AdvanceFrame(AmTime deltaTime)
    {
        // Before the paused/stopped early out: property changes made while paused still have to reach the mixer.
        FlushInstanceSnapshot();

        if (!_entity.Valid())
            _motion.Update(_location, deltaTime);

        // StartExpected() settles the command of a channel about to start.
        if (HasDueCommand() && !IsStartExpected())
            ActivateScheduledCommand();

        // Skip paused and stopped channels
        if (_channelState == eChannelPlaybackState_Paused || _channelState == eChannelPlaybackState_Stopped)
            return;

        // Real channels are handed out right after this: a channel still virtual on the next frame lost, and one with a
        // scheduled start keeps competing until that frame.
        if (_awaitsRealChannel)
            _awaitsRealChannel = _scheduledStartFrame != kVoiceAsap && _scheduledStartFrame > _engine->GetAudioClock();

        const AmTime currentTime = _engine->GetTotalTime();

        UpdateDopplerFactors(deltaTime);

        // Update Room gains
        if (_room.Valid())
        {
            AmReal32 gain = 0.0f;

            if (const AmReal32 roomVolume = _room.GetVolume(); roomVolume >= kEpsilon)
            {
                const AmVector3& location = GetLocation();
                const AmVector3& closestPoint = _room.GetShape().GetClosestPoint(location);

                // Avoid division by zero by shifting the attenuation by 1.0f
                const AmReal32 distance = Length(Sub(location, closestPoint)) + 1.0f;

                gain = 1.0f / (distance * distance);
            }

            _roomGains[_room.GetId()] = _room.GetGain() * gain;
        }

        // A virtual channel follows its switch from UpdateState(), before it looks for the layers that ended.
        if (IsReal())
            FollowSwitch();

        // Fades render in the voice; the channel only needs to know when a fade-in is over.
        if (_channelState == eChannelPlaybackState_FadingIn && currentTime >= _fadeInEndTime)
            _channelState = eChannelPlaybackState_Playing;
    }

    void ChannelInternalState::FollowSwitch()
    {
        if (_switchContainer == nullptr || _channelState == eChannelPlaybackState_FadingIn ||
            _channelState == eChannelPlaybackState_FadingOut)
            return;

        const auto switchStateId = _switchContainer->GetSwitch()->GetState().m_id;
        if (switchStateId == kAmInvalidObjectId || switchStateId == _playingSwitchContainerStateId ||
            _switchContainer->GetDefinition()->update_behavior() != SwitchContainerUpdateBehavior_UpdateOnChange)
            return;

        const std::vector<SwitchContainerItem>& previousItems = _switchContainer->GetSoundObjects(_playingSwitchContainerStateId);
        std::vector<SwitchContainerItem> nextItems = _switchContainer->GetSoundObjects(switchStateId);

        // Build a map for faster layer lookup, before the outgoing items' layers are faded out. Several items can play the
        // same sound object: each of them takes its own layer out of the map. A virtual layer is known by its index.
        std::unordered_multimap<AmObjectID, AmUInt32> soundToLayer;
        if (_virtual)
        {
            for (AmUInt32 index = 0; index < _virtualLayers.size(); ++index)
                soundToLayer.emplace(_virtualLayers[index].GetSettings().m_id, index);
        }
        else
        {
            for (const auto& [layerId, layerData] : _realChannel._layers)
                if (!layerData.stopping)
                    soundToLayer.emplace(layerData.soundInstance->GetSettings().m_id, layerId);
        }

        std::vector<AmUInt32> droppedLayers;
        for (const auto& item : previousItems)
        {
            const auto layer = soundToLayer.extract(item.m_id);

            if (item.m_continueBetweenStates)
            {
                auto it = std::find_if(
                    nextItems.begin(), nextItems.end(),
                    [id = item.m_id](const SwitchContainerItem& nextItem)
                    {
                        return nextItem.m_id == id;
                    });

                if (it != nextItems.end())
                {
                    nextItems.erase(it);
                    continue;
                }
            }

            if (layer.empty())
                continue;

            // Old layers finish on their own and are forgotten on their Finished event. Virtual ones have nothing to fade.
            if (_virtual)
                droppedLayers.push_back(layer.mapped());
            else
                _realChannel.FadeOutLayer(layer.mapped(), item.m_fadeOutDuration, item.m_fadeOutAlgorithm);
        }

        _previousSwitchContainerStateId = _playingSwitchContainerStateId;
        if (_virtual)
        {
            std::ranges::sort(droppedLayers, std::greater{});
            for (const AmUInt32 index : droppedLayers)
                _virtualLayers.erase(_virtualLayers.begin() + index);

            AM_UNUSED(AddVirtualLayers(BuildSwitchLayers(nextItems)));
        }
        else
        {
            PlaySwitchContainerState(nextItems, true);
        }

        _playingSwitchContainerStateId = switchStateId;

        _channelState = eChannelPlaybackState_Playing;
    }

    AmObjectID ChannelInternalState::GetPlayingObjectId() const
    {
        if (_switchContainer)
            return _switchContainer->GetId();
        if (_collection)
            return _collection->GetId();
        if (_sound)
            return _sound->GetId();

        return kAmInvalidObjectId;
    }

    void ChannelInternalState::SetObstruction(AmReal32 obstruction)
    {
        _obstruction = obstruction;

        if (!Valid())
            return;

        _realChannel.SetObstruction(obstruction);
    }

    void ChannelInternalState::SetOcclusion(AmReal32 occlusion)
    {
        _occlusion = occlusion;

        if (!Valid())
            return;

        _realChannel.SetOcclusion(occlusion);
    }

    AmReal32 ChannelInternalState::GetDopplerFactor(AmListenerID listener) const
    {
        return _dopplerFactors.contains(listener) ? _dopplerFactors.at(listener) : 1.0f;
    }

    AmReal32 ChannelInternalState::GetRoomGain(AmRoomID room) const
    {
        return _roomGains.contains(room) ? _roomGains.at(room) : 0.0f;
    }

    void ChannelInternalState::FillScene(LayerScene& scene) const
    {
        scene.location = GetLocation();
        scene.entity.CopyFrom(_entity.Valid() ? _entity.GetState() : nullptr);
        scene.listener.CopyFrom(_activeListener.Valid() ? _activeListener.GetState() : nullptr);

        scene.roomCount = 0;
        const auto addRoom = [this, &scene](const Room& room) -> AmUInt32
        {
            if (!room.Valid())
                return LayerScene::kNoRoom;

            for (AmUInt32 i = 0; i < scene.roomCount; ++i)
                if (scene.rooms[i].state.GetId() == room.GetId())
                    return i;

            if (scene.roomCount == scene.rooms.size())
                scene.rooms.emplace_back();

            LayerScene::SceneRoom& copy = scene.rooms[scene.roomCount];
            copy.state.CopyFrom(room.GetState());
            copy.gain = GetRoomGain(room.GetId());
            return scene.roomCount++;
        };

        scene.channelRoom = addRoom(_room);

        const AmUInt32 entityRoom = _entity.Valid() ? addRoom(_entity.GetRoom()) : LayerScene::kNoRoom;
        if (entityRoom != LayerScene::kNoRoom)
            scene.entity.SetRoom(Room(&scene.rooms[entityRoom].state));

        {
            const std::lock_guard<std::mutex> lock(_instanceSnapshotState.publishedMutex);
            scene.instances = _instanceSnapshotState.published;
        }

        scene.instanceRooms.clear();
        for (const ChannelInstanceData& instance : scene.instances->instances)
            scene.instanceRooms.push_back(addRoom(instance.room));
    }

    void ChannelInternalState::PublishScene()
    {
        // Held so that no instance pipeline is attached or detached meanwhile.
        const std::lock_guard<std::recursive_mutex> lock(_instanceSnapshotState.mutex);
        _realChannel.PublishScene();
    }

    void ChannelInternalState::On(const eChannelEvent event, ChannelEventCallback callback, void* userData)
    {
        if (!IsAlive())
            return;

        if (_eventsMap[event] == nullptr)
            _eventsMap[event] = ampoolshared(eMemoryPoolKind_Engine, ChannelEventListener);

        _eventsMap[event]->Add(callback, userData);
    }

    void ChannelInternalState::Trigger(eChannelEvent event)
    {
        if (!IsAlive())
            return;

        if (_eventsMap[event] == nullptr)
            _eventsMap[event] = ampoolshared(eMemoryPoolKind_Engine, ChannelEventListener);

        // Held: a callback may call Play(), which can take this very channel and reset it.
        const std::shared_ptr<ChannelEventListener> listener = _eventsMap[event];
        listener->Call(this);
    }

    void ChannelInternalState::TriggerBegin()
    {
        // The game was told that the channel stopped before the audio thread got to start its voice: it never begins. A Stop
        // that is still queued fires after this.
        const bool isStopQueued = std::ranges::find(_pendingEvents, eChannelEvent_Stop) != _pendingEvents.end() ||
            (_deferredEvents & (1U << static_cast<AmUInt32>(eChannelEvent_Stop))) != 0;
        if (_stopFired && !isStopQueued)
            return;

        // The channel began while virtual, but the event is still queued: it has to come before the ones of the voice.
        const auto pending = std::ranges::find(_pendingEvents, eChannelEvent_Begin);
        if (pending != _pendingEvents.end())
            _pendingEvents.erase(pending);
        else if (_begun)
            return;

        // First: a callback may call Play(), which can take this very channel and reset it.
        _begun = true;
        Trigger(eChannelEvent_Begin);
    }

    void ChannelInternalState::UpdateState()
    {
        switch (_channelState)
        {
        case eChannelPlaybackState_SwitchingState:
        case eChannelPlaybackState_Paused:
        case eChannelPlaybackState_Stopped:
        case eChannelPlaybackState_Pending:
            break;

        case eChannelPlaybackState_FadingOut:
            if (_targetFadeOutState == eChannelPlaybackState_Paused)
            {
                if (!Valid() || _realChannel._layers.empty())
                {
                    SettleStopped();
                }
                else if (_realChannel.Paused())
                {
                    _channelState = eChannelPlaybackState_Paused;
                    _realGain = 0.0f;

                    // Deferred: this runs inside EraseFinishedSounds' channel-list iteration, and a callback that
                    // calls Play() with a full pool could otherwise evict list->back() and disturb the iterator.
                    TriggerOnNextFrame(eChannelEvent_Pause);
                }

                break;
            }

            [[fallthrough]];
        case eChannelPlaybackState_FadingIn:
        case eChannelPlaybackState_Playing:
            if (!IsAlive())
            {
                SettleStopped();
            }
            else if (IsReal())
            {
                if (!_realChannel.Playing() && (_channelState == eChannelPlaybackState_FadingOut || !WaitsForSwitch()))
                    SettleStopped();
            }
            else if (!_virtual)
            {
                // It could not keep its place (a file still loading): it stops at once, unless it just started and has not
                // competed for a real channel yet.
                if (!_awaitsRealChannel)
                    SettleStopped();
            }
            else
            {
                BeginVirtual();

                // First: a container whose last layer just ended may have others to play in the new state.
                FollowSwitch();

                const AmUInt64 clock = GetVirtualClock();
                LandSeeks(clock);
                AdvanceVirtualLayers(clock);
                if (DropEndedLayers(clock))
                    EndVirtual();
            }
            break;
        default:
            AMPLITUDE_ASSERT(false);
        }
    }

    void ChannelInternalState::HaltInternal()
    {
        BeginVirtual();

        // An immediate stop overrides a scheduled one, and a start that has not happened yet.
        _hasScheduledCommand = false;
        _startExpected = false;
        _awaitsRealChannel = false;

        if (!Valid())
        {
            // A virtual channel (real from the start, or already demoted) has nothing rendering to fade: it stops
            // at once, the same way an explicit Stop() always settles exactly one Stop event.
            if (IsAlive())
            {
                ClearVirtualLayers();
                _channelState = eChannelPlaybackState_Stopped;
                _stopEventPending = false;
                TriggerStopOnce();
            }

            return;
        }

        if (_realChannel.Halt())
        {
            _channelState = eChannelPlaybackState_Stopped;

            // An immediate halt fires its own Stop right below; a stale fade-out event for a stop fade this halt
            // superseded must not fire a second one.
            _stopEventPending = false;
            TriggerStopOnce();
        }
    }

    const AmString& ChannelInternalState::GetFaderName() const
    {
        return _faderName;
    }

    bool ChannelInternalState::IsFadingOutToStopped() const
    {
        return _channelState == eChannelPlaybackState_FadingOut && _targetFadeOutState == eChannelPlaybackState_Stopped;
    }

    bool ChannelInternalState::WaitsForSwitch() const
    {
        return _switchContainer != nullptr && _playingSwitchContainerStateId != kAmInvalidObjectId &&
            _switchContainer->GetDefinition()->update_behavior() == SwitchContainerUpdateBehavior_UpdateOnChange &&
            _switchContainer->GetSoundObjects(_playingSwitchContainerStateId).empty();
    }

    void ChannelInternalState::SettleStopped()
    {
        _channelState = eChannelPlaybackState_Stopped;

        // Every path to Stopped owes exactly one Stop event: a stop fade that overrode a pause fade, a voice that
        // errored or finished while priming, a paused channel that lost its layers. TriggerStopOnce() dedups.
        _stopEventPending = false;
        TriggerStopOnce();
    }

    void ChannelInternalState::TriggerStopOnce()
    {
        if (_stopFired)
            return;

        _stopFired = true;
        TriggerOnNextFrame(eChannelEvent_Stop);
    }

    void ChannelInternalState::OnVoiceFadedOut(
        AmUInt32 mixerLayerId, eVoiceFadeTarget target, AmUInt64 frame, const StreamPlace::Value& place)
    {
        // A layer already on its way out (a switch change, a steal) says nothing about the channel's own commands.
        const bool departing = _realChannel.IsLayerStopping(mixerLayerId);

        // The voice finished the fade of a scheduled command before the frame update noticed the clock got there.
        if (_hasScheduledCommand && !departing &&
            ((target == eVoiceFadeTarget::Stopped && _scheduledTarget == eChannelPlaybackState_Stopped) ||
             (target == eVoiceFadeTarget::Paused && _scheduledTarget == eChannelPlaybackState_Paused)))
            ActivateScheduledCommand();

        switch (target)
        {
        case eVoiceFadeTarget::Paused:
            if (_channelState == eChannelPlaybackState_FadingOut && _targetFadeOutState == eChannelPlaybackState_Paused)
                _realChannel.MarkLayerPaused(mixerLayerId);
            break;

        case eVoiceFadeTarget::Stopped:
            // The layer is forgotten on its Finished event; UpdateState() stops the channel when none is left.
            if (_stopEventPending && !departing)
            {
                _stopEventPending = false;
                TriggerStopOnce();
            }
            break;

        case eVoiceFadeTarget::Released:
            // This channel was demoted (or already virtual) and its voice just finished fading out for
            // virtualization: refine the provisional anchor Demote() took with the exact frame the voice reached.
            for (VirtualLayer& layer : _virtualLayers)
            {
                // Another voice, or a layer anchored again since the voice was released.
                if (layer.releasedLayerId != mixerLayerId)
                    continue;

                // The clock reached a seek during the fade: it lands at its own frame, wherever the voice was at the end.
                if (layer.seek && layer.seek->clock <= frame)
                    break;

                // A voice still waiting for its scheduled start is not heard before that frame.
                const AmUInt64 requested = _realChannel.GetRequestedStartFrame(mixerLayerId);
                if (const SoundInstance* instance = _realChannel.GetSoundInstance(mixerLayerId); instance != nullptr)
                    layer.passesLeft = GetPassesLeft(*instance, place.passesDone);

                AM_UNUSED(AnchorLayer(layer, place.position, requested != kVoiceAsap ? AM_MAX(frame, requested) : frame));
                break;
            }
            break;

        default:
            break;
        }
    }

    void ChannelInternalState::TriggerOnNextFrame(eChannelEvent event)
    {
        const AmUInt64 stateId = _channelStateId;
        _pendingEvents.push_back(event);
        const bool queued = _engine->OnNextFrame(
            [this, stateId, event](AmTime)
            {
                // The channel may have been reused in between (Reset() already cleared the pending events then).
                if (_channelStateId != stateId)
                    return;

                // TriggerBegin() may have fired it already.
                const auto it = std::ranges::find(_pendingEvents, event);
                if (it == _pendingEvents.end())
                    return;

                _pendingEvents.erase(it);
                Trigger(event);
            });

        // The engine's callback queue is full: the event waits on the channel and fires from EraseFinishedSounds().
        if (!queued)
        {
            _pendingEvents.pop_back();
            _deferredEvents |= 1U << static_cast<AmUInt32>(event);
        }
    }

    void ChannelInternalState::Evict(std::vector<OwedChannelEvent>& owedEvents)
    {
        Halt();

        // A sound that had nothing playing yet is not halted by Halt(), and still owes its Stop.
        if (!Stopped())
            SettleStopped();

        const auto owe = [this, &owedEvents](eChannelEvent event)
        {
            if (const auto it = _eventsMap.find(event); it != _eventsMap.end() && it->second != nullptr)
                owedEvents.push_back(it->second);
        };

        for (const eChannelEvent event : _pendingEvents)
            owe(event);

        for (AmUInt32 event = 0; event <= static_cast<AmUInt32>(eChannelEvent_Loop); ++event)
            if ((_deferredEvents & (1U << event)) != 0)
                owe(static_cast<eChannelEvent>(event));

        Remove();
        Reset();
    }

    void ChannelInternalState::DrainDeferredEvents()
    {
        const AmUInt64 stateId = _channelStateId;

        for (AmUInt32 event = 0; event <= static_cast<AmUInt32>(eChannelEvent_Loop); ++event)
        {
            const AmUInt32 bit = 1U << event;
            if ((_deferredEvents & bit) == 0)
                continue;

            _deferredEvents &= ~bit;
            Trigger(static_cast<eChannelEvent>(event));

            // The callback gave this channel to another sound: Evict() took care of the events left.
            if (_channelStateId != stateId)
                return;
        }
    }

    std::optional<VirtualLayer> ChannelInternalState::BuildSwitchLayer(const SwitchContainerItem& item)
    {
        const SwitchContainerDefinition* definition = _switchContainer->GetDefinition();

        SoundImpl* sound;
        std::span<const AmTagID> collectionTags;

        auto* collection = static_cast<CollectionImpl*>(_engine->GetCollectionHandle(item.m_id));
        if (collection != nullptr)
        {
            collectionTags = collection->GetTags();
            sound = SelectSound(*collection);
        }
        else
        {
            sound = static_cast<SoundImpl*>(_engine->GetSoundHandle(item.m_id));
        }

        if (!sound)
        {
            amLogError("Unable to find a sound object with id: " AM_ID_CHAR_FMT, item.m_id);
            return std::nullopt;
        }

        SoundInstanceSettings settings;
        settings.m_id = item.m_id;
        settings.m_kind = SoundKind::Switched;
        settings.m_busID = definition->bus();
        settings.m_attenuationID = definition->attenuation();
        settings.m_spatialization = definition->spatialization();
        settings.m_priority = _switchContainer->GetPriority();
        settings.m_gain = item.m_gain;
        settings.m_nearFieldGain = sound->GetNearFieldGain();
        settings.m_pitch = item.m_pitch;
        settings.m_loop = sound->IsLoop();
        settings.m_loopCount = sound->GetLoopCount();
        settings.m_effectID = definition->effect();
        settings.m_tags = UnionTags({ sound->GetTags(), collectionTags, _switchContainer->GetTags() });

        if (collection != nullptr)
        {
            const SoundInstanceSettings& entry = collection->GetSoundSettings(sound->GetId());
            settings.m_collectionGain = entry.m_gain;
            settings.m_collectionPitch = entry.m_pitch;
        }

        return VirtualLayer(sound, std::move(settings), static_cast<const EffectImpl*>(_switchContainer->GetEffect()), nullptr);
    }

    std::vector<VirtualLayer> ChannelInternalState::BuildSwitchLayers(const std::vector<SwitchContainerItem>& items)
    {
        std::vector<VirtualLayer> layers;
        layers.reserve(items.size());
        for (const SwitchContainerItem& item : items)
        {
            std::optional<VirtualLayer> layer = BuildSwitchLayer(item);
            if (!layer)
                return {};

            layers.push_back(std::move(*layer));
        }

        return layers;
    }

    SoundImpl* ChannelInternalState::SelectSound(CollectionImpl& collection)
    {
        return static_cast<SoundImpl*>(
            _entity.Valid() ? collection.SelectFromEntity(_entity, _realChannel._playedSounds)
                            : collection.SelectFromWorld(_realChannel._playedSounds));
    }

    std::optional<VirtualLayer> ChannelInternalState::SelectCollectionLayer()
    {
        SoundImpl* sound = SelectSound(*_collection);
        if (sound == nullptr)
        {
            amLogWarning("Collection %s did not select any sound to play.", _collection->GetDefinition()->name()->c_str());
            return std::nullopt;
        }

        return VirtualLayer(sound, sound->GetInstanceSettings(_collection), sound->GetInstanceEffect(_collection), _collection);
    }

    std::optional<VirtualLayer> ChannelInternalState::SelectNextLayer(const SoundImpl* played)
    {
        _realChannel.MarkAsPlayed(played);
        return _realChannel.AllSoundsHasPlayed() ? std::nullopt : SelectCollectionLayer();
    }

    bool ChannelInternalState::PlaySwitchContainerState(const std::vector<SwitchContainerItem>& items, bool entersState)
    {
        const std::vector<VirtualLayer> layers = BuildSwitchLayers(items);
        if (layers.empty())
            return false;

        std::vector<RealChannelPlayOptions> options(layers.size(), TakeStartOptions());
        for (std::size_t i = 0; entersState && i < items.size(); ++i)
        {
            // A longer fade asked by the game for the whole channel wins.
            if (items[i].m_fadeInDuration <= options[i].fadeIn)
                continue;

            options[i].fadeIn = items[i].m_fadeInDuration;
            options[i].fadeInFader = items[i].m_fadeInAlgorithm;
        }

        return StartVoices(layers, options);
    }

    AmObjectID ChannelInternalState::GetStartingSwitchState() const
    {
        const AmObjectID stateId = _switchContainer->GetSwitch()->GetState().m_id;
        return stateId != kAmInvalidObjectId ? stateId : _switchContainer->GetDefinition()->default_switch_state();
    }

    bool ChannelInternalState::PlaySwitchContainer()
    {
        AMPLITUDE_ASSERT(_switchContainer != nullptr);

        const SwitchContainerDefinition* definition = _switchContainer->GetDefinition();

        _faderName = definition->fader()->str();

        _channelState = eChannelPlaybackState_Playing;

        _playingSwitchContainerStateId = GetStartingSwitchState();
        const std::vector<SwitchContainerItem>& items = _switchContainer->GetSoundObjects(_playingSwitchContainerStateId);

        if (IsReal())
            return WaitsForSwitch() || PlaySwitchContainerState(items);

        if (WaitsForSwitch())
        {
            _virtual = true;
            return true;
        }

        std::vector<VirtualLayer> layers = BuildSwitchLayers(items);
        if (layers.empty())
            return false;

        _awaitsRealChannel = !StartVirtual(std::move(layers));
        return true;
    }

    bool ChannelInternalState::PlayCollection()
    {
        AMPLITUDE_ASSERT(_collection != nullptr);

        const CollectionDefinition* definition = _collection->GetDefinition();

        _faderName = definition->fader()->str();

        if (_channelState != eChannelPlaybackState_FadingIn && _channelState != eChannelPlaybackState_FadingOut)
            _channelState = eChannelPlaybackState_Playing;

        const bool isReal = IsReal();
        const RealChannelPlayOptions options = isReal ? TakeStartOptions() : RealChannelPlayOptions{};

        while (true)
        {
            std::optional<VirtualLayer> layer = SelectCollectionLayer();
            if (!layer)
                return false;

            const SoundImpl* sound = layer->GetSound();
            if (isReal)
            {
                SoundInstance* instance = layer->CreateInstance();
                if (_realChannel.Play(instance, kAmInvalidObjectId, options))
                    return true;

                SoundImpl::DestroyInstance(instance);
            }
            else
            {
                std::vector<VirtualLayer> layers;
                layers.push_back(std::move(*layer));
                if (StartVirtual(std::move(layers)))
                    return true;
            }

            // A sound that cannot start does not take the rest of a PlayAll collection with it.
            if (definition->play_mode() == CollectionPlayMode_PlayAll)
            {
                _realChannel.MarkAsPlayed(sound);
                if (!_realChannel.AllSoundsHasPlayed())
                    continue;
            }

            if (isReal)
                return false;

            // The files may be loaded by the time it gets a real channel: every sound can be selected again then.
            _realChannel.ClearPlayedSounds();
            _awaitsRealChannel = true;
            return true;
        }
    }

    bool ChannelInternalState::PrepareNextSound(AmUInt32 endedMixerLayerId)
    {
        // The sound may end inside the fade of a scheduled command, before the frame update noticed the clock got there.
        if (HasDueCommand())
            ActivateScheduledCommand();

        const bool pausing = _channelState == eChannelPlaybackState_FadingOut && _targetFadeOutState == eChannelPlaybackState_Paused;
        if (!pausing && !Paused())
            return !Stopped() && !IsFadingOutToStopped();

        // Resuming starts the next sound. The voice of this one may be paused on its last samples: it has to go now.
        _realChannel.StopMixerLayer(endedMixerLayerId);
        _startExpected = true;

        if (pausing)
        {
            _channelState = eChannelPlaybackState_Paused;
            TriggerOnNextFrame(eChannelEvent_Pause);
        }

        return false;
    }

    bool ChannelInternalState::PlaySound()
    {
        AMPLITUDE_ASSERT(_sound != nullptr);

        const SoundDefinition* definition = _sound->GetDefinition();

        _faderName = definition->fader()->str();

        _channelState = eChannelPlaybackState_Playing;

        if (!IsReal())
        {
            // A sound that starts virtual still has to end on time: its layer runs from now.
            std::vector<VirtualLayer> layers;
            layers.emplace_back(_sound, _sound->GetInstanceSettings(nullptr), _sound->GetInstanceEffect(nullptr), nullptr);
            AM_UNUSED(StartVirtual(std::move(layers)));
            return true;
        }

        SoundInstance* instance = _sound->CreateInstance();

        const RealChannelPlayOptions options = TakeStartOptions();

        const bool success = _realChannel.Play(instance, kAmInvalidObjectId, options);
        if (!success)
            SoundImpl::DestroyInstance(instance);

        return success;
    }

    void ChannelInternalState::EnableInstancing(eChannelInstanceMode mode)
    {
        const std::lock_guard<std::recursive_mutex> lock(_instanceSnapshotState.mutex);

        if (_instancingEnabled)
            return; // Already enabled

        SetInstancingState(true, mode);
    }

    void ChannelInternalState::DisableInstancing()
    {
        BeginVirtual(); // Before the lock: it queues an event on the engine.

        const std::lock_guard<std::recursive_mutex> lock(_instanceSnapshotState.mutex);

        if (!_instancingEnabled)
            return;

        DestroyInstances();

        // One snapshot says both: no instances, and no instancing.
        SetInstancingState(false, eChannelInstanceMode_Blended);
    }

    void ChannelInternalState::SetInstancingState(bool enabled, eChannelInstanceMode mode)
    {
        const std::lock_guard<std::recursive_mutex> lock(_instanceSnapshotState.mutex);

        _instancingEnabled = enabled;
        _instancingMode = mode;

        // The audio thread only learns about the state from the snapshot.
        PublishInstanceSnapshot();
    }

    void ChannelInternalState::DestroyInstances()
    {
        while (!_instances.empty())
        {
            ChannelInstanceInternalState& instance = _instances.front();
            instance.instance_node.remove();
            instance.Invalidate();
            _spareInstances.emplace_back(&instance);
        }

        _instancesMap.clear();
        UpdateVirtualInstances();
    }

    ChannelInstanceInternalState* ChannelInternalState::AddInstance(const AmVector3& location)
    {
        const std::lock_guard<std::recursive_mutex> lock(_instanceSnapshotState.mutex);

        if (!_instancingEnabled)
            return nullptr;

        if (_instancesMap.size() >= kAmMaxChannelInstances)
        {
            amLogWarning("Cannot add instance: maximum limit of %zu instances reached.", kAmMaxChannelInstances);
            return nullptr;
        }

        ChannelInstanceInternalState* instance = nullptr;
        if (_spareInstances.empty())
        {
            instance = ampoolnew(eMemoryPoolKind_Engine, ChannelInstanceInternalState, this);
        }
        else
        {
            instance = _spareInstances.back().release();
            _spareInstances.pop_back();
            instance->Reset();
        }

        instance->SetId(_nextInstanceId++);
        instance->SetGeneration(gChannelInstanceGeneration.fetch_add(1, std::memory_order_relaxed));

        instance->_location = location;
        instance->_previousLocation = location;

        // For separate mode, initialize cursor at 0 if channel is already playing
        // This allows instances to start at different points in time
        if (_instancingMode == eChannelInstanceMode_Separate && !_realChannel._layers.empty())
            instance->SetCursor(0);

        _instances.push_back(*instance);
        _instancesMap[instance->GetId()] = instance;
        UpdateVirtualInstances();

        PublishInstanceSnapshot();

        return instance;
    }

    void ChannelInternalState::RemoveInstance(AmChannelInstanceID instanceId)
    {
        BeginVirtual(); // Before the lock: it queues an event on the engine.

        const std::lock_guard<std::recursive_mutex> lock(_instanceSnapshotState.mutex);

        auto it = _instancesMap.find(instanceId);
        if (it == _instancesMap.end())
            return;

        ChannelInstanceInternalState* instance = it->second;
        instance->instance_node.remove();
        _instancesMap.erase(it);
        UpdateVirtualInstances();

        instance->Invalidate();
        _spareInstances.emplace_back(instance);

        PublishInstanceSnapshot();
    }

    void ChannelInternalState::ClearInstances()
    {
        BeginVirtual(); // Before the lock: it queues an event on the engine.

        const std::lock_guard<std::recursive_mutex> lock(_instanceSnapshotState.mutex);

        DestroyInstances();

        PublishInstanceSnapshot();
    }

    AmSize ChannelInternalState::GetInstanceCount() const
    {
        const std::lock_guard<std::recursive_mutex> lock(_instanceSnapshotState.mutex);

        // The map is the O(1) one: counting the intrusive list walks it.
        return _instancesMap.size();
    }

    void ChannelInternalState::FlushInstanceSnapshot()
    {
        if (_instanceSnapshotState.dirty.load(std::memory_order_acquire))
            PublishInstanceSnapshot();
    }

    void ChannelInternalState::PublishInstanceSnapshot()
    {
        const std::lock_guard<std::recursive_mutex> lock(_instanceSnapshotState.mutex);

        // Cleared before the rebuild: a property changed meanwhile marks it again and is published by the next flush.
        _instanceSnapshotState.dirty.store(false, std::memory_order_release);

#ifdef AM_TESTING
        ++_instanceSnapshotPublishCount;
#endif

        // Lazily allocate the cursor write-back slots. Only instanced channels pay for it. The audio thread reaches
        // them through the snapshot, so it never sees the pointer before the slots are initialized.
        if (_instancingEnabled && _instanceSnapshotState.cursors == nullptr)
        {
            _instanceSnapshotState.cursors = std::make_unique<ChannelInstanceCursorSlot[]>(kAmMaxChannelInstances);
            for (AmSize i = 0; i < kAmMaxChannelInstances; ++i)
            {
                _instanceSnapshotState.cursors[i].id.store(kAmInvalidObjectId, std::memory_order_relaxed);
                _instanceSnapshotState.cursors[i].cursor.store(0, std::memory_order_relaxed);
            }
        }

        // Drain audio-thread cursor write-backs into the authoritative states: each slot names its instance.
        if (_instanceSnapshotState.cursors != nullptr)
        {
            for (AmSize i = 0; i < kAmMaxChannelInstances; ++i)
            {
                const AmChannelInstanceID id = _instanceSnapshotState.cursors[i].id.load(std::memory_order_acquire);
                if (id == kAmInvalidObjectId)
                    continue;

                if (auto it = _instancesMap.find(id); it != _instancesMap.end())
                    it->second->SetCursor(_instanceSnapshotState.cursors[i].cursor.load(std::memory_order_acquire));
            }
        }

        // A new snapshot each time: the audio thread may still be reading the previous ones.
        const auto published = ampoolshared(eMemoryPoolKind_Engine, ChannelInstanceSnapshot);
        ChannelInstanceSnapshot& snapshot = *published;
        snapshot.instancingEnabled = _instancingEnabled;
        snapshot.instancingMode = _instancingMode;
        snapshot.cursorSlots = _instanceSnapshotState.cursors.get();

        snapshot.instances.reserve(_instancesMap.size());
        for (const auto& instance : _instances)
        {
            ChannelInstanceData data;
            data.instanceId = instance.GetId();
            data.location = instance.GetLocation();
            data.room = instance.GetRoom();
            data.weight = instance.GetWeight();
            data.computedGain = instance.GetComputedGain();
            data.cursor = instance.GetCursor();
            data.hasOrientation = instance.HasOrientation();
            if (data.hasOrientation)
                data.orientation = instance._orientation;

            data.hasObstruction = instance.HasObstruction();
            if (data.hasObstruction)
                data.obstruction = instance._obstruction;

            data.hasOcclusion = instance.HasOcclusion();
            if (data.hasOcclusion)
                data.occlusion = instance._occlusion;

            snapshot.instances.push_back(data);
        }

        // Re-pair the write-back slots with the new snapshot before publishing it. A slot hands its new owner the
        // cursor that owner already has: the previous owner's value would be drained into it by the next publish if
        // the audio thread did not write the slot in between.
        if (_instanceSnapshotState.cursors != nullptr)
        {
            for (AmSize i = 0; i < kAmMaxChannelInstances; ++i)
            {
                const bool owned = i < snapshot.instances.size();
                _instanceSnapshotState.cursors[i].cursor.store(owned ? snapshot.instances[i].cursor : 0, std::memory_order_release);
                _instanceSnapshotState.cursors[i].id.store(
                    owned ? snapshot.instances[i].instanceId : kAmInvalidObjectId, std::memory_order_release);
            }
        }

        {
            const std::lock_guard<std::mutex> lock(_instanceSnapshotState.publishedMutex);
            _instanceSnapshotState.published = published;
        }

        // Keep per-instance mixer pipelines in step with the published instances (game thread). Blended mode
        // and disabled instancing use the shared layer pipeline, so they sync with an empty list.
        if (_realChannel.Valid())
        {
            static const std::vector<ChannelInstanceData> kNoInstances;
            const bool separate = _instancingEnabled && _instancingMode == eChannelInstanceMode_Separate;
            _realChannel.SyncInstancePipelines(separate ? snapshot.instances : kNoInstances);
        }
    }

    std::vector<ChannelInstanceData> ChannelInternalState::GetPublishedInstanceSnapshot() const
    {
        const std::lock_guard<std::recursive_mutex> lock(_instanceSnapshotState.mutex);

        return _instanceSnapshotState.published->instances;
    }

    bool ChannelInternalState::GetPublishedInstancingEnabled() const
    {
        const std::lock_guard<std::recursive_mutex> lock(_instanceSnapshotState.mutex);

        return _instanceSnapshotState.published->instancingEnabled;
    }

    eChannelInstanceMode ChannelInternalState::GetPublishedInstancingMode() const
    {
        const std::lock_guard<std::recursive_mutex> lock(_instanceSnapshotState.mutex);

        return _instanceSnapshotState.published->instancingMode;
    }

    ChannelInstanceSnapshot ChannelInternalState::GetPublishedSnapshot() const
    {
        const std::lock_guard<std::recursive_mutex> lock(_instanceSnapshotState.mutex);

        return *_instanceSnapshotState.published;
    }

    std::unique_lock<std::recursive_mutex> ChannelInternalState::LockInstances() const
    {
        return std::unique_lock<std::recursive_mutex>(_instanceSnapshotState.mutex);
    }

    ChannelInstanceInternalState* ChannelInternalState::GetInstance(AmChannelInstanceID instanceId)
    {
        const std::lock_guard<std::recursive_mutex> lock(_instanceSnapshotState.mutex);

        auto it = _instancesMap.find(instanceId);
        return it != _instancesMap.end() ? it->second : nullptr;
    }

    const ChannelInstanceInternalState* ChannelInternalState::GetInstance(AmChannelInstanceID instanceId) const
    {
        const std::lock_guard<std::recursive_mutex> lock(_instanceSnapshotState.mutex);

        auto it = _instancesMap.find(instanceId);
        return it != _instancesMap.end() ? it->second : nullptr;
    }
} // namespace SparkyStudios::Audio::Amplitude
