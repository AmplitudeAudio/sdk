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

#ifndef _AM_IMPLEMENTATION_MIXER_REAL_CHANNEL_H
#define _AM_IMPLEMENTATION_MIXER_REAL_CHANNEL_H

#include <memory>
#include <optional>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <SparkyStudios/Audio/Amplitude/Core/Playback/Channel.h>

#include <SparkyStudios/Audio/Amplitude/Sound/Collection.h>
#include <SparkyStudios/Audio/Amplitude/Sound/Fader.h>
#include <SparkyStudios/Audio/Amplitude/Sound/Sound.h>

#include <Core/Playback/ChannelInstanceInternalState.h>
#include <Mixer/Voice/VoiceTypes.h>

namespace SparkyStudios::Audio::Amplitude
{
    class SoundInstance;

    struct EngineInternalState;
    struct VoiceStreamSlot;
    class ChannelInternalState;

    class AmplimixImpl;
    struct SoundInstanceSettings;

    /**
     * @brief Gets the pitch a sound plays at: the one of its entry in a container, on top of the one of the channel.
     *
     * The pitch of the channel already is the one of a sound played on its own.
     *
     * @param[in] settings The settings of the sound instance.
     * @param[in] pitch The pitch of the channel.
     */
    [[nodiscard]] AmReal32 WithEntryPitch(const SoundInstanceSettings& settings, AmReal32 pitch);

    /**
     * @brief Where a separate-mode instance starts in a layer.
     */
    struct InstanceStart
    {
        AmUInt64 position = 0; ///< First source frame heard.
        AmUInt32 loopCount = 0; ///< Passes to play, counting the first one. 0 loops forever. Ignored by a sound that does not loop.
    };

    /**
     * @brief A seek that lands at a given frame of the audio clock.
     */
    struct ScheduledSeek
    {
        AmUInt64 position = 0; ///< Source frame heard from there.
        AmUInt64 clock = 0; ///< Audio-clock frame it lands at.
    };

    /**
     * @brief Options taken by @c RealChannel::Play for a layer.
     *
     * @c startPosition and @c startPositionClock let a fresh voice resume at a virtual cursor's live position;
     * @c startFrame is the audio-clock frame of the voice's first audible sample.
     */
    struct RealChannelPlayOptions
    {
        AmTime fadeIn = 0.0; ///< Milliseconds; forwarded to VoiceStartOptions::fadeIn.
        AmString fadeInFader; ///< Fader of fadeIn. Empty uses the fader of the channel.
        AmUInt64 startPosition = 0; ///< First source frame heard; forwarded to VoiceStartOptions::startPosition.
        AmUInt64 startPositionClock = kVoiceAsap; ///< Audio-clock frame startPosition was heard at, if any.
        AmUInt64 startFrame = kVoiceAsap;
        eVoiceCommandKind commandKind = eVoiceCommandKind::Stop; ///< Stop or Pause, given to the voice for commandFrame.
        AmUInt64 commandFrame = kVoiceAsap; ///< Audio-clock frame of the command; kVoiceAsap when there is none.
        AmTime commandFade = 0.0; ///< Milliseconds.
        std::unordered_map<AmChannelInstanceID, InstanceStart> instanceStarts; ///< The other instances start at the beginning.
        std::optional<ScheduledSeek> seek; ///< Given to the voice once it started.
    };

    /**
     * @brief A RealChannel represents a channel of audio on the mixer.
     *
     * Not all channels are backed by RealChannels. If there are more
     * channels of audio being played simultaneously than the mixer can handle,
     * the lowest priority channels will be virtualized. That is, they will no
     * longer have their audio mixed, but their GetGain value and position (and a few
     * other properties) will continue to be tracked.
     *
     * This class represents the real channel interface to the underlying audio
     * mixer backend being used.
     */
    class RealChannel
    {
        friend class ChannelInternalState;
        friend class AmplimixImpl;

    public:
        RealChannel();
        explicit RealChannel(ChannelInternalState* parent);

        /**
         * @brief Initialize this channel.
         */
        void Initialize(AmChannelID index);

        /**
         * @brief Gets the source frame at a playback position in milliseconds, clamped between 0 and @p length.
         */
        [[nodiscard]] static AmUInt64 ToSourceFrame(AmTime position, const SoundFormat& format, AmUInt64 length);

        /**
         * @brief Play all the sound instances on the real channel.
         *
         * On failure every layer this call created is removed, and the call returns @c false. The instances of the
         * layers that had already started are owned by the mixer (destroyed with their layer); they are appended to
         * @p owned so the caller destroys only the others.
         *
         * @param[in] instances The sound instances to play, one layer each.
         * @param[in] options The play options of each instance.
         * @param[out] owned When not null, receives the instances the mixer took ownership of on failure.
         *
         * @return @c true when every instance started.
         */
        bool Play(
            const std::vector<SoundInstance*>& instances,
            const std::vector<RealChannelPlayOptions>& options,
            std::vector<SoundInstance*>* owned = nullptr);

        /**
         * @brief Play the audio on the real channel.
         */
        bool Play(SoundInstance* sound, AmUInt32 layer = kAmInvalidObjectId, const RealChannelPlayOptions& options = {});

        /**
         * @brief Halt the real channel so it may be re-used. However, this virtual channel may still be considered playing.
         *
         * The per-layer overloads of Halt, Pause and Resume return @c false when the layer has no mixer layer (nothing is
         * posted); the channel-wide overloads skip such layers.
         */
        bool Halt(AmUInt32 layer);
        bool Halt();

        /**
         * @brief Fades every layer out for virtualization, over @c kStealFade (game thread).
         *
         * Unlike @c Halt, the layer's voice is released rather than stopped: its mixer layer (and @c id) stays
         * alive, fading toward silence, until the voice finishes on its own. The layer is marked @c stopping so it
         * no longer counts toward @c Playing() / @c Paused(), the same way a departing switch-container layer does.
         */
        void Release();

        /**
         * @brief Pause the real channel.
         */
        bool Pause(AmUInt32 layer);
        bool Pause();

        /**
         * @brief Resume the paused real channel.
         */
        bool Resume(AmUInt32 layer);
        bool Resume();

        /**
         * @brief Fades a stop or pause across every layer, rendered by each voice's audio-rate envelope.
         *
         * Unlike @c Halt / @c Pause, the layer keeps reporting "playing" until the voice posts the matching
         * @c eVoiceFadeTarget event: the channel only settles once the fade actually finished rendering.
         *
         * @param duration The fade duration, in milliseconds.
         * @param kind Either @c eVoiceCommandKind::Stop or @c eVoiceCommandKind::Pause.
         *
         * @return @c false when this channel has no layer to fade.
         */
        bool FadeOut(AmTime duration, eVoiceCommandKind kind, AmUInt64 clock = kVoiceAsap);

        /**
         * @brief Fades a single layer out to a stop, rendered by its voice's audio-rate envelope.
         *
         * Used by switch-container state transitions to fade out the layer of an outgoing item.
         *
         * @param layer The layer index to fade out.
         * @param duration The fade duration, in milliseconds.
         * @param fader The name of the fader that shapes the fade.
         */
        void FadeOutLayer(AmUInt32 layer, AmTime duration, const AmString& fader);

        /**
         * @brief Resumes every layer with an audio-rate fade-in.
         *
         * @param duration The fade duration, in milliseconds.
         *
         * @return @c false when this channel has no layer to resume.
         */
        bool ResumeWithFade(AmTime duration, AmUInt64 clock = kVoiceAsap);

        /**
         * @brief Marks the layer bound to @p mixerLayerId as paused (game-side mirror), once its voice's fade-out
         * finished with the @c eVoiceFadeTarget::Paused target.
         */
        void MarkLayerPaused(AmUInt32 mixerLayerId);

        /**
         * @brief Clears the paused flag on every layer.
         *
         * Used when a stop fade overrides a pause fade in progress, so paused layers stop reading as not playing. The
         * layers are not marked @c stopping: the channel stays @c FadingOut until every voice finishes.
         */
        void ClearAllLayersPaused();

        /**
         * @brief Seek the real channel to the given playback position.
         *
         * @param position The playback position in milliseconds.
         *
         * @return @c true on success, @c false otherwise.
         */
        bool Seek(AmTime position, AmUInt64 clock = kVoiceAsap);

        /**
         * @brief Gets the audio-clock frame a layer was scheduled to start at.
         *
         * @param[in] mixerLayerId The mixer layer id.
         *
         * @return The requested start frame, or @c kVoiceAsap when the layer was not scheduled or is unknown.
         */
        [[nodiscard]] AmUInt64 GetRequestedStartFrame(AmUInt32 mixerLayerId) const;

        /**
         * @brief Gets the sound instance played by a mixer layer, or null when this channel does not own it.
         *
         * @param[in] mixerLayerId The mixer layer id.
         */
        [[nodiscard]] const SoundInstance* GetSoundInstance(AmUInt32 mixerLayerId) const;

        /**
         * @brief Whether a layer is fading out on its own, after a halt, a steal or a switch change.
         *
         * @param[in] mixerLayerId The mixer layer id.
         */
        [[nodiscard]] bool IsLayerStopping(AmUInt32 mixerLayerId) const;

        /**
         * @brief Checks if the channel has a layer other than the given one, which is not on its way out.
         *
         * @param[in] mixerLayerId The mixer layer to ignore.
         */
        [[nodiscard]] bool HasOtherLayer(AmUInt32 mixerLayerId) const;

        /**
         * @brief Stops a single layer with the shortest fade.
         *
         * @param[in] mixerLayerId The mixer layer id.
         */
        void StopMixerLayer(AmUInt32 mixerLayerId);

        /**
         * @brief Get the current playback position.
         *
         * @return The current playback position in milliseconds.
         */
        [[nodiscard]] AmTime GetPlaybackPosition() const;

        void Destroy(AmUInt32 layer = kAmInvalidObjectId);

        /**
         * @brief Check if this channel is currently playing on a real channel.
         */
        [[nodiscard]] bool Playing(AmUInt32 layer) const;
        [[nodiscard]] bool Playing() const;

        /**
         * @brief Check if this channel is currently paused on a real channel.
         */
        [[nodiscard]] bool Paused(AmUInt32 layer) const;
        [[nodiscard]] bool Paused() const;

        /**
         * @brief Set the current GetGain of the real channel.
         */
        void SetGain(AmReal32 gain);
        void SetGain(AmReal32 gain, AmUInt32 layer);

        /**
         * @brief Get the current GetGain of the real channel.
         */
        [[nodiscard]] AmReal32 GetGain(AmUInt32 layer = kAmInvalidObjectId) const;

        /**
         * @brief Set the pitch of the sound.
         *
         * @param pitch The sound's pitch.
         */
        void SetPitch(AmReal32 pitch);

        /**
         * @brief Set the playback speed of the sound.
         *
         * @param speed The playback speed. Set to 1 for normal speed.
         */
        void SetSpeed(AmReal32 speed);

        /**
         * @brief Return true if this is a valid real channel.
         */
        [[nodiscard]] bool Valid() const;

        /**
         * @brief Marks a sound as played.
         *
         * This method is mainly for internal purposes. You can use this only
         * if you know what you are doing.
         *
         * This method is used on sound collections with play mode set to
         * PlayAll or LoopAll to cache the list of played sounds so the scheduler
         * will be able to skip them on subsequent play requests.
         *
         * The played sounds cache is reset when a stop request is received.
         *
         * @param sound The sound to cache in the played sounds list.
         */
        void MarkAsPlayed(const Sound* sound);

        /**
         * @brief Checks if all sounds of this collection have played.
         *
         * This method is used on sound collections with play mode set to
         * PlayAll or LoopAll to check if all sounds have been played and
         * then decide if to play them again (LoopAll) or not (PlayAll).
         *
         * @return true if all sounds have been played.
         */
        [[nodiscard]] bool AllSoundsHasPlayed() const;

        /**
         * @brief Clears the played sounds cache of this collection.
         *
         * This method is mainly for internal purposes. You can use this only
         * if you know what you are doing.
         *
         * This method is used on sound collections with play mode set to
         * PlayAll or LoopAll to clear the play sounds cache when needed.
         */
        void ClearPlayedSounds();

        /**
         * @brief Gets the parent Channel object which created this RealChannel.
         *
         * @return Channel*
         */
        [[nodiscard]] ChannelInternalState* GetParentChannelState() const;

        /**
         * @brief Gets the ID of this channel.
         *
         * @return AmChannelID
         */
        [[nodiscard]] AmChannelID GetID() const;

        /**
         * @brief Set the obstruction level of sounds played by this RealChannel.
         *
         * @param obstruction The obstruction amount. This is provided by the
         * game engine.
         */
        void SetObstruction(AmReal32 obstruction);

        /**
         * @brief Set the occlusion level of sounds played by this RealChannel.
         *
         * @param occlusion The occlusion amount. This is provided by the
         * game engine.
         */
        void SetOcclusion(AmReal32 occlusion);

        /**
         * @brief Hands the current scene of the parent channel to every mixer layer (game thread, once per frame).
         */
        void PublishScene();

        /**
         * @brief Keeps every playing layer's per-instance pipelines in step with @p instances (game thread).
         *
         * Creates pipelines for new instance IDs (up to the mixer's cap) and detaches pipelines of removed IDs.
         * Pass an empty list to detach everything.
         */
        void SyncInstancePipelines(const std::vector<ChannelInstanceData>& instances);

        /**
         * @brief Gets the number of per-instance pipelines attached across this channel's layers (game-side view).
         */
        [[nodiscard]] AmSize GetAttachedInstancePipelineCount() const;

        /**
         * @brief Gets the mixer layer IDs of this channel's playing layers (for tests and diagnostics).
         *
         * Pair each ID with GetID() to query the mixer, e.g. AmplimixImpl::GetInstancePipelineCount().
         */
        [[nodiscard]] std::vector<AmUInt32> GetMixerLayerIds() const;

        /**
         * @brief Gets the number of layers this channel tracks, started or not.
         */
        [[nodiscard]] AmSize GetLayerCount() const
        {
            return _layers.size();
        }

        /**
         * @brief Checks whether one of this channel's layers still plays @p sound on the mixer layer @p mixerLayerId.
         *
         * A voice event for a channel that was reset and reused since does not pass this check.
         */
        [[nodiscard]] bool OwnsMixerLayer(AmUInt32 mixerLayerId, const SoundInstance* sound) const;

        /**
         * @brief Forgets the layer bound to the mixer layer @p mixerLayerId, once its voice finished (game thread).
         *
         * The mixer owns and destroys the layer's sound instance. When this was the last layer, the parent channel's
         * state is checked at once, so a still-owed Stop event fires before the channel can be recycled.
         */
        void ForgetMixerLayer(AmUInt32 mixerLayerId);

        /**
         * @brief Checks whether a stopped layer still waits for its voice's Finished event (the voice fades out).
         */
        [[nodiscard]] bool HasSoundingLayers() const;

    private:
        /**
         * @brief Holds all per-layer data for a single audio layer on the channel.
         */
        struct LayerData
        {
            AmUInt32 mixerLayerId = kAmInvalidObjectId; ///< Mixer layer ID returned by AmplimixImpl::StartVoice()
            AmChannelID startedChannelId = kAmInvalidObjectId; ///< The channel id the voice was started with (it outlives a steal).
            bool instanceTableInstalled = false; ///< The mixer layer has an instance pipeline table (game-side mirror).
            std::vector<AmChannelInstanceID> attachedInstanceIds; ///< Instance IDs with an attached pipeline (game-side mirror).
            std::unordered_map<AmChannelInstanceID, std::shared_ptr<const VoiceStreamSlot>>
                attachedStreams; ///< Of the instances (game-side mirror).
            AmUInt64 requestedStartFrame = kVoiceAsap; ///< Audio-clock frame the start was scheduled at.
            AmTime requestedFadeIn = 0.0; ///< The fade-in of that start, in milliseconds.
            bool paused = false; ///< Last transport command was a pause (game-side mirror).
            bool stopping = false; ///< A stop was posted; waiting for Finished.
            bool isStream = false; ///< Whether this layer is streaming audio
            bool isLoop = false; ///< Whether this layer should loop
            AmReal32 gain = 1.0f; ///< Per-layer gain value (defaults to unity)
            SoundInstance* soundInstance = nullptr; ///< The sound instance playing on this layer
            std::unordered_map<AmChannelInstanceID, InstanceStart> instanceStarts; ///< The ones that do not start at the beginning.

            /// The last seek scheduled at a later frame, or the last seek of a streamed sound. It may have landed since.
            std::optional<ScheduledSeek> seek;

            /// Where an instance starts, or started, in this layer.
            [[nodiscard]] InstanceStart GetInstanceStart(AmChannelInstanceID id) const;

            /// Where an instance is in this layer, with the passes it has left: where it starts, until it is rendered.
            [[nodiscard]] InstanceStart GetInstancePlace(AmChannelInstanceID id) const;
        };

        [[nodiscard]] AmUInt32 FindFreeLayer(AmUInt32 layerIndex = 0) const;

        // Gets the only layer of the channel, not counting the ones on their way out next to it. Null when there are several.
        [[nodiscard]] const LayerData* FindSingleLayer() const;
        [[nodiscard]] LayerData* FindSingleLayer();

        // Gets the seek the voice of a layer was given, but did not reach yet.
        [[nodiscard]] std::optional<ScheduledSeek> GetPendingSeek(const LayerData& data) const;

        void SyncCurrentInstancePipelines();

        AmChannelID _channelId;
        std::unordered_map<AmUInt32, LayerData> _layers;

        AmReal32 _defaultGain;
        AmReal32 _pitch;
        AmReal32 _playSpeed;

        AmplimixImpl* _mixer;

        ChannelInternalState* _parentChannelState;

        std::unordered_set<AmSoundID> _playedSounds;

        bool _instancePipelineOverflowWarned = false;
    };
} // namespace SparkyStudios::Audio::Amplitude

#endif // _AM_IMPLEMENTATION_MIXER_REAL_CHANNEL_H
