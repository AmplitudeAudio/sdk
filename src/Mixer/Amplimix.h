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

#ifndef _AM_IMPLEMENTATION_MIXER_AMPLIMIX_H
#define _AM_IMPLEMENTATION_MIXER_AMPLIMIX_H

#include <chrono>
#include <memory>
#include <mutex>
#include <vector>

#include <SparkyStudios/Audio/Amplitude/Core/Common.h>
#include <SparkyStudios/Audio/Amplitude/Core/Device.h>
#include <SparkyStudios/Audio/Amplitude/Core/MPSCQueue.h>
#include <SparkyStudios/Audio/Amplitude/Core/Thread.h>
#include <SparkyStudios/Audio/Amplitude/Mixer/Amplimix.h>
#include <SparkyStudios/Audio/Amplitude/Mixer/Pipeline.h>

#include <Core/Playback/ChannelInstanceInternalState.h>
#include <Mixer/InstancePipelineTable.h>
#include <Mixer/LayerGainMixer.h>
#include <Mixer/LayerScene.h>
#include <Mixer/OutputConverter.h>
#include <Mixer/OutputStage.h>
#include <Mixer/SoundData.h>
#include <Mixer/Streaming/StreamingThread.h>
#include <Mixer/Voice/VirtualCursor.h>
#include <Mixer/Voice/Voice.h>

#include <Utils/miniaudio/miniaudio_utils.h>
#include <Utils/Utils.h>

#include "engine_config_definition_generated.h"

namespace SparkyStudios::Audio::Amplitude
{
    static constexpr AmUInt32 kAmplimixLayersBits = 12;
    static constexpr AmUInt32 kAmplimixLayersCount = (1 << kAmplimixLayersBits);
    static constexpr AmUInt32 kAmplimixLayersMask = (kAmplimixLayersCount - 1);

    class AmplimixImpl;

    class EngineImpl;
    struct EngineInternalState;
    class ChannelInternalState;

    /**
     * @brief The callback to execute when running a mixer command.
     */
    typedef std::function<bool()> MixerCommandCallback;

    /// Lifetime of a mixer layer slot. Live from StartVoice() until Destroy().
    enum class eLayerSlot : AmUInt8
    {
        Free = 0,
        Live,
    };

    /// How StartVoice() starts a sound.
    struct VoiceStartOptions
    {
        bool loop = false;
        AmUInt32 loopCount = 0; ///< Total plays when looping; 0 loops forever.
        AmReal32 gain = 1.0f;
        AmReal32 pitch = 1.0f;
        AmReal32 speed = 1.0f;
        AmReal32 obstruction = 0.0f;
        AmReal32 occlusion = 0.0f;
        AmUInt64 startFrame = kVoiceAsap; ///< Audio-clock frame of the first sample.
        AmUInt64 startPosition = 0; ///< First source frame.
        AmUInt64 startPositionClock = kVoiceAsap; ///< Audio-clock frame at which startPosition would have been heard;
                                                  ///< the voice advances it to its real start frame.
        AmTime fadeIn = 0.0; ///< Milliseconds; 0 starts at unity.
        AmString faderName; ///< Transport fade curve; empty is linear.
        AmString fadeInFaderName; ///< Curve of fadeIn; empty uses faderName.
    };

    class AmplimixLayerImpl final : public AmplimixLayer
    {
    public:
        AmUInt32 id = kAmInvalidObjectId; // playing id
        std::atomic<eLayerSlot> slot{ eLayerSlot::Free }; // Live from StartVoice() until Destroy()
        std::atomic<bool> detached{ false }; // set by the audio thread once it no longer touches the layer
        Voice* voice = nullptr; // created by StartVoice() (game thread), deleted by Destroy()
        std::shared_ptr<FaderInstance> fadeOutCurve; // set once by FadeOutVoice(): the voice reads it until Destroy()
        AmReal32 currentSpeed = 1.0f; // smoothed pitch x play speed, audio thread
        std::atomic<eVoiceState> voiceState{ eVoiceState::Idle }; // voice state after the last block, for any thread
        StreamPlace voicePlace; // where the voice is after the last block, for any thread
        VirtualCursor resumeCursor; // the virtual cursor a scheduled streamed voice resumes; written before the layer is live
        std::atomic<bool> resumesCursor{ false }; // the position of a not yet started voice follows resumeCursor
        std::atomic<AmReal32> gain; // gain
        std::atomic<AmReal32> pitch; // pitch
        SoundData* snd = nullptr; // sound data
        AmUInt64 start = 0, end = 0; // start and end frames

        std::atomic<AmReal32> obstruction; // obstruction factor
        std::atomic<AmReal32> occlusion; // occlusion factor

        std::atomic<AmReal32> userPlaySpeed; // user-defined sound playback speed

        std::shared_ptr<PipelineInstance> pipeline = nullptr; // pipeline for this layer

        SoundChunkPool _chunkPool; // pool for reusable SoundChunk allocations
        std::shared_ptr<InstancePipelineTable> instancePipelines; // per-instance pipelines (separate mode), set by mixer commands
        std::atomic<AmSize> instancePipelineCount{ 0 }; // the size of that table, for the game thread
        std::shared_ptr<InstanceStreamTable> instanceStreams; // per-instance voice streams (separate mode), set by mixer commands
        GainProcessor _mixGain[kAmplimixMaxOutputChannels]; // master x layer gain ramps, audio-thread owned after publication
        AmUInt64 pipelineFrames = 0; // frames per-instance pipelines are pre-configured with, set by StartVoice
        std::atomic<AmUInt32> pins{ 0 }; // game-thread readers keeping the layer alive, see AmplimixImpl::PinLayer
        std::atomic<bool> destroyPending{ false }; // the game thread is destroying the layer: pins fail, see PinLayer
        std::atomic<bool> releaseRequested{ false }; // a release or discard was pushed, the layer may be destroyed

        // Streamed sounds, game thread only (guarded by AmplimixImpl::_streamMutex). The audio thread only reads rings.
        StreamingThread* streaming = nullptr; // the streaming thread that owns this layer's sources, set by StartVoice
        StreamSource* stream = nullptr; // the stream the voice reads (game-side bookkeeping only)
        StreamSource* pendingStream = nullptr; // filling for a seek that is not posted yet, or posted and not yet adopted
        AmUInt64 pendingPosition = 0;
        AmUInt64 pendingClock = kVoiceAsap;
        bool swapPosted = false; // a Seek with a stream was posted; waiting for StreamSwapped or StreamDropped
        AmUInt32 swapsPosted = 0; // seeks posted to the voice with a stream (diagnostics)
        AmUInt32 swapsAdopted = 0; // posted seeks that ended in a StreamSwapped adopting their stream (diagnostics)
        AmUInt32 swapsDropped = 0; // posted seeks that ended in a StreamDropped of their pending stream (diagnostics)
        bool hasQueuedSeek = false; // a seek requested while a swap was in flight (the newest wins)
        AmUInt64 queuedPosition = 0;
        AmUInt64 queuedClock = kVoiceAsap;
        std::atomic<bool> activationPending{ false }; // waiting for the start prefill
        std::atomic<bool> suppressBegin{ false }; // a stop arrived before the voice was activated: the channel never begins
        std::atomic<bool> stopRequested{ false }; // a Stop or Release was posted: no more seeks are planned or posted
        std::atomic<bool> muted{ false }; // stopped before it was heard: the gain stays at zero
        bool underrunWarned = false;
        bool inStreamedLayers = false; // listed in AmplimixImpl::_streamedLayers; guarded by _streamMutex
        // The voice reported a lost StreamDropped: streams are never retired because of it (they stay held until their own
        // Dropped or the layer is destroyed), and the swapPosted gate is lifted since the in-flight stream may be the one
        // whose drop was lost. Seeks then post fresh streams without waiting; the voice resolves them in order.
        bool dropsLost = false;
        bool streamLoop = false; // the sound loops
        AmUInt32 streamWraps = 0; // wraps allowed at start (SourceReader::kInfiniteWraps for forever)
        AmUInt32 loopsSeen = 0; // wraps reported by Looped events so far
        AmUInt64 prerollFrames = 0; // preroll a stream plan needs, cached from the voice at start
        std::vector<StreamSource*> heldStreams; // every stream this layer created and has not retired yet
        std::vector<StreamSource*> instanceSources; // owned instance streams, retired with the layer

        /// Where the audio thread reports how a streamed instance's reader ended up after its attach seek.
        struct InstanceSlipProbe
        {
            static constexpr AmUInt32 kPending = 0; ///< The attach command did not run yet.
            static constexpr AmUInt32 kExact = 1; ///< The reader sits at the planned cursor.
            static constexpr AmUInt32 kSlipped = 2; ///< The reader slipped to another frame than the planned cursor.

            std::atomic<AmUInt32> state{ kPending };
            std::atomic<AmUInt64> actual{ 0 }; ///< The reader cursor after the seek (valid once not pending).
        };

        /// A streamed instance whose attach waits for its stream's prefill (game thread, see UpdateStreams).
        struct PendingInstanceAttach
        {
            AmChannelInstanceID instanceId = kAmInvalidObjectId;
            std::shared_ptr<VoiceStreamSlot> slot;
            StreamSource* source = nullptr; ///< Owned by the layer through instanceSources.
            AmUInt64 cursor = 0; ///< The source frame the stream was planned at.
            std::shared_ptr<InstanceSlipProbe> probe;
        };

        /// A streamed instance the layer created a stream for (game thread).
        struct InstanceStreamEntry
        {
            AmChannelInstanceID instanceId = kAmInvalidObjectId;
            StreamSource* source = nullptr; ///< Owned by the layer through instanceSources.
            AmUInt64 cursor = 0; ///< The planned cursor.
            std::shared_ptr<VoiceStreamSlot> slot; ///< Shared with the audio thread: its use count tells when it let go.
            std::shared_ptr<InstanceSlipProbe> probe;
            bool slipReported = false;
        };

        /// A detached instance stream: retired once the audio thread dropped every reference to its slot.
        struct RetiringInstanceStream
        {
            std::shared_ptr<VoiceStreamSlot> slot;
            StreamSource* source = nullptr;
        };

        /// The pipeline of an instance (game thread).
        struct InstancePipelineEntry
        {
            AmChannelInstanceID instanceId = kAmInvalidObjectId; ///< Invalid once detached.
            std::shared_ptr<PipelineInstance> pipeline; ///< Shared with the audio thread: its use count tells when it let go.
        };

        std::vector<InstancePipelineEntry> pipelineEntries; // instance pipelines, so that the audio thread never frees one

        std::shared_ptr<LayerSceneBuffer> sceneBuffer; // the scenes published for this layer, set by StartVoice
        const LayerScene* scene = nullptr; // the scene of the current block; audio thread once the layer is live

        std::vector<PendingInstanceAttach> pendingAttaches; // instances whose stream is still filling
        std::vector<InstanceStreamEntry> instanceEntries; // instances with a stream, attached or pending
        std::vector<RetiringInstanceStream> retiringInstances; // detached instance streams not retired yet

        ~AmplimixLayerImpl() override;

        /**
         * @brief Destroys the layer's pipeline and sound reference (game thread, or the mixer shutdown).
         *
         * Releases the voice, the pipeline instance and the sound data pointer,
         * then frees the layer slot. Safe to call even if the layer has no sound attached.
         */
        void Destroy();

        /**
         * @brief Resets the pipeline to its initial state.
         *
         * This clears the pipeline's per-block caches; node DSP state persists.
         * Should be called between instance processing in separate mode, when instances share this pipeline.
         */
        void ResetPipeline();

        [[nodiscard]] AmUInt32 GetId() const override;
        [[nodiscard]] AmUInt64 GetStartPosition() const override;
        [[nodiscard]] AmUInt64 GetEndPosition() const override;
        [[nodiscard]] AmUInt64 GetCurrentPosition() const override;
        [[nodiscard]] AmReal32 GetGain() const override;
        [[nodiscard]] AmReal32 GetPitch() const override;
        [[nodiscard]] AmReal32 GetObstruction() const override;
        [[nodiscard]] AmReal32 GetOcclusion() const override;
        [[nodiscard]] AmReal32 GetPlaySpeed() const override;
        [[nodiscard]] AmVector3 GetLocation() const override;
        [[nodiscard]] const Orientation& GetOrientation() const override;
        [[nodiscard]] Entity GetEntity() const override;
        [[nodiscard]] Listener GetListener() const override;
        [[nodiscard]] Room GetRoom() const override;
        [[nodiscard]] AmReal32 GetRoomGain() const override;
        [[nodiscard]] Channel GetChannel() const override;
        [[nodiscard]] Bus GetBus() const override;
        [[nodiscard]] SoundFormat GetSoundFormat() const override;
        [[nodiscard]] eSpatialization GetSpatialization() const override;
        [[nodiscard]] bool IsLoopEnabled() const override;
        [[nodiscard]] bool IsStreamEnabled() const override;
        [[nodiscard]] const Sound* GetSound() const override;
        [[nodiscard]] const std::shared_ptr<EffectInstance> GetEffect() const override;
        [[nodiscard]] const Attenuation* GetAttenuation() const override;
        [[nodiscard]] AmUInt32 GetSampleRate() const override;
        [[nodiscard]] bool IsMultiPosition() const override;
        [[nodiscard]] eChannelInstanceMode GetInstancingMode() const override;
        [[nodiscard]] AmSize GetInstanceCount() const override;
        [[nodiscard]] AmVector3 GetInstanceLocation(AmSize index) const override;
        [[nodiscard]] bool HasInstanceOrientation(AmSize index) const override;
        [[nodiscard]] const Orientation& GetInstanceOrientation(AmSize index) const override;
        [[nodiscard]] Room GetInstanceRoom(AmSize index) const override;
        [[nodiscard]] AmReal32 GetInstanceWeight(AmSize index) const override;
        [[nodiscard]] AmReal32 GetInstanceGain(AmSize index) const override;
        [[nodiscard]] AmReal32 GetInstanceAttenuationGain(AmSize index) const override;
        [[nodiscard]] bool IsSharingPipelineAcrossInstances() const override;
        [[nodiscard]] std::span<const AmTagID> GetTags() const override;
        [[nodiscard]] bool HasTag(AmTagID tag) const override;

        /**
         * @brief Cached per-instance data for pipeline processing.
         *
         * Alias of the Core snapshot record; see @c ChannelInstanceData.
         */
        using InstanceData = ChannelInstanceData;

        /**
         * @brief Takes the latest scene published for this layer, and updates the cached instance data from it.
         *
         * Called once per block, before the layer renders (audio thread). The cursors of the instances that were
         * already there are kept.
         */
        void UpdateScene();

        /**
         * @brief Recomputes the obstruction and occlusion a blended channel is rendered with.
         *
         * In blended mode, the instances are one sound: when some have an obstruction or an occlusion of their own,
         * the layer's values are their average, weighted by what each contributes to what the listener hears (its
         * weight scaled by the attenuation at its distance). Called once per block by UpdateScene().
         */
        void UpdateBlendedInstanceValues();

        /**
         * @brief Cached instance data for multi-position processing.
         */
        std::vector<InstanceData> instanceData;

        /**
         * @brief The instances of the previous block, so that UpdateScene() can carry their cursors over
         * without allocating on the audio thread.
         */
        std::vector<InstanceData> previousInstanceData;

        /**
         * @brief Whether we are currently processing a specific instance (separate mode).
         *
         * When true, IsMultiPosition() returns false and GetLocation() returns
         * the current instance's location.
         */
        bool processingInstance = false;

        /**
         * @brief Whether the instance being processed (separate mode) renders through the shared layer pipeline.
         *
         * True for instances without their own pipeline (overflow, or per-instance pipelines disabled).
         */
        bool sharedInstancePipeline = false;

        /**
         * @brief The index of the current instance being processed (separate mode).
         */
        AmSize currentInstanceIndex = 0;

        // Blended-mode obstruction and occlusion, audio thread. Valid only while the flag is set: it is when some
        // instance has a value of its own, otherwise the layer's own value applies.
        AmReal32 blendedObstruction = 0.0f;
        AmReal32 blendedOcclusion = 0.0f;
        bool hasBlendedObstruction = false;
        bool hasBlendedOcclusion = false;

        // The channel's instancing state, as of the scene taken at the start of the block. Refreshed by UpdateScene().
        bool instancingEnabled = false;
        eChannelInstanceMode instancingMode = eChannelInstanceMode_Blended;
        ChannelInstanceCursorSlot* cursorSlots = nullptr;

    private:
        /**
         * @brief The room of @p index in the scene, invalid for @c LayerScene::kNoRoom.
         */
        [[nodiscard]] Room GetSceneRoom(AmUInt32 index) const;

        /**
         * @brief The index in the scene of the room being rendered: the one of the instance being processed, or the channel's.
         */
        [[nodiscard]] AmUInt32 GetCurrentRoomIndex() const;
    };

    struct MixerCommand
    {
        MixerCommandCallback callback; // command callback
    };

    /**
     * @brief Amplimix - The Amplitude Audio Mixer
     */
    class AmplimixImpl final : public Amplimix
    {
        friend struct AmplimixMutexLocker;

    public:
        explicit AmplimixImpl(AmReal32 masterGain);

        ~AmplimixImpl() override;

        /**
         * @brief Initializes the audio Mixer.
         *
         * @param config The audio engine configuration.
         * @return true on success, false on failure.
         */
        bool Init(const EngineConfigDefinition* config);

        /**
         * @brief Deinitializes the audio mixer.
         */
        void Deinit();

        /**
         * @copydoc Amplimix::UpdateDevice
         */
        void UpdateDevice(
            AmObjectID deviceID,
            AmString deviceName,
            AmUInt32 deviceOutputSampleRate,
            PlaybackOutputChannels deviceOutputChannels,
            PlaybackOutputFormat deviceOutputFormat) override;

        [[nodiscard]] AM_INLINE bool IsInitialized() const override
        {
            return _initialized;
        }

        void SetAfterMixCallback(AfterMixCallback callback) override;

        AmUInt64 Mix(AudioBuffer** outBuffer, AmUInt64 frameCount) override;
        AmUInt64 MixInterleaved(AmVoidPtr output, AmUInt64 frameCount) override;

        /**
         * @brief Starts @p sound on a new voice (game thread).
         *
         * @param sound The sound data to render. The layer owns it from here until the layer is destroyed.
         * @param options How the voice starts.
         * @param id The owner id checked by every later call on the layer.
         * @param layer The layer handle to use, or 0 to allocate one.
         *
         * @return The layer handle, or 0 if the voice could not start.
         */
        AmUInt32 StartVoice(SoundData* sound, const VoiceStartOptions& options, AmUInt32 id, AmUInt32 layer);

        /**
         * @brief Gets the layer handle that comes after another one. Its slot is always the next one, and it is never 0.
         */
        [[nodiscard]] static AmUInt32 GetNextLayerId(AmUInt32 id);

        /**
         * @brief Publishes the current scene of a layer, for the audio thread to use from its next block (game thread).
         *
         * Does nothing when the layer is not playing for @p id.
         */
        void PublishScene(AmUInt32 id, AmUInt32 layer);

        /**
         * @brief Records a transport command for a voice (game thread). Sent by the next @c FlushVoiceCommands().
         */
        void PostVoiceCommand(
            AmUInt32 id,
            AmUInt32 layer,
            eVoiceCommandKind kind,
            AmTime duration = 0.0,
            AmUInt64 position = 0,
            AmUInt64 frame = kVoiceAsap,
            StreamSource* stream = nullptr,
            FaderInstance* curve = nullptr);

        /**
         * @brief Fades a voice out to a stop with a curve of its own, instead of the one it was started with (game thread).
         *
         * @param id The owner id checked against the layer.
         * @param layer The layer handle.
         * @param duration The fade duration, in milliseconds.
         * @param faderName The name of the fader to use.
         */
        void FadeOutVoice(AmUInt32 id, AmUInt32 layer, AmTime duration, const AmString& faderName);

        /**
         * @brief Seeks a voice to a source position (game thread).
         *
         * An in-memory voice gets a plain @c Seek command. A streamed voice gets a fresh stream planned at @p position:
         * the seek is posted once that stream holds its prefill. A seek requested while another is in flight is queued
         * (the newest wins) and runs when the voice reports the swap.
         *
         * @param id The owner id checked against the layer.
         * @param layer The layer handle.
         * @param position The source frame to seek to.
         * @param clock The audio-clock frame the seek applies at, or @c kVoiceAsap.
         *
         * @return @c false if the layer is not playing for @p id or no stream could be created.
         */
        bool SeekVoice(AmUInt32 id, AmUInt32 layer, AmUInt64 position, AmUInt64 clock);

        /**
         * @brief Checks whether the newest seek of a streamed voice is still waiting: for its stream, its clock, or the seek
         * before it (game thread). Always @c false for an in-memory voice.
         */
        [[nodiscard]] bool HasPendingStreamSeek(AmUInt32 id, AmUInt32 layer);

        /**
         * @brief Sends the recorded voice commands to the audio thread (game thread, once per frame).
         *
         * Commands that do not fit are kept for the next flush: nothing is dropped.
         */
        void FlushVoiceCommands();

        /**
         * @brief Handles the events published by voices and fires the matching channel callbacks (game thread).
         */
        void DispatchVoiceEvents();

        /**
         * @brief Gets the state last published by the voice of a layer.
         *
         * @return @c eVoiceState::Idle when the layer is gone or not playing for @p id.
         */
        [[nodiscard]] eVoiceState GetVoiceState(AmUInt32 id, AmUInt32 layer) const;

        /**
         * @brief Gets the source position last published by the voice of a layer.
         *
         * @return @c false when the layer is gone or not playing for @p id.
         */
        [[nodiscard]] bool GetVoicePosition(AmUInt32 id, AmUInt32 layer, AmUInt64& position) const;

        /**
         * @brief Gets the source position last published by the voice of a layer, and the passes it played to get there.
         *
         * @return Empty when the layer is gone or not playing for @p id.
         */
        [[nodiscard]] std::optional<StreamPlace::Value> GetVoicePlace(AmUInt32 id, AmUInt32 layer) const;

        /**
         * @brief Gets the number of output frames rendered since the mixer was initialized.
         */
        [[nodiscard]] AmUInt64 GetAudioClock() const;

        /**
         * @brief Destroys a layer whose voice finished, after the current mix (game thread).
         */
        void ReleaseLayer(AmUInt32 id, AmUInt32 layer);

        /**
         * @brief Destroys a layer without waiting for its voice to finish, after the current mix (game thread).
         */
        void DiscardVoice(AmUInt32 id, AmUInt32 layer);

        /**
         * @brief Gives a separate-mode instance its own voice stream, starting at the instance cursor (game thread).
         *
         * A streamed layer opens a decoder of its own for the instance and plans its ring at @p cursor; the attach is
         * pushed once that stream holds its prefill (until then the instance is silent). The attach is recorded as soon
         * as the stream exists: a pending attach is never created twice.
         *
         * @param id The channel id owning the layer.
         * @param layer The layer.
         * @param instanceId The instance to attach.
         * @param cursor The source frame the instance starts at.
         * @param loopCount The passes it plays, counting the first one. 0 loops forever. Ignored by a voice that does not loop.
         *
         * @return The stream, whose place the caller can read, or null if the layer is not playing for @p id or the stream could
         * not be created. To let go of once the instance is detached: until then, its source is not retired.
         */
        std::shared_ptr<const VoiceStreamSlot> AttachInstanceStream(
            AmUInt32 id, AmUInt32 layer, AmChannelInstanceID instanceId, AmUInt64 cursor, AmUInt32 loopCount);

        /**
         * @brief Removes the voice stream of a separate-mode instance; it is released after the mix (game thread).
         *
         * @return @c false if the layer is not playing for @p id.
         */
        bool DetachInstanceStream(AmUInt32 id, AmUInt32 layer, AmChannelInstanceID instanceId);

        bool SetObstruction(AmUInt32 id, AmUInt32 layer, AmReal32 obstruction);

        bool SetOcclusion(AmUInt32 id, AmUInt32 layer, AmReal32 occlusion);

        bool SetGain(AmUInt32 id, AmUInt32 layer, AmReal32 gain);

        bool SetPitch(AmUInt32 id, AmUInt32 layer, AmReal32 pitch);

        bool SetPlaySpeed(AmUInt32 id, AmUInt32 layer, AmReal32 speed);

        void SetMasterGain(AmReal32 gain);

        /**
         * @brief Posts a stop to every live voice (game thread).
         */
        void StopAll();

        /**
         * @brief Posts a pause to every live voice (game thread).
         */
        void HaltAll();

        /**
         * @brief Posts a resume to every live voice (game thread).
         */
        void PlayAll();

        [[nodiscard]] bool IsInsideThreadMutex() const;

        void PushCommand(const MixerCommand& command);

        /**
         * @brief Default value of the engine config @c mixer.max_instance_pipelines field.
         */
        static constexpr AmSize kDefaultMaxInstancePipelines = 32;

        /**
         * @brief Gets the number of channels the mixer renders.
         */
        [[nodiscard]] AmUInt16 GetOutputChannelCount() const;

        /**
         * @brief Gets the channel layout the mixer renders. Fixed once the device is opened.
         */
        [[nodiscard]] const ChannelLayout& GetOutputLayout() const;

        /**
         * @brief Gets the maximum number of per-instance pipelines a separate-mode layer may own.
         */
        [[nodiscard]] AmSize GetMaxInstancePipelines() const;

        /**
         * @brief Sets the maximum number of per-instance pipelines a separate-mode layer may own. 0 disables them.
         */
        void SetMaxInstancePipelines(AmSize count);

        /**
         * @brief Gives a playing layer empty instance pipeline and instance stream tables (game thread).
         *
         * @return @c false if the layer is not playing for @p id.
         */
        bool InstallInstancePipelineTable(AmUInt32 id, AmUInt32 layer);

        /**
         * @brief Creates a pipeline for @p instanceId on the game thread and attaches it to the layer.
         *
         * @return @c false if the layer is not playing for @p id or no pipeline could be created.
         */
        bool AttachInstancePipeline(AmUInt32 id, AmUInt32 layer, AmChannelInstanceID instanceId);

        /**
         * @brief Detaches the pipeline of @p instanceId from the layer; it is released after the mix.
         *
         * @return @c false if the layer is not playing for @p id.
         */
        bool DetachInstancePipeline(AmUInt32 id, AmUInt32 layer, AmChannelInstanceID instanceId);

        /**
         * @brief Gets the number of per-instance pipelines attached to a layer playing for @p id.
         *
         * Diagnostic accessor for tests: reads audio-thread-owned state without synchronization; call only after
         * the mixer has run the pending commands (e.g. after Engine::WaitUntilFrames).
         *
         * @return The number of attached pipelines, or 0 if the layer is not playing for @p id or has no table.
         */
        [[nodiscard]] AmSize GetInstancePipelineCount(AmUInt32 id, AmUInt32 layer) const;

        /**
         * @brief Keeps a playing layer from being destroyed while the game thread reads it outside the audio thread's control.
         *
         * A destroy requested while the layer is pinned is deferred until the last @c UnpinLayer().
         *
         * @return @c false if the layer is not playing for @p id; the layer is not pinned then.
         */
        [[nodiscard]] bool PinLayer(AmUInt32 id, AmUInt32 layer);

        /**
         * @brief Releases a pin taken by a successful @c PinLayer(), running any destroy it deferred.
         */
        void UnpinLayer(AmUInt32 layer);

        [[nodiscard]] const Pipeline* GetPipeline() const;

        [[nodiscard]] Pipeline* GetPipeline();

        [[nodiscard]] AM_INLINE DeviceDescription GetDeviceDescription() const override
        {
            const std::lock_guard lock(_deviceMutex);
            return _device;
        }

        /**
         * @brief Gets the sample rate of the mix, without locking.
         */
        [[nodiscard]] AM_INLINE AmUInt32 GetOutputSampleRate() const
        {
            return _mixOutputSampleRate.load(std::memory_order_relaxed);
        }

        AmUInt32 GetLayerIndex(const AmplimixLayerImpl* layer) const;
        void ActivateLayer(AmUInt32 layerIndex);
        void DeactivateLayer(AmUInt32 layerIndex);

        /**
         * @brief Waits for the mix in progress, if any, to complete.
         *
         * Callable from any thread except the audio thread. The audio thread never takes a lock or signals for this: it only clears an
         * atomic flag with release ordering at the end of @c Mix(), and this method polls that flag with acquire loads, sleeping briefly
         * between polls.
         *
         * @param[in] timeout The longest time to wait before giving up.
         *
         * @return @c true if no mix was in progress when returning, @c false if the wait timed out.
         */
        bool Wait(std::chrono::milliseconds timeout = std::chrono::milliseconds(5000));

#ifdef AM_TESTING
        /**
         * @brief Diagnostic hook for tests: forces the "mix in progress" flag that @c Wait() polls.
         *
         * Not for use outside tests: the audio thread owns the flag. Setting it while the engine mixes races with it.
         * The build has no unit-test define to compile this out with, so it stays in every build.
         */
        void SetMixInProgressForTesting(bool inProgress);

        /// Game-side stream bookkeeping summed over the live streamed layers (tests only).
        struct StreamDiagnostics
        {
            bool swapPosted = false; ///< a layer has a seek posted and not yet resolved
            bool hasPending = false; ///< a layer holds a planned stream that the voice has not adopted
            bool hasQueuedSeek = false; ///< a layer holds a seek waiting for the in-flight one
            AmUInt32 swapsPosted = 0;
            AmUInt32 swapsAdopted = 0;
            AmUInt32 swapsDropped = 0;
            AmUInt32 pendingInstanceAttaches = 0; ///< instance streams waiting for their prefill
            AmUInt32 instanceStreams = 0; ///< instance streams attached or pending
            AmUInt32 retiringInstanceStreams = 0; ///< detached instance streams waiting for the audio thread to let go
            AmUInt32 streamedLayers = 0; ///< layers UpdateStreams() visits
        };

        [[nodiscard]] StreamDiagnostics GetStreamDiagnosticsForTesting();
#endif

    private:
        friend class EngineImpl;

        void ExecuteCommands();
        void DestroyDetachedLayers();
        bool TryDestroyLayer(AmplimixLayerImpl* layer);
        void UpdateVoiceBlockFrames();
        [[nodiscard]] AmUInt64 GetStreamCapacityFloor(AmUInt32 sampleRate) const;
        void DrainVoiceCommands();
        void UpdateStreams();
        std::shared_ptr<const VoiceStreamSlot> AttachStreamedInstance(
            AmplimixLayerImpl* layer, AmUInt32 id, AmChannelInstanceID instanceId, AmUInt64 cursor, AmUInt32 loopCount);
        void PushInstanceAttach(AmplimixLayerImpl* layer, AmUInt32 id, const AmplimixLayerImpl::PendingInstanceAttach& attach);
        void PushActivation(AmplimixLayerImpl* layer);

        /// Fills the next scene of a layer, lets its nodes prepare for it, then publishes it.
        static void PublishLayerScene(AmplimixLayerImpl* lay);
        void PostStreamSeek(AmplimixLayerImpl* layer);
        bool SeekStreamedLayer(AmplimixLayerImpl* layer, AmUInt64 position, AmUInt64 clock);
        void HandleStreamDropped(AmplimixLayerImpl* layer, StreamSource* stream);
        void RunQueuedSeek(AmplimixLayerImpl* layer);
        void HandleStreamSwapped(AmplimixLayerImpl* layer, const StreamSource* stream);
        void HandleVoiceEvent(const VoiceEvent& event);
        void HandleVoiceEnded(AmplimixLayerImpl* layer, AmUInt32 mixerLayerId, ChannelInternalState* channelState);
        bool MixVoice(AmplimixLayerImpl* layer, AudioBuffer* buffer, AmUInt64 offset, AmUInt64 frames, AmUInt64 blockClock);
        void MixVoiceInstances(
            AmplimixLayerImpl* layer, AudioBuffer* buffer, AmUInt64 offset, AmUInt64 frames, AmReal32 gain, AmUInt16 outputChannels);
        [[nodiscard]] static bool IsSeparateMode(const AmplimixLayerImpl* layer);
        static void UpdateSpeed(AmplimixLayerImpl* layer, AmUInt64 frames);
        AmplimixLayerImpl* GetLayer(AmUInt32 layer);
        bool ShouldMix(AmplimixLayerImpl* layer);
        void LockAudioMutex();
        void UnlockAudioMutex();

        // Cached engine state for the audio thread. Engine::GetInstance() locks a mutex
        // and GetState() copies a shared_ptr; neither may run in the mix callback.
        // Valid from Init() until Deinit(); the engine state outlives the mixer by
        // deinitialization order.
        EngineInternalState* _engineState = nullptr;

        bool _initialized;

        AmString _resamplerName;

        MPSCQueue<MixerCommand, kAmplimixLayersCount> _commandsStack;

        std::recursive_timed_mutex _audioThreadMutex;

        // Set while Mix() runs, cleared with release ordering when it ends. Written by the audio thread with plain atomic
        // stores only (no lock, no notification); the game thread polls it from Wait().
        std::atomic<bool> _isMixing{ false };

        OutputStage _outputStage; // audio thread only
        bool _mixedLastBlock = false; // audio thread only
        OutputConverter _outputConverter; // audio thread only

        AmUInt32 _nextId;
        std::atomic<AmReal32> _masterGain{};
        AmplimixLayerImpl _layers[kAmplimixLayersCount];
        AmUInt32 _activeLayerIndices[kAmplimixLayersCount];
        std::atomic<AmUInt32> _activeLayerCount = 0;

        std::unique_ptr<VoiceCommandQueue> _voiceCommands;
        std::unique_ptr<VoiceEventQueue> _voiceEvents;
        std::vector<VoiceCommand> _voiceOutbox; // game side only, guarded by _voiceOutboxMutex
        std::vector<AmUInt32> _pendingDestroys; // game thread only: released layers waiting for detach and unpin
        std::recursive_mutex _streamMutex; // guards the streamed-layer bookkeeping; game side only, never taken by the audio thread
        std::vector<AmUInt32> _streamedLayers; // indices of the layers that stream; guarded by _streamMutex
        std::mutex _voiceOutboxMutex; // transport may be called from any game-side thread; never taken by the audio thread
        std::atomic<AmUInt64> _audioClock{ 0 };
        std::atomic<AmUInt64> _voiceBlockFrames{ 0 };

        Pipeline* _pipeline = nullptr;
        AmSize _maxInstancePipelines = kDefaultMaxInstancePipelines;

        mutable std::mutex _deviceMutex; // guards _device, which the thread of the device updates
        DeviceDescription _device;

        // Atomic snapshots of device fields read by the audio thread.
        std::atomic<AmUInt32> _mixOutputSampleRate{};
        std::atomic<PlaybackOutputChannels> _mixOutputChannels{};
        std::atomic<PlaybackOutputFormat> _mixOutputFormat{ PlaybackOutputFormat::Float32 };

        AudioBuffer _scratchBuffer;

        std::atomic<AfterMixCallback> _afterMixCallback{ nullptr };
    };
} // namespace SparkyStudios::Audio::Amplitude

#endif // _AM_IMPLEMENTATION_MIXER_AMPLIMIX_H
