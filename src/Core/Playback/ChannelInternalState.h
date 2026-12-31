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

#pragma once

#ifndef _AM_IMPLEMENTATION_CORE_PLAYBACK_CHANNEL_INTERNAL_STATE_H
#define _AM_IMPLEMENTATION_CORE_PLAYBACK_CHANNEL_INTERNAL_STATE_H

#include <array>
#include <atomic>
#include <compare>
#include <map>
#include <memory>
#include <mutex>
#include <optional>

#include <SparkyStudios/Audio/Amplitude/Core/Common.h>

#include <SparkyStudios/Audio/Amplitude/Core/Entity.h>
#include <SparkyStudios/Audio/Amplitude/Core/Memory.h>
#include <SparkyStudios/Audio/Amplitude/Core/Playback/Channel.h>
#include <SparkyStudios/Audio/Amplitude/Core/Playback/ChannelEventListener.h>
#include <SparkyStudios/Audio/Amplitude/Core/Playback/ChannelInstance.h>

#include <Core/MotionTracker.h>
#include <Core/Playback/ChannelInstanceInternalState.h>
#include <Core/Playback/VirtualLayer.h>
#include <SparkyStudios/Audio/Amplitude/Sound/Collection.h>
#include <SparkyStudios/Audio/Amplitude/Sound/Sound.h>
#include <SparkyStudios/Audio/Amplitude/Sound/Switch.h>
#include <SparkyStudios/Audio/Amplitude/Sound/SwitchContainer.h>

#include <Mixer/RealChannel.h>
#include <Mixer/Voice/Voice.h>
#include <Mixer/Voice/VoiceTypes.h>
#include <Utils/intrusive_list.h>

namespace SparkyStudios::Audio::Amplitude
{
    class SwitchImpl;
    class SoundImpl;
    class CollectionImpl;
    class SwitchContainerImpl;
    class EngineImpl;
    struct LayerScene;

    typedef fplutil::intrusive_list<class ChannelInternalState> ChannelList;

    /// The listener of an event whose channel was given to another sound before the event could fire.
    typedef std::shared_ptr<ChannelEventListener> OwedChannelEvent;

    /// What decides which sounds keep their channel. The members are compared in this order.
    struct ChannelPriority
    {
        AmReal32 priority = 0.0f; ///< The one of the sound object.
        AmReal32 audibility = 0.0f; ///< Its gain where its listener is. Only counts between equal priorities.

        auto operator<=>(const ChannelPriority&) const = default;
    };

    // Represents a sample that is playing on a channel.
    class ChannelInternalState
    {
    public:
        ChannelInternalState()
            : _engine(ResolveEngine())
            , _realChannel(this)
            , _channelState(eChannelPlaybackState_Stopped)
            , _switchContainer(nullptr)
            , _collection(nullptr)
            , _sound(nullptr)
            , _playingSwitchContainerStateId(kAmInvalidObjectId)
            , _previousSwitchContainerStateId(kAmInvalidObjectId)
            , _targetFadeOutState(eChannelPlaybackState_Stopped)
            , _fadeInEndTime(0.0)
            , _stopEventPending(false)
            , _stopFired(false)
            , _startExpected(false)
            , _pendingEvents()
            , _deferredEvents(0)
            , _virtualPaused(false)
            , _hasScheduledCommand(false)
            , _scheduledTarget(eChannelPlaybackState_Stopped)
            , _scheduledCommandFrame(kVoiceAsap)
            , _entity()
            , _userGain(1.0f)
            , _gain(1.0f)
            , _realGain(1.0f)
            , _pitch(1.0f)
            , _pitchWithoutDoppler(1.0f)
            , _cachedPriority()
            , _priorityDirty(true)
            , _location()
            , _channelStateId(kAmInvalidObjectId)
            , _dopplerFactors()
            , _instancingEnabled(false)
            , _instancingMode(eChannelInstanceMode_Blended)
            , _nextInstanceId(1)
            , _instances(&ChannelInstanceInternalState::instance_node)
            , _instancesMap()
            , _instanceSnapshotState()
        {}

        // Updates the state enum based on whether this channel is stopped, playing,
        // etc.
        void UpdateState();

        /**
         * @brief Called when a sound of a PlayAll collection ended and others are left.
         *
         * @param[in] endedMixerLayerId The mixer layer of the sound that ended.
         *
         * @return Whether the next sound can start now. When the channel is paused, or fading toward a pause, that sound
         * starts once the channel is resumed instead.
         */
        [[nodiscard]] bool PrepareNextSound(AmUInt32 endedMixerLayerId);

        // Remove this channel from all lists that it is a part of.
        void Remove();

        /**
         * @brief Resets this channel to its initial state.
         */
        void Reset();

        // Set the switch container playing on this channel. Note that when you set
        // the switch container, you also add this channel to the bus list that
        // corresponds to that switch container.
        void SetSwitchContainer(SwitchContainerImpl* switchContainer);

        // Get or set the collection playing on this channel. Note that when you set
        // the collection, you also add this channel to the bus list that
        // corresponds to that collection.
        void SetCollection(CollectionImpl* collection);

        // Get or set the sound playing on this channel. Note that when you set
        // the sound, you also add this channel to the bus list that
        // corresponds to that sound.
        void SetSound(SoundImpl* sound);

        [[nodiscard]] AM_INLINE SwitchContainerImpl* GetSwitchContainer() const
        {
            return _switchContainer;
        }

        [[nodiscard]] AM_INLINE CollectionImpl* GetCollection() const
        {
            return _collection;
        }

        [[nodiscard]] AM_INLINE SoundImpl* GetSound() const
        {
            return _sound;
        }

        void SetEntity(const Entity& entity);

        AM_INLINE Entity& GetEntity()
        {
            return _entity;
        }

        [[nodiscard]] AM_INLINE const Entity& GetEntity() const
        {
            return _entity;
        }

        void SetListener(const Listener& listener);

        AM_INLINE Listener& GetListener()
        {
            return _activeListener;
        }

        [[nodiscard]] AM_INLINE const Listener& GetListener() const
        {
            return _activeListener;
        }

        void SetRoom(const Room& room);

        AM_INLINE Room& GetRoom()
        {
            return _room;
        }

        [[nodiscard]] AM_INLINE const Room& GetRoom() const
        {
            return _room;
        }

        // Get the current state of this channel (playing, stopped, paused, etc.). This
        // is tracked manually because not all ChannelInternalStates are backed by
        // real channels.
        [[nodiscard]] AM_INLINE eChannelPlaybackState GetChannelState() const
        {
            return _channelState;
        }

        AM_INLINE eChannelPlaybackState SetChannelState(eChannelPlaybackState state)
        {
            return _channelState = state;
        }

        // Get or set the location of this channel
        AM_INLINE void SetLocation(const AmVector3& location)
        {
            // Entity scoped channel
            if (_entity.Valid())
                return;

            // World scoped channel
            _location = location;
            _motion.Place();
        }

        [[nodiscard]] AM_INLINE const AmVector3& GetLocation() const
        {
            // Entity scoped channel
            if (_entity.Valid())
                return _entity.GetLocation();

            // World scoped channel
            return _location;
        }

        // Play the sound associated to this channel.
        bool Play();

        // Marks the channel as waiting for the engine to start it on the next frame.
        void ExpectStart();

        // Starts a channel still waiting for its start. One stopped in between is left alone, and one paused in between
        // starts when it is resumed. Returns false only if the start failed.
        bool StartExpected();

        // Whether StartExpected() has something to start: it was neither stopped nor paused since it was played.
        [[nodiscard]] AM_INLINE bool IsStartExpected() const
        {
            return _startExpected && !Paused();
        }

        // Check if this channel is currently playing on a real or virtual channel.
        [[nodiscard]] bool Playing() const;

        // Check if this channel is currently stopped on a real or virtual channel.
        [[nodiscard]] bool Stopped() const;

        // Check if this channel is currently paused on a real or virtual channel.
        [[nodiscard]] bool Paused() const;

        // Set and query the user gain of this channel.
        AM_INLINE void SetUserGain(const AmReal32 user_gain)
        {
            _userGain = user_gain;
        }

        [[nodiscard]] AM_INLINE AmReal32 GetUserGain() const
        {
            return _userGain;
        }

        // Set and query the current gain of this channel.
        void SetGain(AmReal32 gain);

        [[nodiscard]] AM_INLINE AmReal32 GetGain() const
        {
            return _gain;
        }

        /**
         * @brief Sets the pitch of this channel.
         *
         * @param pitch The pitch, without the Doppler effect. A virtual channel follows the clock at this one.
         * @param dopplerFactor The factor of the Doppler effect, only heard on a real channel.
         */
        void SetPitch(AmReal32 pitch, AmReal32 dopplerFactor = 1.0f);

        [[nodiscard]] AmReal32 GetPitch() const;

        // Immediately stop the audio. May cause clicking.
        void Halt();

        // Pauses this channel.
        void Pause();

        // Resumes this channel if it is paused.
        void Resume();

        // Sets this channel's playback position, in milliseconds.
        bool SetPlaybackPosition(AmTime position, AmUInt64 clock = kVoiceAsap);

        // Gets this channel's current playback position, in milliseconds.
        [[nodiscard]] AmTime GetPlaybackPosition() const;

        // Fade in over the specified number of milliseconds.
        void FadeIn(AmTime duration, AmUInt64 clock = kVoiceAsap);

        // Fade out over the specified number of milliseconds.
        void FadeOut(AmTime duration, eChannelPlaybackState targetState = eChannelPlaybackState_Stopped, AmUInt64 clock = kVoiceAsap);

        // Schedules the first sample of a pending channel at a frame of the audio clock.
        bool ScheduleStart(AmUInt64 clock);

        // Devirtualizes a virtual channel. This transfers ownership of the given
        // channel's channel_id to this channel.
        void Devirtualize(ChannelInternalState* other);

        /**
         * @brief Fades this channel's voices out for virtualization (@c kStealFade) and anchors its virtual layers,
         * so it can keep being tracked as virtual once its real channel is taken away.
         *
         * Called on the channel losing its real channel, before the real channel id is handed to another.
         */
        void Demote();

        /**
         * @brief Restarts this channel on its (freshly assigned) real channel, where its virtual layers are. One that is
         * not virtual yet plays from its beginning.
         *
         * A virtual channel whose layers all ended meanwhile is not restarted: it fires End then Stop. One that waits for
         * its switch goes on waiting.
         *
         * @return @c true on success, @c false when nothing plays and nothing is awaited.
         */
        bool Promote(AmTime fadeIn = kStealFade);

        // Resumes a channel that was paused while virtual, from the position it froze at. With a frame of the audio clock that is
        // still to come, it stays there until then.
        bool ResumeFrozen(AmTime fadeIn, AmUInt64 clock);

        /**
         * @brief Anchors the cursor of a virtual layer: @p position is the source frame heard at audio-clock frame
         * @p clock.
         *
         * The cursor uses the pitch and speed of this moment; later changes while virtual are ignored. The Released event the
         * layer was waiting for, if any, does not refine it anymore.
         *
         * @return @c false, leaving the layer as it was, when its file is not loaded or has no frames.
         */
        bool AnchorLayer(VirtualLayer& layer, AmUInt64 position, AmUInt64 clock);

        /**
         * @brief Called once the real channels of a frame are handed out: a channel left without one is virtual for good, and
         * the layers it just started run from there.
         */
        void OnRealChannelsAssigned();

        /**
         * @brief Whether this channel keeps its place without a real channel. It can do so with no layer.
         */
        [[nodiscard]] AM_INLINE bool IsVirtual() const
        {
            return _virtual;
        }

        /**
         * @brief Tells whether this channel is too far from its listener to be heard (once per frame).
         *
         * @param[in] outOfRange Whether it cannot be heard because of its distance only.
         * @param[in] delta The time elapsed since the last frame, in milliseconds.
         */
        void SetOutOfRange(bool outOfRange, AmTime delta);

        /**
         * @brief Whether this real channel has been out of range for long enough to give its real channel back.
         *
         * Only while it plays: one that is paused or fading keeps its real channel.
         */
        [[nodiscard]] bool ShouldCull() const;

        /**
         * @brief Whether this channel is virtual and out of range: it must not be given a real channel.
         */
        [[nodiscard]] AM_INLINE bool IsCulled() const
        {
            return _outOfRange && _virtual && !IsReal();
        }

        /**
         * @brief Whether this channel can keep its place without a real channel: everything it plays, or may play if it did
         * not start yet, has to be loaded. Selects no sound.
         */
        [[nodiscard]] bool CanVirtualize() const;

        /**
         * @brief Whether the clock reached the scheduled Stop or Pause of this channel, which the next frame carries out: it must
         * not be given a real channel meanwhile.
         */
        [[nodiscard]] bool HasDueCommand() const;

        /**
         * @brief Makes this real channel virtual, and gives its real channel to a free virtual one.
         *
         * @param[in] freeVirtual The channel to give it to. It belongs to the list of free real channels from there.
         */
        void Virtualize(ChannelInternalState* freeVirtual);

        /**
         * @brief Gets the layers of a virtual channel.
         */
        [[nodiscard]] AM_INLINE const std::vector<VirtualLayer>& GetVirtualLayers() const
        {
            return _virtualLayers;
        }

        /**
         * @brief Drops the virtual layers: the channel is not virtual anymore.
         */
        void ClearVirtualLayers();

        // Returns the priority of this channel, from the one of the sound object it plays and from how loud it is.
        [[nodiscard]] const ChannelPriority& Priority() const;

        /**
         * @brief Checks if the priority cache is dirty.
         * @return true if priority needs recalculation.
         */
        [[nodiscard]] AM_INLINE bool IsPriorityDirty() const
        {
            return _priorityDirty;
        }

        /**
         * @brief Updates what the priority depends on, besides the gain of this channel.
         *
         * @param[in] distanceGain The gain the played object has at its distance to the listener.
         */
        void UpdatePriority(AmReal32 distanceGain);

        /**
         * @brief Update this channel data per frames.
         *
         * @param deltaTime The time elapsed since the last frame.
         */
        void AdvanceFrame(AmTime deltaTime);

        /**
         * @brief Follows how much each listener hears the pitch of this channel change because of their movements.
         *
         * @param deltaTime The time elapsed since the last frame.
         */
        void UpdateDopplerFactors(AmTime deltaTime);

        /**
         * @brief Measures the velocity from the next location on, and not from the last one.
         */
        AM_INLINE void RestartMotion()
        {
            _motion.Restart();
        }

        // Returns the real channel.
        AM_INLINE RealChannel& GetRealChannel()
        {
            return _realChannel;
        }

        [[nodiscard]] AM_INLINE const RealChannel& GetRealChannel() const
        {
            return _realChannel;
        }

        [[nodiscard]] AM_INLINE bool Valid() const
        {
            return IsAlive() && IsReal();
        }

        [[nodiscard]] AM_INLINE bool IsAlive() const
        {
            return _sound != nullptr || _collection != nullptr || _switchContainer != nullptr;
        }

        // Returns true if the real channel is valid.
        [[nodiscard]] AM_INLINE bool IsReal() const
        {
            return _realChannel.Valid();
        }

        [[nodiscard]] AmObjectID GetPlayingObjectId() const;

        [[nodiscard]] AM_INLINE AmUInt32 GetChannelStateId() const
        {
            return _channelStateId;
        }

        AM_INLINE void SetChannelStateId(AmUInt64 id)
        {
            _channelStateId = id;
        }

        /**
         * @brief Set the obstruction level of sounds played by this Channel.
         *
         * @param obstruction The obstruction amount. This is provided by the
         * game engine.
         */
        void SetObstruction(AmReal32 obstruction);

        /**
         * @brief Set the occlusion level of sounds played by this Channel.
         *
         * @param occlusion The occlusion amount. This is provided by the
         * game engine.
         */
        void SetOcclusion(AmReal32 occlusion);

        /**
         * @brief Get the Doppler factor of this sound for the given Listener.
         *
         * @param listener The listener to get the Doppler factor for.
         *
         * @return A Doppler factor value for the given Listener.
         */
        [[nodiscard]] AmReal32 GetDopplerFactor(AmListenerID listener) const;

        /**
         * @brief Gets the obstruction level given to the voices of this channel.
         */
        [[nodiscard]] AM_INLINE AmReal32 GetObstruction() const
        {
            return _obstruction;
        }

        /**
         * @brief Gets the occlusion level given to the voices of this channel.
         */
        [[nodiscard]] AM_INLINE AmReal32 GetOcclusion() const
        {
            return _occlusion;
        }

        [[nodiscard]] AmReal32 GetRoomGain(AmRoomID room) const;

        AM_INLINE void SetRoomGain(AmRoomID room, AmReal32 gain)
        {
            _roomGains[room] = gain;
        }

        /**
         * @brief Copies everything a mixer layer of this channel can read of the scene (game thread).
         *
         * @param[out] scene The scene to fill. What it held before is replaced.
         */
        void FillScene(LayerScene& scene) const;

        /**
         * @brief Hands the current scene to every mixer layer of this channel (game thread, once per frame).
         */
        void PublishScene();

        void HaltInternal();

        /**
         * @brief Gets the name of the fader used by this channel's transport fades.
         */
        [[nodiscard]] const AmString& GetFaderName() const;

        /**
         * @brief Called on the game thread when a voice of this channel finished a fade-out.
         *
         * @param mixerLayerId The mixer layer of the voice.
         * @param target What the fade-out ended in.
         * @param frame The audio-clock frame the fade reached zero at.
         * @param place Where the voice stopped in its source, for paused and released voices.
         */
        void OnVoiceFadedOut(AmUInt32 mixerLayerId, eVoiceFadeTarget target, AmUInt64 frame, const StreamPlace::Value& place);

        /**
         * @brief Triggers @p event at the start of the next engine frame, unless this channel was reused in between.
         */
        void TriggerOnNextFrame(eChannelEvent event);

        /**
         * @brief Registers a callback for a channel event.
         *
         * @param event The channel event.
         * @param callback The callback function.
         * @param userData The user data to pass to the callback.
         */
        void On(eChannelEvent event, ChannelEventCallback callback, void* userData = nullptr);

        void Trigger(eChannelEvent event);

        /**
         * @brief Triggers the Begin event when a voice starts, unless it, or the Stop event, already fired for the current play.
         *
         * Calls the game right away: not to be used while the channel list is walked.
         */
        void TriggerBegin();

        /**
         * @brief Checks whether a @c TriggerOnNextFrame() event is still queued and has not fired yet.
         *
         * A channel with pending events must not be recycled (its state reused by @c Reset()): the deferred
         * callback checks @c GetChannelStateId(), which @c Reset() zeroes, and would silently drop the event.
         */
        [[nodiscard]] AM_INLINE bool HasPendingEvents() const
        {
            return !_pendingEvents.empty() || _deferredEvents != 0;
        }

        /**
         * @brief Stops the sound of this channel and makes the channel as good as new, for another sound to take it.
         *
         * The voices of the old sound fade out on their own: the channel no longer knows them. Handles to the old sound
         * become invalid, and the channel is in no list anymore.
         *
         * @param[out] owedEvents Receives the events the old sound still has to fire, its Stop among them.
         */
        void Evict(std::vector<OwedChannelEvent>& owedEvents);

        /**
         * @brief Checks whether an event could not be queued for the next frame (the engine's callback queue was full)
         * and still waits for @c DrainDeferredEvents().
         */
        [[nodiscard]] AM_INLINE bool HasDeferredEvents() const
        {
            return _deferredEvents != 0;
        }

        /**
         * @brief Fires the events that could not be queued for the next frame. Called by the engine once per frame,
         * outside the channel list iteration.
         */
        void DrainDeferredEvents();

        /**
         * @brief Moves the channel into the fade of a scheduled Stop or Pause once the audio clock reached its frame.
         * Called every frame and when the voice reports the fade.
         */
        void ActivateScheduledCommand();

        /**
         * @brief Whether this channel plays a switch container which is silent until its switch goes to another state.
         */
        [[nodiscard]] bool WaitsForSwitch() const;

        /**
         * @brief Gets the object this channel plays: a switch container, a collection or a sound.
         */
        [[nodiscard]] const SoundObject* GetPlayingObject() const;

        // Whether this channel is currently fading out toward Stopped: Pause()/Resume()/FadeIn() must do nothing
        // while a stop fade owns the channel.
        [[nodiscard]] bool IsFadingOutToStopped() const;

        /**
         * @brief Enables multi-position instancing for this channel.
         *
         * @param mode The instance mode.
         */
        void EnableInstancing(eChannelInstanceMode mode);

        /**
         * @brief Disables multi-position instancing for this channel.
         */
        void DisableInstancing();

        /**
         * @brief Checks if instancing is enabled for this channel.
         *
         * @return @c true if instancing is enabled, @c false otherwise.
         *
         * @note Game thread: the audio thread reads the snapshot instead.
         */
        [[nodiscard]] AM_INLINE bool IsInstancingEnabled() const
        {
            return _instancingEnabled;
        }

        /**
         * @brief Gets the instancing mode.
         *
         * @return The current instancing mode.
         *
         * @note Game thread: the audio thread reads the snapshot instead.
         */
        [[nodiscard]] AM_INLINE eChannelInstanceMode GetInstancingMode() const
        {
            return _instancingMode;
        }

        /**
         * @brief Adds a new instance at the specified location.
         *
         * @param location The world-space location for the new instance.
         *
         * @return The internal state of the new instance.
         */
        ChannelInstanceInternalState* AddInstance(const AmVector3& location);

        /**
         * @brief Removes an instance by ID.
         *
         * @param instanceId The ID of the instance to remove.
         */
        void RemoveInstance(AmChannelInstanceID instanceId);

        /**
         * @brief Removes all instances.
         */
        void ClearInstances();

        /**
         * @brief Gets an instance by ID.
         *
         * @param instanceId The ID of the instance to retrieve.
         *
         * @return The internal state of the instance, or nullptr if not found.
         */
        [[nodiscard]] ChannelInstanceInternalState* GetInstance(AmChannelInstanceID instanceId);

        /**
         * @brief Gets an instance by ID (const version).
         *
         * @param instanceId The ID of the instance to retrieve.
         *
         * @return The internal state of the instance, or nullptr if not found.
         */
        [[nodiscard]] const ChannelInstanceInternalState* GetInstance(AmChannelInstanceID instanceId) const;

        /**
         * @brief Gets the number of active instances.
         *
         * @return The number of instances.
         */
        [[nodiscard]] AmSize GetInstanceCount() const;

        /**
         * @brief Gets the list of instances.
         *
         * @return Reference to the instance list.
         */
        [[nodiscard]] AM_INLINE ChannelInstanceList& GetInstances()
        {
            return _instances;
        }

        /**
         * @brief Gets the list of instances (const version).
         *
         * @return Const reference to the instance list.
         */
        [[nodiscard]] AM_INLINE const ChannelInstanceList& GetInstances() const
        {
            return _instances;
        }

        /**
         * @brief Gets the instance map.
         *
         * @return Reference to the instance map.
         */
        [[nodiscard]] AM_INLINE std::unordered_map<AmChannelInstanceID, ChannelInstanceInternalState*>& GetInstancesMap()
        {
            return _instancesMap;
        }

        /**
         * @brief Gets the instance map.
         *
         * @return Const reference to the instance map.
         */
        [[nodiscard]] AM_INLINE const std::unordered_map<AmChannelInstanceID, ChannelInstanceInternalState*>& GetInstancesMap() const
        {
            return _instancesMap;
        }

        /**
         * @brief Publishes an immutable snapshot of the current instances for the audio thread.
         *
         * Drains the cursor write-back slots, then builds a new snapshot from the authoritative instance list. The
         * audio thread gets it with the next scene of each mixer layer, see @c PublishScene.
         *
         * Instance operations and publishing belong to the game thread, the one that drives @c AdvanceFrame. The audio
         * thread takes no lock: it only ever reads the snapshot of its scene, and uses the cursor slots that snapshot
         * carries.
         *
         * @note Serialized with the instance container operations and with @c FlushInstanceSnapshot.
         * Must be called after every mutation of the instance containers. Changes to an instance's
         * published properties are batched instead, see @c InvalidateInstanceSnapshot.
         */
        void PublishInstanceSnapshot();

        /**
         * @brief Marks the published snapshot as stale after an instance property changed.
         *
         * The snapshot is rebuilt once by @c FlushInstanceSnapshot, so updating many instances
         * in a frame costs a single rebuild rather than one per setter.
         *
         * @note Not for the audio thread.
         */
        AM_INLINE void InvalidateInstanceSnapshot()
        {
            _instanceSnapshotState.dirty.store(true, std::memory_order_release);
        }

        /**
         * @brief Publishes the instance snapshot if an instance property changed since the last publish.
         *
         * @note Not for the audio thread. Called once per frame from @c AdvanceFrame.
         */
        void FlushInstanceSnapshot();

#ifdef AM_TESTING
        /**
         * @brief Gets how many snapshots have been published, to observe batching in tests.
         */
        [[nodiscard]] AM_INLINE AmUInt64 GetInstanceSnapshotPublishCountForTesting() const
        {
            return _instanceSnapshotPublishCount;
        }
#endif

        /**
         * @brief Gets a copy of the instances of the last published snapshot.
         *
         * @note Not for the audio thread.
         */
        [[nodiscard]] std::vector<ChannelInstanceData> GetPublishedInstanceSnapshot() const;

        /**
         * @brief Gets whether the last published snapshot says the channel is instanced.
         *
         * @note Not for the audio thread.
         */
        [[nodiscard]] bool GetPublishedInstancingEnabled() const;

        /**
         * @brief Gets the instancing mode of the last published snapshot.
         *
         * @note Not for the audio thread.
         */
        [[nodiscard]] eChannelInstanceMode GetPublishedInstancingMode() const;

        /**
         * @brief Gets a copy of the last published snapshot.
         *
         * The instancing state, the cursor slots and the instances all come from the same publish, which separate
         * calls to the getters above cannot promise.
         *
         * @note Not for the audio thread.
         */
        [[nodiscard]] ChannelInstanceSnapshot GetPublishedSnapshot() const;

        /**
         * @brief Locks the instances against being added or removed.
         *
         * Hold it for as long as @c GetInstances() is walked outside of the channel's own methods. Never taken by the
         * audio thread.
         */
        [[nodiscard]] std::unique_lock<std::recursive_mutex> LockInstances() const;

        // The node that tracks the location in the priority list.
        fplutil::intrusive_list_node priority_node;

        // The node that tracks the location in the free list.
        fplutil::intrusive_list_node free_node;

        // The node that tracks the list of sounds playing on a given bus.
        fplutil::intrusive_list_node bus_node;

        // The node that tracks the list of sounds playing on a given entity.
        fplutil::intrusive_list_node entity_node;

        // The node that tracks the list of sounds rendered by a given listener.
        fplutil::intrusive_list_node listener_node;

        // The node that tracks the list of sounds playing in a given room.
        fplutil::intrusive_list_node room_node;

    private:
        // Starts the sounds of a state together. Each one takes the fade-in of its entry when the switch entered that state.
        bool PlaySwitchContainerState(const std::vector<SwitchContainerItem>& items, bool entersState = false);

        // Moves a switch container to the current state of its switch, if it changed: items that continue keep their layer, the
        // others make way for the new ones. Real layers fade; virtual ones, which nobody hears, do not.
        void FollowSwitch();

        // Starts a channel that was paused before it ever started. It plays from its beginning.
        void ResumeExpectedStart(AmTime fadeIn, AmUInt64 clock);

        // Marks the channel as fading in, until the end of a fade that starts at the given frame of the audio clock.
        void EnterFadeIn(AmTime duration, AmUInt64 clock);

        // Hands the scheduled command over to voices about to start: they were not there when the game gave it.
        void AttachScheduledCommand(RealChannelPlayOptions& options) const;

        // Selects the sound of a switch container item, and describes how to play it. Empty when it has none.
        std::optional<VirtualLayer> BuildSwitchLayer(const SwitchContainerItem& item);

        // Same, for all the items of a state. Empty when one of them has no sound.
        std::vector<VirtualLayer> BuildSwitchLayers(const std::vector<SwitchContainerItem>& items);

        // Selects the next sound of the collection, and describes how to play it. Empty when there is none.
        std::optional<VirtualLayer> SelectCollectionLayer();

        // Same, once the given sound of a PlayAll collection is over or was skipped. Empty when all of them are.
        std::optional<VirtualLayer> SelectNextLayer(const SoundImpl* played);

        // Whether the channel plays the sounds of a collection one after the other.
        [[nodiscard]] bool PlaysAll() const;

        // Asks the scheduler of a collection for a sound this channel did not play yet.
        SoundImpl* SelectSound(CollectionImpl& collection);

        // Starts a voice for each layer, or none of them.
        bool StartVoices(const std::vector<VirtualLayer>& layers, const std::vector<RealChannelPlayOptions>& options);

        // Makes the channel virtual, with the given layers at their beginning. Fails when one of them cannot be anchored.
        bool StartVirtual(std::vector<VirtualLayer> layers);

        // Adds layers that start now, or at the scheduled start, to a virtual channel. Adds none when one cannot be anchored.
        bool AddVirtualLayers(std::vector<VirtualLayer> layers);

        // Makes a virtual layer of everything the real channel plays. Fails, with no layer, when one cannot be anchored.
        bool CaptureLayers();

        // Starts the voices of the virtual layers where their cursors are. The channel is not virtual anymore.
        bool ResumeVirtualLayers(AmTime fadeIn);

        // Starts a voice for the first sound of a PlayAll collection that can have one, after the given one could not. Settles
        // the channel when it already played some and none is left.
        bool StartNextVoice(VirtualLayer failed, RealChannelPlayOptions options);

        // Moves a virtual PlayAll collection to the sound it would play at the given clock. To call before DropEndedLayers().
        void AdvanceVirtualLayers(AmUInt64 clock);

        // Drops the virtual layers that ended at the given clock. Returns whether the channel ended with them.
        bool DropEndedLayers(AmUInt64 clock);

        // Gets the clock the layers of a virtual channel run until: once the audio clock reached a scheduled command, they do not
        // go past it. It is carried out later in the frame, unless the channel ended before it.
        [[nodiscard]] AmUInt64 GetVirtualClock() const;

        // Whether all the sounds of a collection can keep their place while virtual.
        [[nodiscard]] bool AreSoundsAnchorable(const CollectionImpl& collection) const;

        // Gets the state a switch container starts with.
        [[nodiscard]] AmObjectID GetStartingSwitchState() const;

        // Queues the Begin event of a virtual channel once the clock reached its start. To call before its layers change.
        void BeginVirtual();

        // Settles a virtual channel whose layers all ended.
        void EndVirtual();

        // Pauses a channel that has no real channel, by freezing its layers.
        void PauseVirtual();

        // Anchors a virtual layer and its instances at the given clock, where they are now. Cursors that are frozen, because the
        // channel is paused, did not move since their anchor.
        void ReanchorLayer(VirtualLayer& layer, AmUInt64 clock);

        // Anchors the cursor of a virtual layer at a clock, on the place it had at another one.
        void MoveAnchor(VirtualLayer& layer, AmUInt64 heardClock, AmUInt64 clock);

        // Gets the cursor a virtual layer has once it is moved to a source frame at a clock, with the passes it has left there. A
        // layer that starts later still starts then. Empty when the layer is over by that clock, or cannot be anchored.
        [[nodiscard]] std::optional<VirtualCursor> SeekCursor(const VirtualLayer& layer, AmUInt64 position, AmUInt64 clock) const;

        // Same, for the scheduled seek of a layer. Also empty when there is none, or when the clock did not reach it yet. The
        // sound of the channel does not play next to separate instances: it cannot seek then, as on a real channel.
        [[nodiscard]] std::optional<VirtualCursor> GetLandedSeek(const VirtualLayer& layer, AmUInt64 clock) const;

        // Gives a virtual layer the cursor of a seek. The Released event it was waiting for does not refine it anymore.
        void ApplySeek(VirtualLayer& layer, const VirtualCursor& cursor);

        // Applies the scheduled seeks the clock reached. To call before the layers are advanced, anchored again or dropped.
        void LandSeeks(AmUInt64 clock);

        // Seeks the only layer of a virtual channel.
        bool SeekVirtual(AmTime position, AmUInt64 clock);

        // Gets the playback position of the only layer of a virtual channel, in milliseconds.
        [[nodiscard]] AmTime GetVirtualPosition() const;

        // Gets what is left, in milliseconds, of the fade-in of a virtual layer at a clock.
        [[nodiscard]] AmTime GetFadeLeft(const VirtualLayer& layer, AmUInt64 clock) const;

        // Anchors a cursor on the sound of a layer. Without a count, a finite loop has all its passes left.
        bool AnchorCursor(
            const VirtualLayer& layer,
            VirtualCursor& cursor,
            AmUInt64 position,
            AmUInt64 clock,
            std::optional<AmUInt32> passesLeft = std::nullopt) const;

        // Whether instances are played separately, each at its own place, instead of the sound of the channel.
        [[nodiscard]] bool PlaysInstances() const;

        // Gives a virtual layer a cursor for each separate instance of the channel, and for these only. The ones that had none
        // start at the given clock, or with the layer if that is later. The layer goes on from its own place without any.
        void AnchorInstances(VirtualLayer& layer, AmUInt64 clock);

        // Same, for all the virtual layers, once instances were added or removed.
        void UpdateVirtualInstances();

        // Gives the separate instances the place they have in a virtual layer at the given clock, as if its voice had already
        // rendered them. To call before publishing, which reads these cursors. With several layers, the last one wins.
        void RestoreInstanceCursors(const VirtualLayer& layer, AmUInt64 clock);

        // Consumes what the game asked for the first start of the channel.
        RealChannelPlayOptions TakeStartOptions();

        // Settles the channel to Stopped from UpdateState() and fires the Stop event if it is still owed.
        void SettleStopped();

        // Fires eChannelEvent_Stop at most once per play: several paths can reach it for the same stop.
        void TriggerStopOnce();

        // Sets the instancing flag and mode, and publishes them. Takes the instance lock.
        void SetInstancingState(bool enabled, eChannelInstanceMode mode);

        // Destroys the instances without publishing. The caller holds the instance lock and publishes.
        void DestroyInstances();

        bool PlaySwitchContainer();
        bool PlayCollection();
        bool PlaySound();

        // Resolves the engine instance cached by new channel states.
        static EngineImpl* ResolveEngine();

        // The engine this channel belongs to. Valid until the engine instance is destroyed, which callers must only do after
        // deinitializing it.
        EngineImpl* _engine;

        // The real channel feeding the mixer with audio data.
        RealChannel _realChannel;

        // What this channel would be playing, tracked while it has no real channel of its own.
        std::vector<VirtualLayer> _virtualLayers;

        // Whether the channel keeps its place while it has no real channel. True even when it has no layer.
        bool _virtual = false;

        // Whether the channel is too far from its listener to be heard, and for how long without interruption.
        bool _outOfRange = false;
        AmTime _outOfRangeTime = 0.0;

        // Whether this channel is currently playing, stopped, fading out, etc.
        eChannelPlaybackState _channelState;

        // The collection of the sound being played on this channel.
        SwitchContainerImpl* _switchContainer;

        // The collection of the sound being played on this channel.
        CollectionImpl* _collection;

        // The sound source that was chosen from the sound collection.
        SoundImpl* _sound;

        AmObjectID _playingSwitchContainerStateId;
        AmObjectID _previousSwitchContainerStateId;

        // The name of the fader that shapes this channel's transport fades (the voice constructs it).
        AmString _faderName;

        // The target state of the fade out transition. Must be either Paused or Stopped.
        eChannelPlaybackState _targetFadeOutState;

        // The engine time at which the current audio-rate fade-in is expected to be over.
        AmTime _fadeInEndTime;

        // The audio-clock frame the pending channel was scheduled to start at; consumed by the first Play.
        AmUInt64 _scheduledStartFrame = kVoiceAsap;

        // The fade-in, in milliseconds, of a channel resumed before it started; consumed by its first voices or
        // virtual layers.
        AmTime _startFadeIn = 0.0;

        // Whether a Stop event is still owed once the voice's fade-out event arrives.
        bool _stopEventPending;

        // Whether eChannelEvent_Stop already fired for the current play. Reset in Play().
        bool _stopFired;

        // Whether eChannelEvent_Begin already fired, or is queued, for the current play. Only cleared in Reset(): a PlayAll
        // collection calls Play() for each of its sounds.
        bool _begun = false;

        // The channel was given to the game but has not started yet: cleared by Play() and by a stop.
        bool _startExpected;

        // A container that could not keep its place while virtual: it may still take a real channel before it stops.
        bool _awaitsRealChannel = false;

        // TriggerOnNextFrame() events queued but not fired yet, the oldest first.
        std::vector<eChannelEvent> _pendingEvents;

        // Events (one bit per eChannelEvent) that could not be queued because the engine's callback queue was full.
        // EraseFinishedSounds() drains them, so a full queue never loses a Stop or an End.
        AmUInt32 _deferredEvents;

        // A Stop or Pause the game scheduled at a future frame of the audio clock. The voice carries the command out at
        // that frame; until then the channel keeps its state (gains still update, Pause and Resume still work) and an
        // immediate Stop overrides it.
        bool _hasScheduledCommand;
        eChannelPlaybackState _scheduledTarget;
        AmUInt64 _scheduledCommandFrame;
        AmTime _scheduledCommandFade = 0.0;

        // The channel was paused when it lost its real channel: it stays virtual, with frozen layers, until it is
        // resumed.
        bool _virtualPaused;

        // The entity which is playing the sound of this channel.
        Entity _entity;

        // The listener currently rendering this channel.
        Listener _activeListener;

        // The room in which this channel is playing.
        Room _room;

        // The gain set by the user.
        AmReal32 _userGain;

        // The gain of this channel.
        AmReal32 _gain;
        AmReal32 _realGain;

        // The pitch of this channel, with and without the Doppler effect.
        AmReal32 _pitch;
        AmReal32 _pitchWithoutDoppler;

        // Kept for the voices started later: a mixer layer still has the values of the last voice it rendered.
        AmReal32 _obstruction = 0.0f;
        AmReal32 _occlusion = 0.0f;

        // Cached priority value to avoid recalculation
        mutable ChannelPriority _cachedPriority;
        mutable bool _priorityDirty;
        std::optional<AmReal32> _distanceGain;

        // The location of this channel's sound.
        AmVector3 _location;

        AmUInt64 _channelStateId;

        // Of a world scoped channel: an entity measures its own velocity.
        MotionTracker _motion;

        std::unordered_map<AmListenerID, AmReal32> _dopplerFactors;
        std::unordered_map<AmRoomID, AmReal32> _roomGains;

        std::map<eChannelEvent, std::shared_ptr<ChannelEventListener>> _eventsMap;

        /**
         * @brief Instance snapshot publication state.
         *
         * Elements are constructed in place by a single resize() at engine init and
         * never actually relocated; the move constructor only exists to satisfy the
         * vector's compile-time move-insertability requirement, and starts the buffers empty.
         */
        struct InstanceSnapshotState
        {
            InstanceSnapshotState() = default;
            InstanceSnapshotState(const InstanceSnapshotState&) = delete;
            InstanceSnapshotState& operator=(const InstanceSnapshotState&) = delete;
            InstanceSnapshotState(InstanceSnapshotState&& other) noexcept
                : cursors(std::move(other.cursors))
                , published(std::move(other.published))
                , dirty(other.dirty.load(std::memory_order_relaxed))
            {}
            InstanceSnapshotState& operator=(InstanceSnapshotState&& other) noexcept
            {
                cursors = std::move(other.cursors);
                published = std::move(other.published);
                dirty.store(other.dirty.load(std::memory_order_relaxed), std::memory_order_relaxed);
                return *this;
            }

            // Cursor write-back slots, allocated by the first publish of an instanced channel. Never freed while
            // the channel is alive, so the pointer carried by the snapshots stays valid.
            std::unique_ptr<ChannelInstanceCursorSlot[]> cursors;

            // The last published snapshot. Never changed once published: the scenes of the mixer layers share it.
            // The pointer is replaced with both @c mutex and @c publishedMutex held, and read with either.
            std::shared_ptr<const ChannelInstanceSnapshot> published = std::make_shared<const ChannelInstanceSnapshot>();

            // Held for a copy or a swap of the pointer only: a scene is filled with the locks of the mixer held, and
            // the mixer takes them while @c mutex is held.
            mutable std::mutex publishedMutex;

            // Set when an instance property changed since the snapshot was last published.
            std::atomic<bool> dirty{ false };

            // Serializes publishing and the instance containers. Never taken by the audio thread.
            mutable std::recursive_mutex mutex;
        };

        // Multi-position instancing
        bool _instancingEnabled;
        eChannelInstanceMode _instancingMode;
        // Never rewound: the audio thread matches cursors by instance id, so an id must not name two instances.
        AmChannelInstanceID _nextInstanceId;
        ChannelInstanceList _instances;
        std::unordered_map<AmChannelInstanceID, ChannelInstanceInternalState*> _instancesMap;
        // Removed instances, reused by the next ones: a ChannelInstance handle still reads the state it was created for.
        std::vector<AmUniquePtr<ChannelInstanceInternalState, eMemoryPoolKind_Engine>> _spareInstances;

        InstanceSnapshotState _instanceSnapshotState;

#ifdef AM_TESTING
        AmUInt64 _instanceSnapshotPublishCount = 0;
#endif
    };
} // namespace SparkyStudios::Audio::Amplitude

#endif // _AM_IMPLEMENTATION_CORE_PLAYBACK_CHANNEL_INTERNAL_STATE_H
