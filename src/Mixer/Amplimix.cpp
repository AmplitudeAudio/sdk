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
#include <cmath>
#include <optional>
#include <thread>

#include <SparkyStudios/Audio/Amplitude/Amplitude.h>

#include <Core/Engine.h>
#include <Core/Playback/ChannelInternalState.h>
#include <Mixer/Amplimix.h>
#include <Mixer/InstanceBlending.h>
#include <Mixer/InstanceCursors.h>
#include <Mixer/Pipeline.h>
#include <Mixer/Voice/VirtualCursor.h>
#include <Sound/TagSet.h>

#define AMPLIMIX_STORE(A, C) std::atomic_store_explicit(A, (C), std::memory_order_release)
#define AMPLIMIX_LOAD(A) std::atomic_load_explicit(A, std::memory_order_acquire)
#define AMPLIMIX_CSWAP(A, E, C) std::atomic_compare_exchange_strong_explicit(A, E, C, std::memory_order_acq_rel, std::memory_order_acquire)

// Relaxed load/store for independently meaningful values (gain, cursor, etc.)
// where no ordering with other memory operations is required.
#define AMPLIMIX_LOAD_RELAXED(A) std::atomic_load_explicit(A, std::memory_order_relaxed)
#define AMPLIMIX_STORE_RELAXED(A, C) std::atomic_store_explicit(A, (C), std::memory_order_relaxed)

namespace SparkyStudios::Audio::Amplitude
{
    struct AmplimixMutexLocker
    {
        explicit AmplimixMutexLocker(AmplimixImpl* mixer)
            : m_mixer(mixer)
        {
            Lock();
        }

        ~AmplimixMutexLocker()
        {
            Unlock();
        }

        [[nodiscard]] bool IsLocked() const
        {
            return m_locked;
        }

        void Lock()
        {
            if (IsLocked())
                return;

            m_mixer->LockAudioMutex();
            m_locked = true;
        }

        void Unlock()
        {
            if (!IsLocked())
                return;

            m_mixer->UnlockAudioMutex();
            m_locked = false;
        }

    private:
        AmplimixImpl* m_mixer = nullptr;
        bool m_locked = false;
    };

    // Audio thread: whether a mixer command may still act on the layer. A detached layer belongs to the game thread,
    // which destroys it; the audio thread never touches it again.
    /// Frames of the stand-in ring a streamed voice is created over, until its planned stream is bound.
    static constexpr AmUInt64 kPlaceholderRingFrames = 16;

    /// Voice blocks of source audio a stream ring always holds: one block read at up to this play speed.
    static constexpr AmUInt64 kStreamRingBlocks = 4;

    /// Wraps a looping sound of @p loopCount total plays may make.
    static AmUInt32 StreamWraps(bool loop, AmUInt32 loopCount)
    {
        return !loop ? 0 : loopCount == 0 ? SourceReader::kInfiniteWraps : loopCount - 1;
    }

    /// Forgets a stream the layer holds and retires it. Game thread.
    static void RetireHeldStream(AmplimixLayerImpl* layer, StreamSource* stream)
    {
        const auto it = std::find(layer->heldStreams.begin(), layer->heldStreams.end(), stream);
        if (it == layer->heldStreams.end())
            return; // retired already: never twice

        layer->heldStreams.erase(it);
        layer->streaming->Retire(stream);
    }

    static bool IsLiveForCommand(const AmplimixLayerImpl* layer, AmUInt32 id)
    {
        return layer->slot.load(std::memory_order_acquire) == eLayerSlot::Live && !layer->detached.load(std::memory_order_relaxed) &&
            layer->id == id;
    }

    AmplimixImpl::AmplimixImpl(AmReal32 masterGain)
        : _initialized(false)
        , _commandsStack()
        , _audioThreadMutex()
        , _nextId(0)
        , _masterGain()
        , _layers()
        , _voiceCommands(std::make_unique<VoiceCommandQueue>())
        , _voiceEvents(std::make_unique<VoiceEventQueue>())
        , _pipeline(nullptr)
        , _device()
        , _scratchBuffer(kAmMaxSupportedFrameCount, kAmMaxSupportedChannelCount)
    {
        AMPLIMIX_STORE(&_masterGain, masterGain);
    }

    AmplimixImpl::~AmplimixImpl()
    {
        Deinit(); // Ensures Deinit is called
        _scratchBuffer.Clear();
    }

    bool AmplimixImpl::Init(const EngineConfigDefinition* config)
    {
        if (_initialized)
        {
            amLogError("Amplimix has already been initialized.");
            return false;
        }

        _pipeline = Engine::GetInstance()->GetPipelineHandle();

        if (_pipeline == nullptr)
        {
            amLogCritical("Invalid pipeline configuration.");
            return false;
        }

        _engineState = amEngine->GetState().get();

        _device.mOutputBufferSize = config->output()->buffer_size();
        _device.mRequestedOutputSampleRate = config->output()->frequency();
        // Default channels and formats are resolved against the device when the driver opens it (UpdateDevice).
        _device.mRequestedOutputChannels = static_cast<PlaybackOutputChannels>(config->output()->channels());
        _device.mRequestedOutputFormat = static_cast<PlaybackOutputFormat>(config->output()->format());

        // Drivers only open named layouts and known formats: a mix in anything else would not fit their buffers.
        if (_device.mRequestedOutputChannels != PlaybackOutputChannels::Default)
            _device.mRequestedOutputChannels = static_cast<PlaybackOutputChannels>(
                ChannelLayout::LargestFitting(static_cast<AmUInt16>(_device.mRequestedOutputChannels)).GetChannelCount());

        if (_device.mRequestedOutputFormat > PlaybackOutputFormat::Float32)
            _device.mRequestedOutputFormat = PlaybackOutputFormat::Default;

        // Store the resampler name
        _resamplerName = _engineState->resampler;

        _maxInstancePipelines = config->mixer()->max_instance_pipelines();

        UpdateVoiceBlockFrames();
        _voiceOutbox.reserve(256);
        _pendingDestroys.reserve(256);

        // Publish to atomic snapshots for audio-thread reads
        AMPLIMIX_STORE_RELAXED(&_mixOutputSampleRate, _device.mRequestedOutputSampleRate);
        AMPLIMIX_STORE_RELAXED(&_mixOutputChannels, _device.mRequestedOutputChannels);
        AMPLIMIX_STORE_RELAXED(&_mixOutputFormat, _device.mRequestedOutputFormat);

        _initialized = true;

        return true;
    }

    void AmplimixImpl::Deinit()
    {
        if (!_initialized)
            return;

        AMPLITUDE_ASSERT(!IsInsideThreadMutex());

        // Drain any pending deferred commands. No mix can run any more: layers are destroyed here synchronously.
        ExecuteCommands();

        for (auto& layer : _layers)
            layer.Destroy();

        _pendingDestroys.clear();

        _initialized = false;
        _pipeline = nullptr;
        _engineState = nullptr;

        AMPLIMIX_STORE_RELAXED(&_activeLayerCount, 0);
    }

    void AmplimixImpl::UpdateDevice(
        AmObjectID deviceID,
        AmString deviceName,
        AmUInt32 deviceOutputSampleRate,
        PlaybackOutputChannels deviceOutputChannels,
        PlaybackOutputFormat deviceOutputFormat)
    {
        const std::lock_guard lock(_deviceMutex);

        _device.mDeviceID = deviceID;
        _device.mDeviceName = std::move(deviceName);
        _device.mDeviceOutputSampleRate = deviceOutputSampleRate;
        _device.mDeviceOutputChannels = deviceOutputChannels;
        _device.mDeviceOutputFormat = deviceOutputFormat;

        // The layout is chosen once: pipelines are configured for it, and the device converts if it changes later.
        if (_device.mRequestedOutputChannels == PlaybackOutputChannels::Default)
            _device.mRequestedOutputChannels = static_cast<PlaybackOutputChannels>(
                ChannelLayout::LargestFitting(static_cast<AmUInt16>(deviceOutputChannels)).GetChannelCount());

        if (_device.mRequestedOutputFormat == PlaybackOutputFormat::Default)
            _device.mRequestedOutputFormat =
                deviceOutputFormat != PlaybackOutputFormat::Default ? deviceOutputFormat : PlaybackOutputFormat::Float32;

        UpdateVoiceBlockFrames();

        // Publish to atomic snapshots for audio-thread reads
        AMPLIMIX_STORE_RELAXED(&_mixOutputSampleRate, _device.mRequestedOutputSampleRate);
        AMPLIMIX_STORE_RELAXED(&_mixOutputChannels, _device.mRequestedOutputChannels);
        AMPLIMIX_STORE_RELAXED(&_mixOutputFormat, _device.mRequestedOutputFormat);
    }

    void AmplimixImpl::SetAfterMixCallback(AfterMixCallback callback)
    {
        AMPLIMIX_STORE(&_afterMixCallback, callback);
    }

    void AmplimixImpl::UpdateVoiceBlockFrames()
    {
        const auto channels = static_cast<AmUInt64>(_device.mRequestedOutputChannels);
        const AmUInt64 frames = channels > 0 ? AM_MAX(static_cast<AmUInt64>(_device.mOutputBufferSize) / channels, 1ULL) : 1ULL;
        AMPLIMIX_STORE_RELAXED(&_voiceBlockFrames, frames);
    }

    AmUInt64 AmplimixImpl::GetStreamCapacityFloor(AmUInt32 sampleRate) const
    {
        const AmUInt32 outputRate = AMPLIMIX_LOAD_RELAXED(&_mixOutputSampleRate);
        if (outputRate == 0)
            return 0;

        // Source frames one voice block reads at the nominal speed, rounded up.
        const AmUInt64 blockSourceFrames = (AMPLIMIX_LOAD_RELAXED(&_voiceBlockFrames) * sampleRate + outputRate - 1) / outputRate;
        return blockSourceFrames * kStreamRingBlocks;
    }

    AmUInt64 AmplimixImpl::Mix(AudioBuffer** outBuffer, AmUInt64 frameCount)
    {
        // Anything logged while mixing is queued for the game thread: no lock, no allocation, no I/O here.
        const Logger::ScopedAudioThread audioThread;

        if (outBuffer != nullptr)
            // Enforce the output buffer to be null before calling Mix
            *outBuffer = nullptr;

        const bool stopping = _engineState != nullptr && _engineState->stopping.load(std::memory_order_acquire);
        const bool paused = _engineState != nullptr && _engineState->paused.load(std::memory_order_acquire);

        if (!_initialized || _engineState == nullptr || stopping)
            return 0;

        // A paused engine keeps rendering until what was sounding has faded out.
        if (paused && (_outputStage.IsFadedOut() || !_mixedLastBlock))
            return 0;

        // Mark that we're now mixing
        _isMixing.store(true, std::memory_order_release);

        // RAII guard to clear flag on exit
        struct MixGuard
        {
            AmplimixImpl* self;
            ~MixGuard()
            {
                self->_isMixing.store(false, std::memory_order_release);
            }
        } mixGuard{ this };

        // clear the output buffer
        _scratchBuffer.Clear();

        // Mixer commands pushed before a transport command (e.g. an instance stream attached before a resume) apply
        // before it; transport commands flushed by the game thread then land on the first frame of this block.
        ExecuteCommands();
        DrainVoiceCommands();

        const AmUInt64 clock = _audioClock.load(std::memory_order_relaxed);
        const AmUInt64 voiceBlockFrames = AMPLIMIX_LOAD_RELAXED(&_voiceBlockFrames);
        const AmUInt64 step = voiceBlockFrames > 0 ? voiceBlockFrames : frameCount;
        const AmUInt32 activeLayerCount = AMPLIMIX_LOAD_RELAXED(&_activeLayerCount);
        bool hasMixedAtLeastOneLayer = false;

        // Callbacks larger than the nominal block are rendered in nominal sub-blocks: voices size their buffers once.
        for (AmUInt64 offset = 0; offset < frameCount; offset += step)
        {
            const AmUInt64 frames = AM_MIN(step, frameCount - offset);

            for (AmUInt32 i = 0; i < activeLayerCount; ++i)
            {
                if (_engineState->stopping.load(std::memory_order_relaxed))
                    break; // Stop mixing if engine is stopping

                auto& layer = _layers[_activeLayerIndices[i]];

                if (!ShouldMix(&layer))
                {
                    // A finished voice keeps the events a full queue could not take: publish them once there is room.
                    if (layer.voice != nullptr && layer.slot.load(std::memory_order_acquire) == eLayerSlot::Live)
                        layer.voice->GetMailbox().Publish(*_voiceEvents);

                    continue;
                }

                if (offset == 0)
                    layer.UpdateScene();

                hasMixedAtLeastOneLayer |= MixVoice(&layer, &_scratchBuffer, offset, frames, clock + offset);
            }
        }

        _audioClock.store(clock + frameCount, std::memory_order_release);
        ExecuteCommands();

        _mixedLastBlock = hasMixedAtLeastOneLayer;

        if (!hasMixedAtLeastOneLayer)
        {
            _outputStage.Reset();
            return 0;
        }

        // Run the after-mix callback if available
        if (const AfterMixCallback callback = AMPLIMIX_LOAD(&_afterMixCallback); callback != nullptr)
            callback(this, &_scratchBuffer, frameCount);

        _outputStage.Process(_scratchBuffer, GetOutputChannelCount(), frameCount, AMPLIMIX_LOAD_RELAXED(&_mixOutputSampleRate), paused);

        if (outBuffer != nullptr)
            *outBuffer = &_scratchBuffer;

        return frameCount;
    }

    AmUInt64 AmplimixImpl::MixInterleaved(AmVoidPtr output, AmUInt64 frameCount)
    {
        AudioBuffer* mix = nullptr;
        const AmUInt64 mixed = Mix(&mix, frameCount);

        const PlaybackOutputFormat format = AMPLIMIX_LOAD_RELAXED(&_mixOutputFormat);
        const AmUInt16 channels = GetOutputChannelCount();

        if (mix == nullptr || mixed == 0)
        {
            OutputConverter::Silence(output, format, channels, frameCount);
            return 0;
        }

        _outputConverter.Convert(*mix, output, format, channels, mixed);
        return mixed;
    }

    AmUInt32 AmplimixImpl::GetNextLayerId(AmUInt32 id)
    {
        // 0 means "no layer": when the counter wraps, the next handle of the same slot takes its place.
        return id + 1 != 0 ? id + 1 : kAmplimixLayersCount;
    }

    AmUInt32 AmplimixImpl::StartVoice(SoundData* sound, const VoiceStartOptions& options, AmUInt32 id, AmUInt32 layer)
    {
        if (sound == nullptr || sound->length == 0)
            return 0;

        // The stream bookkeeping of the layer is published below; keep other game-side threads out meanwhile.
        std::lock_guard streamLock(_streamMutex);

        // Layers are handed out in turn, stepping over the ones long-lived voices still hold. 0 means "no layer".
        if (layer == 0)
        {
            for (AmUInt32 i = 0; i < kAmplimixLayersCount && layer == 0; ++i)
            {
                _nextId = GetNextLayerId(_nextId);
                if (GetLayer(_nextId)->slot.load(std::memory_order_acquire) == eLayerSlot::Free)
                    layer = _nextId;
            }

            if (layer == 0)
            {
                amLogError("Cannot start the voice: all %u mixer layers are in use.", kAmplimixLayersCount);
                return 0;
            }
        }

        // skip 0 as it is special
        if (id == 0)
            id = kAmplimixLayersCount;

        auto* lay = GetLayer(layer);
        if (lay->slot.load(std::memory_order_acquire) != eLayerSlot::Free)
            return 0;

        const AmUInt32 outputRate = AMPLIMIX_LOAD_RELAXED(&_mixOutputSampleRate);

        StreamingThread* streaming = nullptr;
        if (sound->stream)
        {
            streaming = _engineState != nullptr ? _engineState->streaming.get() : nullptr;
            if (streaming == nullptr)
            {
                amLogError("Cannot start the streamed sound on layer %u: the streaming thread is not available.", layer);
                return 0;
            }
        }

        VoiceSettings settings;
        settings.source = MakeVoiceSource(sound);

        // The voice needs a stream to be created over, but the stream plan needs the voice's preroll: the voice starts
        // over this empty, unregistered stand-in until the planned stream is bound below, before the voice is activated.
        std::optional<StreamSource> placeholder;
        if (streaming != nullptr)
        {
            AmUInt64 unused = 0;
            const AmUInt16 channels = sound->format.GetNumChannels();
            placeholder.emplace(
                nullptr, PlanStream(0, sound->length, false, 0, 0, 0, unused), kPlaceholderRingFrames, channels, 1,
                sound->format.GetSampleRate(), true);
            settings.source.stream = &*placeholder;
        }
        settings.regionStart = 0;
        settings.regionEnd = sound->length;
        settings.loop = options.loop;
        settings.loopCount = options.loopCount;
        settings.startPosition = options.startPosition;
        settings.startFrame = options.startFrame;
        settings.startPositionClock = options.startPositionClock;
        settings.fadeIn = options.fadeIn;
        settings.outputRate = outputRate;
        settings.maxBlockFrames = _voiceBlockFrames;
        settings.resamplerName = _resamplerName;
        settings.curve = options.faderName.empty() ? nullptr : Fader::Construct(options.faderName);
        settings.fadeInCurve = options.fadeInFaderName.empty() ? nullptr : Fader::Construct(options.fadeInFaderName);
        settings.speed = AM_MAX(options.pitch * options.speed, 0.001f);
        settings.layer = layer;
        settings.id = id;

        auto* voice = ampoolnew(eMemoryPoolKind_Amplimix, Voice);
        if (!voice->Initialize(settings))
        {
            ampooldelete(eMemoryPoolKind_Amplimix, Voice, voice);

            if (const AmUInt16 channels = settings.source.channels; ChannelLayout::FromChannelCount(channels) == nullptr)
            {
                amLogError(
                    "Cannot start the voice: a %u-channel asset has no channel layout (supported: 1, 2, 4, 6 or 8 channels).",
                    static_cast<AmUInt32>(channels));
            }
            else
            {
                amLogError("Cannot start the voice: invalid source or output format.");
            }
            return 0;
        }

        if (_pipeline == nullptr)
            amLogWarning(
                "No active pipeline is set, this sound will not be rendered. Configure the Amplimix pipeline in the engine configuration.");

        // The layer is Free and not in the active list: the audio thread does not touch it until ActivateLayer runs.
        // The voice comes first: nodes ask the layer for its sample rate when they are created.
        lay->id = id;
        lay->snd = sound;
        lay->voice = voice;
        lay->sceneBuffer = ampoolshared(eMemoryPoolKind_Amplimix, LayerSceneBuffer);
        PublishLayerScene(lay);
        lay->scene = &lay->sceneBuffer->scenes.Read();
        lay->pipeline = _pipeline != nullptr ? _pipeline->CreateInstance(lay) : nullptr;
        lay->start = 0;
        lay->end = sound->length;
        lay->currentSpeed = static_cast<AmReal32>(settings.speed);
        lay->releaseRequested = false;
        lay->detached.store(false, std::memory_order_relaxed);
        lay->voiceState.store(voice->GetPublishedState(), std::memory_order_relaxed);
        lay->voicePlace.Store(voice->GetPublishedPlace());
        lay->resumesCursor.store(false, std::memory_order_relaxed);
        lay->muted = false;
        lay->stopRequested = false;
        AMPLIMIX_STORE(&lay->gain, options.gain);
        AMPLIMIX_STORE(&lay->pitch, options.pitch);
        AMPLIMIX_STORE(&lay->userPlaySpeed, options.speed);
        AMPLIMIX_STORE(&lay->obstruction, options.obstruction);
        AMPLIMIX_STORE(&lay->occlusion, options.occlusion);

        // Pre-warm the pool so the audio thread never allocates: the voice's render and the pipeline's output.
        const AmUInt16 sourceChannels = voice->GetChannelCount();
        const AmUInt16 outputChannels = GetOutputChannelCount();
        lay->_chunkPool.PreWarm(_voiceBlockFrames, sourceChannels, outputChannels);
        {
            SoundChunk* in = lay->_chunkPool.Acquire(_voiceBlockFrames, sourceChannels, false);
            lay->pipelineFrames = in->buffer->GetFrameCount();
            lay->_chunkPool.Release(in);
        }

        // Configured here, on the game thread, with the sound's channels in and the output layout out, so the first
        // Execute() has nothing left to allocate. A graph that cannot render this sound refuses it.
        if (lay->pipeline != nullptr && !lay->pipeline->Configure(lay->pipelineFrames, sourceChannels, lay->pipelineFrames, outputChannels))
        {
            amLogError(
                "Cannot start the voice: the pipeline cannot render a %u-channel sound to %u channels.",
                static_cast<AmUInt32>(sourceChannels), static_cast<AmUInt32>(outputChannels));

            lay->pipeline = nullptr;
            lay->scene = nullptr;
            lay->sceneBuffer = nullptr;
            lay->snd = nullptr;
            lay->voice = nullptr;
            ampooldelete(eMemoryPoolKind_Amplimix, Voice, voice);
            return 0;
        }

        if (lay->pipeline != nullptr)
            static_cast<PipelineInstanceImpl*>(lay->pipeline.get())->PrepareScene(*lay->scene);

        // Streamed sounds: take the decoder and plan the first stream. Nothing below this point can fail.
        StreamSource* stream = nullptr;
        if (streaming != nullptr)
        {
            auto decoder = sound->sound->TakeStreamDecoder();
            if (decoder == nullptr)
            {
                amLogError("Cannot start the streamed sound on layer %u: it has no decoder.", layer);

                lay->pipeline = nullptr;
                lay->scene = nullptr;
                lay->sceneBuffer = nullptr;
                lay->snd = nullptr;
                lay->voice = nullptr;
                ampooldelete(eMemoryPoolKind_Amplimix, Voice, voice);
                return 0;
            }

            lay->streamLoop = options.loop;
            lay->streamWraps = StreamWraps(options.loop, options.loopCount);
            lay->prerollFrames = voice->GetPrerollFrames();

            // A voice resuming a virtual cursor seeks to where the cursor stands at its start frame (Voice::StartPlaying), not
            // to the frame it was anchored on: the ring is planned there, or the voice would start outside of it.
            AmUInt64 startTarget = options.startPosition;
            if (options.startPositionClock != kVoiceAsap && sound->length > 0)
            {
                const AmUInt64 now = GetAudioClock();
                const AmUInt64 frame = options.startFrame != kVoiceAsap ? std::max(now, options.startFrame) : now;
                const AmReal64 speed = settings.speed > 0.0 && std::isfinite(settings.speed) ? settings.speed : 1.0;

                lay->resumeCursor.Anchor(
                    options.startPosition, options.startPositionClock,
                    static_cast<AmReal64>(sound->format.GetSampleRate()) * speed / static_cast<AmReal64>(outputRate), 0, sound->length,
                    options.loop, options.loopCount);
                lay->resumesCursor.store(true, std::memory_order_relaxed);
                startTarget = lay->resumeCursor.PositionAt(frame);
            }

            AmUInt64 preroll = 0;
            const StreamPlan plan = PlanStream(
                0, sound->length, options.loop, lay->streamWraps, std::min(startTarget, sound->length), lay->prerollFrames, preroll);

            stream = streaming->Create(
                std::move(decoder), plan, sound->format.GetNumChannels(), sound->format.GetSampleRate(),
                GetStreamCapacityFloor(sound->format.GetSampleRate()));
            streaming->WakeUp();
            voice->BindStream(stream);

            lay->streaming = streaming;
            if (!lay->inStreamedLayers)
            {
                lay->inStreamedLayers = true;
                _streamedLayers.push_back(GetLayerIndex(lay));
            }
            lay->heldStreams.push_back(stream);
        }

        lay->stream = stream;
        lay->pendingStream = nullptr;
        lay->pendingPosition = 0;
        lay->pendingClock = kVoiceAsap;
        lay->swapPosted = false;
        lay->swapsPosted = lay->swapsAdopted = lay->swapsDropped = 0;
        lay->hasQueuedSeek = false;
        lay->activationPending = false;
        lay->suppressBegin = false;
        lay->underrunWarned = false;
        lay->dropsLost = false;
        lay->loopsSeen = 0;

        // The first mixed block snaps to the target gain; later changes ramp. These writes are published to the audio
        // thread by the release-store to lay->slot below.
        for (auto& processor : lay->_mixGain)
        {
            processor.Invalidate();
            processor.SetMinRampFrames(GainRampMinFrames(outputRate));
        }

        lay->slot.store(eLayerSlot::Live, std::memory_order_release);

        // A streamed voice is activated once its first stream holds the prefill (UpdateStreams), so it never starts on silence.
        if (stream == nullptr || streaming->IsReady(stream))
            PushActivation(lay);
        else
            lay->activationPending = true;

        return layer;
    }

    const ChannelLayout& AmplimixImpl::GetOutputLayout() const
    {
        return ChannelLayout::LargestFitting(GetOutputChannelCount());
    }

    AmUInt16 AmplimixImpl::GetOutputChannelCount() const
    {
        // No driver has called UpdateDevice yet: the output is stereo until the device reports its own layout.
        const PlaybackOutputChannels channels = AMPLIMIX_LOAD_RELAXED(&_mixOutputChannels);
        return channels == PlaybackOutputChannels::Default ? 2 : static_cast<AmUInt16>(channels);
    }

    void AmplimixImpl::PublishScene(AmUInt32 id, AmUInt32 layer)
    {
        auto* lay = GetLayer(layer);

        if (lay->slot.load(std::memory_order_acquire) != eLayerSlot::Live || id != lay->id || lay->releaseRequested)
            return;

        PublishLayerScene(lay);
    }

    static void FillLayerScene(const AmplimixLayerImpl* lay, LayerScene& scene)
    {
        // A sound without a channel has no scene: everything in it stays invalid.
        const RealChannel* channel = lay->snd->sound != nullptr ? lay->snd->sound->GetRealChannel() : nullptr;
        if (channel != nullptr && channel->GetParentChannelState() != nullptr)
            channel->GetParentChannelState()->FillScene(scene);
    }

    /// Frees the instance pipelines that were detached and that the audio thread has let go of.
    static void ReleaseDetachedPipelines(AmplimixLayerImpl* lay)
    {
        std::erase_if(
            lay->pipelineEntries,
            [](const AmplimixLayerImpl::InstancePipelineEntry& entry)
            {
                return entry.instanceId == kAmInvalidObjectId && entry.pipeline.use_count() == 1;
            });
    }

    void AmplimixImpl::PublishLayerScene(AmplimixLayerImpl* lay)
    {
        LayerScene& scene = lay->sceneBuffer->scenes.Write();
        FillLayerScene(lay, scene);

        if (lay->pipeline != nullptr)
            static_cast<PipelineInstanceImpl*>(lay->pipeline.get())->PrepareScene(scene);

        ReleaseDetachedPipelines(lay);

        for (const auto& entry : lay->pipelineEntries)
            static_cast<PipelineInstanceImpl*>(entry.pipeline.get())->PrepareScene(scene);

        lay->sceneBuffer->scenes.Publish();
    }

    bool AmplimixImpl::SetObstruction(AmUInt32 id, AmUInt32 layer, AmReal32 obstruction)
    {
        auto* lay = GetLayer(layer);

        if (lay->slot.load(std::memory_order_acquire) != eLayerSlot::Live || id != lay->id)
            return false;

        AMPLIMIX_STORE(&lay->obstruction, obstruction);

        return true;
    }

    bool AmplimixImpl::SetOcclusion(AmUInt32 id, AmUInt32 layer, AmReal32 occlusion)
    {
        auto* lay = GetLayer(layer);

        if (lay->slot.load(std::memory_order_acquire) != eLayerSlot::Live || id != lay->id)
            return false;

        AMPLIMIX_STORE(&lay->occlusion, occlusion);

        return true;
    }

    bool AmplimixImpl::SetGain(AmUInt32 id, AmUInt32 layer, AmReal32 gain)
    {
        auto* lay = GetLayer(layer);

        if (lay->slot.load(std::memory_order_acquire) != eLayerSlot::Live || id != lay->id)
            return false;

        // A layer stopped before it was heard stays silent while it winds down.
        if (lay->muted.load(std::memory_order_acquire))
            return true;

        AMPLIMIX_STORE(&lay->gain, gain);

        return true;
    }

    bool AmplimixImpl::SetPitch(AmUInt32 id, AmUInt32 layer, AmReal32 pitch)
    {
        auto* lay = GetLayer(layer);

        if (lay->slot.load(std::memory_order_acquire) != eLayerSlot::Live || id != lay->id)
            return false;

        AMPLIMIX_STORE(&lay->pitch, pitch);

        return true;
    }

    bool AmplimixImpl::SetPlaySpeed(AmUInt32 id, AmUInt32 layer, AmReal32 speed)
    {
        auto* lay = GetLayer(layer);

        if (lay->slot.load(std::memory_order_acquire) != eLayerSlot::Live || id != lay->id)
            return false;

        AMPLIMIX_STORE(&lay->userPlaySpeed, speed);

        return true;
    }

    AmSize AmplimixImpl::GetMaxInstancePipelines() const
    {
        return _maxInstancePipelines;
    }

    void AmplimixImpl::SetMaxInstancePipelines(AmSize count)
    {
        _maxInstancePipelines = count;
    }

    bool AmplimixImpl::InstallInstancePipelineTable(AmUInt32 id, AmUInt32 layer)
    {
        auto* lay = GetLayer(layer);
        if (lay->id != id || lay->slot.load(std::memory_order_acquire) != eLayerSlot::Live)
            return false;

        // Built here, on the game thread, with all their slots: the audio thread never allocates for them.
        auto pipelines = std::make_shared<InstancePipelineTable>(_maxInstancePipelines);
        auto streams = std::make_shared<InstanceStreamTable>(kAmMaxChannelInstances);

        PushCommand(
            { [lay, id, pipelines, streams]() -> bool
              {
                  // Drop the command if the layer finished or was reused since it was pushed.
                  if (!IsLiveForCommand(lay, id))
                      return true;

                  lay->instancePipelines = pipelines;
                  lay->instanceStreams = streams;
                  return true;
              } });

        return true;
    }

    bool AmplimixImpl::AttachInstancePipeline(AmUInt32 id, AmUInt32 layer, AmChannelInstanceID instanceId)
    {
        if (_pipeline == nullptr)
            return false;

        if (!PinLayer(id, layer))
            return false;

        struct LayerPinGuard
        {
            AmplimixImpl* mixer;
            AmUInt32 layer;

            ~LayerPinGuard()
            {
                mixer->UnpinLayer(layer);
            }
        } pinGuard{ .mixer = this, .layer = layer };

        // Pinned: the layer cannot be destroyed or reused while the pipeline is built. pipelineFrames is written by
        // StartVoice() on this thread.
        auto* lay = GetLayer(layer);
        const AmUInt64 frames = lay->pipelineFrames;

        // Many instances can come and go within a frame.
        ReleaseDetachedPipelines(lay);

        // Created and configured on the game thread, so the audio thread is never blocked by it. Configuring here, with
        // the sound's channels in and the output layout out, keeps the first Execute() from allocating.
        std::shared_ptr<PipelineInstance> pipeline = _pipeline->CreateInstance(lay);
        if (pipeline == nullptr)
            return false;

        if (frames > 0 && !pipeline->Configure(frames, lay->voice->GetChannelCount(), frames, GetOutputChannelCount()))
        {
            amLogError(
                "Cannot attach the instance pipeline: it cannot render a %u-channel sound to %u channels.",
                static_cast<AmUInt32>(lay->voice->GetChannelCount()), static_cast<AmUInt32>(GetOutputChannelCount()));
            return false;
        }

        if (lay->id != id || lay->slot.load(std::memory_order_acquire) != eLayerSlot::Live)
            return false;

        {
            // It may be mixed before the next frame prepares it.
            LayerScene scene;
            FillLayerScene(lay, scene);
            static_cast<PipelineInstanceImpl*>(pipeline.get())->PrepareScene(scene);
        }

        lay->pipelineEntries.push_back({ instanceId, pipeline });

        PushCommand(
            { [lay, id, instanceId, pipeline]() -> bool
              {
                  if (!IsLiveForCommand(lay, id) || lay->instancePipelines == nullptr)
                      return true;

                  AM_UNUSED(lay->instancePipelines->Attach(instanceId, pipeline));
                  AMPLIMIX_STORE(&lay->instancePipelineCount, lay->instancePipelines->GetSize());
                  return true;
              } });

        return true;
    }

    bool AmplimixImpl::DetachInstancePipeline(AmUInt32 id, AmUInt32 layer, AmChannelInstanceID instanceId)
    {
        AmplimixMutexLocker lock(this);

        auto* lay = GetLayer(layer);
        if (lay->id != id || lay->slot.load(std::memory_order_acquire) != eLayerSlot::Live)
            return false;

        for (auto& entry : lay->pipelineEntries)
            if (entry.instanceId == instanceId)
                entry.instanceId = kAmInvalidObjectId;

        PushCommand(
            { [lay, id, instanceId]() -> bool
              {
                  if (!IsLiveForCommand(lay, id) || lay->instancePipelines == nullptr)
                      return true;

                  // The game thread frees it once this reference is gone, see ReleaseDetachedPipelines().
                  AM_UNUSED(lay->instancePipelines->Detach(instanceId));
                  AMPLIMIX_STORE(&lay->instancePipelineCount, lay->instancePipelines->GetSize());
                  return true;
              } });

        return true;
    }

    AmSize AmplimixImpl::GetInstancePipelineCount(AmUInt32 id, AmUInt32 layer) const
    {
        const AmplimixLayerImpl& lay = _layers[layer & kAmplimixLayersMask];
        if (lay.id != id || lay.slot.load(std::memory_order_acquire) != eLayerSlot::Live)
            return 0;

        return AMPLIMIX_LOAD(&lay.instancePipelineCount);
    }

    bool AmplimixImpl::PinLayer(AmUInt32 id, AmUInt32 layer)
    {
        AmplimixMutexLocker lock(this);

        auto* lay = GetLayer(layer);
        lay->pins.fetch_add(1, std::memory_order_seq_cst);

        // Pairs with the fence in TryDestroyLayer(): either this check sees the destroy, or the destroy sees the pin.
        std::atomic_thread_fence(std::memory_order_seq_cst);

        if (lay->destroyPending.load(std::memory_order_seq_cst) || lay->id != id ||
            lay->slot.load(std::memory_order_acquire) != eLayerSlot::Live)
        {
            UnpinLayer(layer);
            return false;
        }

        return true;
    }

    void AmplimixImpl::UnpinLayer(AmUInt32 layer)
    {
        // A released layer skipped while pinned is destroyed by the next DestroyDetachedLayers() sweep.
        GetLayer(layer)->pins.fetch_sub(1, std::memory_order_seq_cst);
    }

    void AmplimixImpl::SetMasterGain(AmReal32 gain)
    {
        AMPLIMIX_STORE_RELAXED(&_masterGain, gain);
    }

    void AmplimixImpl::StopAll()
    {
        for (AmUInt32 i = 0; i < kAmplimixLayersCount; ++i)
            if (_layers[i].slot.load(std::memory_order_acquire) == eLayerSlot::Live)
                PostVoiceCommand(_layers[i].id, i, eVoiceCommandKind::Stop);
    }

    void AmplimixImpl::HaltAll()
    {
        for (AmUInt32 i = 0; i < kAmplimixLayersCount; ++i)
            if (_layers[i].slot.load(std::memory_order_acquire) == eLayerSlot::Live)
                PostVoiceCommand(_layers[i].id, i, eVoiceCommandKind::Pause);
    }

    void AmplimixImpl::PlayAll()
    {
        for (AmUInt32 i = 0; i < kAmplimixLayersCount; ++i)
            if (_layers[i].slot.load(std::memory_order_acquire) == eLayerSlot::Live)
                PostVoiceCommand(_layers[i].id, i, eVoiceCommandKind::Resume);
    }

    void AmplimixImpl::PostVoiceCommand(
        AmUInt32 id,
        AmUInt32 layer,
        eVoiceCommandKind kind,
        AmTime duration,
        AmUInt64 position,
        AmUInt64 frame,
        StreamSource* stream,
        FaderInstance* curve)
    {
        // A stop that reaches a streamed layer ends its seeks: the unposted pending stream is freed, the queued seek
        // dropped, and nothing more is planned or posted. A swap already posted is left to the voice and its events.
        if ((kind == eVoiceCommandKind::Stop || kind == eVoiceCommandKind::Release) && frame == kVoiceAsap)
        {
            std::lock_guard streamLock(_streamMutex);

            auto* lay = GetLayer(layer);
            if (lay->id == id && lay->streaming != nullptr && lay->slot.load(std::memory_order_acquire) == eLayerSlot::Live &&
                !lay->releaseRequested)
            {
                lay->stopRequested = true;
                lay->hasQueuedSeek = false;

                if (lay->pendingStream != nullptr && !lay->swapPosted)
                {
                    RetireHeldStream(lay, lay->pendingStream);
                    lay->pendingStream = nullptr;
                }

                // Still waiting for its prefill: it is never heard. The voice is activated now, silent, and stops at once,
                // so the layer finishes through the usual events (the channel never announces a beginning).
                if (lay->activationPending.exchange(false))
                {
                    lay->suppressBegin = true;
                    lay->muted = true;
                    AMPLIMIX_STORE(&lay->gain, 0.0f);
                    duration = 0.0;
                    PushActivation(lay);
                }
            }
        }

        std::lock_guard<std::mutex> lock(_voiceOutboxMutex);
        _voiceOutbox.push_back(VoiceCommand{ layer, id, kind, frame, duration, position, stream, curve });
    }

    void AmplimixImpl::FadeOutVoice(AmUInt32 id, AmUInt32 layer, AmTime duration, const AmString& faderName)
    {
        auto* lay = GetLayer(layer);
        if (lay->id != id || lay->slot.load(std::memory_order_acquire) != eLayerSlot::Live || lay->releaseRequested)
            return;

        // Never replaced: the audio thread may already be reading it.
        if (lay->fadeOutCurve == nullptr)
            lay->fadeOutCurve = Fader::Construct(faderName);

        PostVoiceCommand(id, layer, eVoiceCommandKind::Stop, duration, 0, kVoiceAsap, nullptr, lay->fadeOutCurve.get());
    }

    void AmplimixImpl::PushActivation(AmplimixLayerImpl* layer)
    {
        PushCommand(
            { [this, layer]() -> bool
              {
                  // Add to active layer list
                  ActivateLayer(GetLayerIndex(layer));
                  return true;
              } });
    }

    void AmplimixImpl::FlushVoiceCommands()
    {
        std::lock_guard<std::mutex> lock(_voiceOutboxMutex);

        // A full queue keeps the rest for the next frame: nothing is dropped.
        AmSize sent = 0;
        while (sent < _voiceOutbox.size() && _voiceCommands->TryEnqueue(_voiceOutbox[sent]))
            ++sent;

        _voiceOutbox.erase(_voiceOutbox.begin(), _voiceOutbox.begin() + static_cast<std::ptrdiff_t>(sent));
    }

    void AmplimixImpl::DrainVoiceCommands()
    {
        VoiceCommand command;
        while (_voiceCommands->TryDequeue(command))
        {
            auto* lay = GetLayer(command.layer);
            if (!IsLiveForCommand(lay, command.id) || lay->voice == nullptr)
                continue;

            lay->voice->Enqueue(command);
        }
    }

    eVoiceState AmplimixImpl::GetVoiceState(AmUInt32 id, AmUInt32 layer) const
    {
        const AmplimixLayerImpl& lay = _layers[layer & kAmplimixLayersMask];
        // Read from the layer, never from the voice: the audio thread may destroy the voice once its release is pushed.
        if (lay.id != id || lay.slot.load(std::memory_order_acquire) != eLayerSlot::Live)
            return eVoiceState::Idle;

        return lay.voiceState.load(std::memory_order_acquire);
    }

    bool AmplimixImpl::GetVoicePosition(AmUInt32 id, AmUInt32 layer, AmUInt64& position) const
    {
        const std::optional<StreamPlace::Value> place = GetVoicePlace(id, layer);
        if (!place)
            return false;

        position = place->position;
        return true;
    }

    std::optional<StreamPlace::Value> AmplimixImpl::GetVoicePlace(AmUInt32 id, AmUInt32 layer) const
    {
        const AmplimixLayerImpl& lay = _layers[layer & kAmplimixLayersMask];
        if (lay.id != id || lay.slot.load(std::memory_order_acquire) != eLayerSlot::Live)
            return std::nullopt;

        // A streamed voice resuming a virtual cursor waits for its prefill before it renders: until it starts, it stands
        // where the cursor does, or a demotion in that window would anchor the cursor back on the frame it resumed from.
        if (lay.resumesCursor.load(std::memory_order_acquire) && lay.voiceState.load(std::memory_order_acquire) == eVoiceState::Scheduled)
            return StreamPlace::At(lay.resumeCursor, GetAudioClock(), lay.streamWraps + 1);

        return lay.voicePlace.Load();
    }

    AmUInt64 AmplimixImpl::GetAudioClock() const
    {
        return _audioClock.load(std::memory_order_acquire);
    }

    void AmplimixImpl::ReleaseLayer(AmUInt32 id, AmUInt32 layer)
    {
        auto* lay = GetLayer(layer);
        if (lay->id != id || lay->slot.load(std::memory_order_acquire) != eLayerSlot::Live || lay->releaseRequested)
            return;

        // Game thread only: from here on nothing on the game thread reads the voice or the sound of this layer.
        lay->releaseRequested = true;

        // The audio thread only takes the layer out of its active list; the game thread destroys it once it sees the
        // layer detached and unpinned (DestroyDetachedLayers), so the audio thread never frees or locks for it.
        PushCommand(
            { [this, lay, id]() -> bool
              {
                  if (!IsLiveForCommand(lay, id))
                      return true;

                  DeactivateLayer(GetLayerIndex(lay));
                  lay->detached.store(true, std::memory_order_release);
                  return true;
              } });

        _pendingDestroys.push_back(GetLayerIndex(lay));
    }

    bool AmplimixImpl::TryDestroyLayer(AmplimixLayerImpl* layer)
    {
        if (!layer->detached.load(std::memory_order_acquire))
            return false;

        // Pairs with the fence in PinLayer(): either this check sees the pin, or the pin sees the destroy and fails.
        layer->destroyPending.store(true, std::memory_order_seq_cst);
        std::atomic_thread_fence(std::memory_order_seq_cst);

        if (layer->pins.load(std::memory_order_seq_cst) > 0)
        {
            layer->destroyPending.store(false, std::memory_order_seq_cst);
            return false;
        }

        // Deleted last, without the lock: it may release a sound, which halts the channels that still play it.
        AmUniquePtr<SoundInstance, eMemoryPoolKind_Amplimix> sound;

        {
            std::lock_guard streamLock(_streamMutex);

            if (layer->snd != nullptr)
            {
                sound = std::move(layer->snd->sound);
                layer->snd = nullptr;
            }

            layer->Destroy();
        }

        return true;
    }

    void AmplimixImpl::DestroyDetachedLayers()
    {
        if (_pendingDestroys.empty())
            return;

        // Destroying a layer deletes its sound instance, which may release a sound and halt channels: work on a copy so
        // a release made meanwhile lands in the list for the next sweep.
        std::vector<AmUInt32> pending;
        pending.reserve(_pendingDestroys.capacity());
        pending.swap(_pendingDestroys);

        for (const AmUInt32 index : pending)
            if (!TryDestroyLayer(&_layers[index]))
                _pendingDestroys.push_back(index);
    }

    void AmplimixImpl::DiscardVoice(AmUInt32 id, AmUInt32 layer)
    {
        // The layer owns the sound instance: destroying the layer after the mix deletes it, whether or not the voice
        // finished. The caller must not delete the instance itself.
        ReleaseLayer(id, layer);
    }

    std::shared_ptr<const VoiceStreamSlot> AmplimixImpl::AttachInstanceStream(
        AmUInt32 id, AmUInt32 layer, AmChannelInstanceID instanceId, AmUInt64 cursor, AmUInt32 loopCount)
    {
        if (!PinLayer(id, layer))
            return nullptr;

        auto* lay = GetLayer(layer);

        // A streamed layer gives the instance a stream (and decoder) of its own.
        if (lay->streaming != nullptr)
        {
            const std::shared_ptr<const VoiceStreamSlot> attached = AttachStreamedInstance(lay, id, instanceId, cursor, loopCount);
            UnpinLayer(layer);
            return attached;
        }

        auto stream = ampoolshared(eMemoryPoolKind_Amplimix, VoiceStreamSlot);
        const bool ready = lay->voice != nullptr && lay->voice->InitializeSlot(*stream, cursor, loopCount);
        UnpinLayer(layer);

        if (!ready)
            return nullptr;

        PushCommand(
            { [lay, id, instanceId, stream]() -> bool
              {
                  if (!IsLiveForCommand(lay, id) || lay->instanceStreams == nullptr)
                      return true;

                  // Discard the filter's group delay, so the instance lines up with the primary path.
                  lay->voice->PrimeStream(*stream);

                  AM_UNUSED(lay->instanceStreams->Attach(instanceId, stream));
                  return true;
              } });

        return stream;
    }

    std::shared_ptr<const VoiceStreamSlot> AmplimixImpl::AttachStreamedInstance(
        AmplimixLayerImpl* lay, AmUInt32 id, AmChannelInstanceID instanceId, AmUInt64 cursor, AmUInt32 loopCount)
    {
        std::lock_guard streamLock(_streamMutex);

        if (lay->releaseRequested || lay->stopRequested || lay->voice == nullptr || lay->snd == nullptr || lay->snd->sound == nullptr)
            return nullptr;

        // Recorded already (attached or waiting for its prefill): never a second decoder for the same instance.
        const auto known = std::ranges::find(
            lay->instanceEntries, instanceId,
            [](const AmplimixLayerImpl::InstanceStreamEntry& entry)
            {
                return entry.instanceId;
            });
        if (known != lay->instanceEntries.end())
            return known->slot;

        auto opener = lay->snd->sound->MakeStreamDecoderOpener();
        if (!opener)
            return nullptr;

        // The ring is planned at the instance's own cursor, with the resampler's preroll before it. The reader counts the
        // wraps from its own start, so the plan holds all of them: an instance never seeks, it only wraps inside its ring.
        const AmUInt64 target = lay->end > lay->start ? std::clamp(cursor, lay->start, lay->end - 1) : lay->start;
        AmUInt64 preroll = 0;
        const StreamPlan plan =
            PlanStream(lay->start, lay->end, lay->streamLoop, StreamWraps(lay->streamLoop, loopCount), target, lay->prerollFrames, preroll);

        const SoundFormat& format = lay->snd->format;
        StreamSource* source = lay->streaming->CreateDeferred(
            std::move(opener), plan, format.GetNumChannels(), format.GetSampleRate(), GetStreamCapacityFloor(format.GetSampleRate()));
        lay->streaming->WakeUp();

        // Bound to the instance's own stream: never the voice's current one, which swaps and is retired.
        auto slot = ampoolshared(eMemoryPoolKind_Amplimix, VoiceStreamSlot);
        if (!lay->voice->InitializeSlot(*slot, target, loopCount, source))
        {
            lay->streaming->Retire(source); // nothing else knows this source yet
            return nullptr;
        }

        lay->instanceSources.push_back(source);

        AmplimixLayerImpl::PendingInstanceAttach attach;
        attach.instanceId = instanceId;
        attach.slot = slot;
        attach.source = source;
        attach.cursor = target;
        attach.probe = std::make_shared<AmplimixLayerImpl::InstanceSlipProbe>();

        AmplimixLayerImpl::InstanceStreamEntry entry;
        entry.instanceId = instanceId;
        entry.source = source;
        entry.cursor = target;
        entry.slot = attach.slot;
        entry.probe = attach.probe;
        lay->instanceEntries.push_back(std::move(entry));

        if (lay->streaming->IsReady(source))
            PushInstanceAttach(lay, id, attach);
        else
            lay->pendingAttaches.push_back(std::move(attach));

        return slot;
    }

    void AmplimixImpl::PushInstanceAttach(AmplimixLayerImpl* lay, AmUInt32 id, const AmplimixLayerImpl::PendingInstanceAttach& attach)
    {
        PushCommand(
            { [lay, id, instanceId = attach.instanceId, slot = attach.slot, cursor = attach.cursor, probe = attach.probe]() -> bool
              {
                  if (!IsLiveForCommand(lay, id) || lay->instanceStreams == nullptr)
                      return true;

                  // The ring is planned at the cursor: seeking through the stream maps the reader there and primes the
                  // resampler history from the ring's preroll. Nothing here allocates, locks or logs.
                  slot->stream.Seek(slot->reader, cursor);

                  const AmUInt64 actual = slot->reader.GetCursor();
                  probe->actual.store(actual, std::memory_order_relaxed);
                  probe->state.store(
                      actual == cursor ? AmplimixLayerImpl::InstanceSlipProbe::kExact : AmplimixLayerImpl::InstanceSlipProbe::kSlipped,
                      std::memory_order_release);

                  // Discard the filter's group delay, so the instance lines up with the primary path.
                  lay->voice->PrimeStream(*slot);

                  AM_UNUSED(lay->instanceStreams->Attach(instanceId, slot));
                  return true;
              } });
    }

    bool AmplimixImpl::DetachInstanceStream(AmUInt32 id, AmUInt32 layer, AmChannelInstanceID instanceId)
    {
        if (!PinLayer(id, layer))
            return false;

        auto* lay = GetLayer(layer);

        if (lay->streaming != nullptr)
        {
            std::lock_guard streamLock(_streamMutex);

            const auto entry = std::ranges::find(
                lay->instanceEntries, instanceId,
                [](const AmplimixLayerImpl::InstanceStreamEntry& e)
                {
                    return e.instanceId;
                });

            if (entry != lay->instanceEntries.end())
            {
                StreamSource* source = entry->source;
                source->SetSuspended(true); // the worker stops refilling it

                const auto pending = std::ranges::find(
                    lay->pendingAttaches, instanceId,
                    [](const AmplimixLayerImpl::PendingInstanceAttach& p)
                    {
                        return p.instanceId;
                    });

                if (pending != lay->pendingAttaches.end())
                {
                    // Still waiting for its prefill: the audio thread never heard of it, nothing reads it and there is no
                    // detach to push. Its stream is retired now, once.
                    lay->pendingAttaches.erase(pending);
                    lay->instanceEntries.erase(entry);

                    const auto owned = std::ranges::find(lay->instanceSources, source);
                    if (owned != lay->instanceSources.end())
                        lay->instanceSources.erase(owned);

                    lay->streaming->Retire(source);
                    UnpinLayer(layer);
                    return true;
                }

                // The audio thread may read it until the detach below ran: it is retired once it let go of the slot.
                lay->retiringInstances.push_back({ std::move(entry->slot), source });
                lay->instanceEntries.erase(entry);
            }
        }

        UnpinLayer(layer);

        PushCommand(
            { [lay, id, instanceId]() -> bool
              {
                  if (IsLiveForCommand(lay, id) && lay->instanceStreams != nullptr)
                      AM_UNUSED(lay->instanceStreams->Detach(instanceId)); // released after the mix, like pipelines
                  return true;
              } });

        return true;
    }

    bool AmplimixImpl::SeekVoice(AmUInt32 id, AmUInt32 layer, AmUInt64 position, AmUInt64 clock)
    {
        std::lock_guard streamLock(_streamMutex);

        auto* lay = GetLayer(layer);

        // A streamed layer that is not the caller's any more (the slot was reused) has nothing to seek.
        if (lay->streaming != nullptr && lay->id != id)
            return false;

        // The explicit position wins over the virtual cursor the voice was resuming from.
        lay->resumesCursor.store(false, std::memory_order_release);

        // In-memory voices seek in place.
        if (lay->streaming == nullptr)
        {
            PostVoiceCommand(id, layer, eVoiceCommandKind::Seek, 0.0, position, clock);
            return true;
        }

        if (lay->slot.load(std::memory_order_acquire) != eLayerSlot::Live || lay->releaseRequested || lay->stopRequested ||
            lay->snd == nullptr)
            return false;

        return SeekStreamedLayer(lay, position, clock);
    }

    bool AmplimixImpl::HasPendingStreamSeek(AmUInt32 id, AmUInt32 layer)
    {
        std::lock_guard streamLock(_streamMutex);

        const auto* lay = GetLayer(layer);
        return lay->id == id && lay->streaming != nullptr && (lay->pendingStream != nullptr || lay->hasQueuedSeek);
    }

    bool AmplimixImpl::SeekStreamedLayer(AmplimixLayerImpl* layer, AmUInt64 position, AmUInt64 clock)
    {
        if (layer->stopRequested)
            return false;

        // A swap is in flight: the newest seek waits for it. It never created a stream, so a superseded one costs nothing.
        // After a lost drop the in-flight swap may never be reported: the gate is lifted and the voice resolves seeks in order.
        if (layer->swapPosted && !layer->dropsLost)
        {
            layer->queuedPosition = position;
            layer->queuedClock = clock;
            layer->hasQueuedSeek = true;
            return true;
        }

        StreamingThread* streaming = layer->streaming;

        // A pending stream the audio thread never saw is superseded: nothing reads it, free it now. A posted one stays held
        // until its own Dropped (or the layer's destroy): the voice may still read it.
        if (layer->pendingStream != nullptr && !layer->swapPosted)
        {
            RetireHeldStream(layer, layer->pendingStream);
            layer->pendingStream = nullptr;
        }

        // Every streamed seek gets its own decoder position: the ring of the stream being read must never be rewound. The
        // worker opens it, so a seek never reads the file on this thread.
        auto opener = layer->snd->sound->MakeStreamDecoderOpener();
        if (!opener)
            return false;

        // Wraps left: what the sound started with minus the seams the voice reported. The reports lag the voice, so this
        // may over-estimate; a longer plan only decodes more than the voice ends up reading.
        AmUInt32 wraps = layer->streamWraps;
        if (layer->streamLoop && wraps != SourceReader::kInfiniteWraps)
            wraps = wraps > layer->loopsSeen ? wraps - layer->loopsSeen : 0;

        AmUInt64 preroll = 0;
        const StreamPlan plan =
            PlanStream(layer->start, layer->end, layer->streamLoop, wraps, std::min(position, layer->end), layer->prerollFrames, preroll);

        const SoundFormat& format = layer->snd->format;
        StreamSource* stream = streaming->CreateDeferred(
            std::move(opener), plan, format.GetNumChannels(), format.GetSampleRate(), GetStreamCapacityFloor(format.GetSampleRate()));
        streaming->WakeUp();

        layer->swapPosted = false;
        layer->heldStreams.push_back(stream);
        layer->pendingStream = stream;
        layer->pendingPosition = position;
        layer->pendingClock = clock;

        // Synchronous (offline) streams are ready at once: the seek lands exactly when it was requested.
        if (streaming->IsReady(stream))
            PostStreamSeek(layer);

        return true;
    }

    void AmplimixImpl::PostStreamSeek(AmplimixLayerImpl* layer)
    {
        if (layer->pendingStream == nullptr || layer->swapPosted || layer->stopRequested)
            return;

        // A stream that failed before it held a frame never opened its decoder: the seek is given up and the sound plays
        // on where it is, rather than ending on an empty stream.
        if (layer->pendingStream->GetRing().IsFailed() && layer->pendingStream->GetRing().GetWriteIndex() == 0)
        {
            amLogWarning("The seek of layer %u is ignored: its stream could not be opened.", GetLayerIndex(layer));
            RetireHeldStream(layer, layer->pendingStream);
            layer->pendingStream = nullptr;
            return;
        }

        PostVoiceCommand(
            layer->id, GetLayerIndex(layer), eVoiceCommandKind::Seek, 0.0, layer->pendingPosition, layer->pendingClock,
            layer->pendingStream);
        layer->swapPosted = true;
        ++layer->swapsPosted;
    }

    void AmplimixImpl::UpdateStreams()
    {
        StreamingThread* streaming = _engineState != nullptr ? _engineState->streaming.get() : nullptr;
        if (streaming == nullptr)
            return;

        std::lock_guard streamLock(_streamMutex);

        streaming->CollectRetired();

        // Only the layers that stream: usually none or a few, out of every layer of the mixer.
        for (auto it = _streamedLayers.begin(); it != _streamedLayers.end();)
        {
            auto& lay = _layers[*it];

            // A layer that does not stream any more (destroyed, or reused by an in-memory sound) leaves the list.
            if (lay.streaming == nullptr)
            {
                lay.inStreamedLayers = false;
                it = _streamedLayers.erase(it);
                continue;
            }

            ++it;

            if (lay.slot.load(std::memory_order_acquire) != eLayerSlot::Live || lay.releaseRequested || lay.stopRequested)
                continue;

            if (lay.activationPending && streaming->IsReady(lay.stream))
            {
                lay.activationPending = false;
                PushActivation(&lay);
            }

            if (lay.pendingStream != nullptr && !lay.swapPosted && streaming->IsReady(lay.pendingStream))
                PostStreamSeek(&lay);

            // Instances whose stream holds its prefill attach now.
            for (auto it = lay.pendingAttaches.begin(); it != lay.pendingAttaches.end();)
            {
                if (!streaming->IsReady(it->source))
                {
                    ++it;
                    continue;
                }

                PushInstanceAttach(&lay, lay.id, *it);
                it = lay.pendingAttaches.erase(it);
            }

            // Detached instance streams the audio thread let go of are retired (a retired source is never read again).
            for (auto it = lay.retiringInstances.begin(); it != lay.retiringInstances.end();)
            {
                if (it->slot.use_count() != 1)
                {
                    ++it;
                    continue;
                }

                std::atomic_thread_fence(std::memory_order_acquire);

                const auto owned = std::ranges::find(lay.instanceSources, it->source);
                if (owned != lay.instanceSources.end())
                    lay.instanceSources.erase(owned);

                streaming->Retire(it->source);
                it = lay.retiringInstances.erase(it);
            }

            // A reader that landed elsewhere than its planned cursor is reported once, here: never on the audio thread.
            for (auto& entry : lay.instanceEntries)
            {
                if (entry.slipReported ||
                    entry.probe->state.load(std::memory_order_acquire) != AmplimixLayerImpl::InstanceSlipProbe::kSlipped)
                    continue;

                entry.slipReported = true;
                amLogDebug(
                    "Instance %llu of layer %u started at source frame %llu instead of %llu: its stream did not hold the frame.",
                    static_cast<unsigned long long>(entry.instanceId), GetLayerIndex(&lay),
                    static_cast<unsigned long long>(entry.probe->actual.load(std::memory_order_relaxed)),
                    static_cast<unsigned long long>(entry.cursor));
            }
        }
    }

    void AmplimixImpl::HandleStreamSwapped(AmplimixLayerImpl* layer, const StreamSource* stream)
    {
        // Informational: the voice reads @p stream now. Nothing is retired here: the previous stream is reported by
        // StreamDropped.
        if (stream == nullptr || stream == layer->stream)
            return;

        // Only streams this layer created are tracked (a stale event of a destroyed layer's slot is ignored).
        if (std::find(layer->heldStreams.begin(), layer->heldStreams.end(), stream) == layer->heldStreams.end())
            return;

        layer->stream = const_cast<StreamSource*>(stream);

        // A stream adopted that is not the current pending one belongs to a seek whose drop was lost (see dropsLost).
        if (stream != layer->pendingStream)
            return;

        layer->pendingStream = nullptr;
        layer->swapPosted = false;
        ++layer->swapsAdopted;

        RunQueuedSeek(layer);
    }

    void AmplimixImpl::HandleStreamDropped(AmplimixLayerImpl* layer, StreamSource* stream)
    {
        if (stream == nullptr)
        {
            // A drop was lost: retire nothing because of it, the layer keeps its streams until it is destroyed.
            layer->dropsLost = true;
            return;
        }

        if (std::find(layer->heldStreams.begin(), layer->heldStreams.end(), stream) == layer->heldStreams.end())
            return; // not ours any more: retired already

        if (stream == layer->stream)
        {
            // The voice cannot drop its current stream in a correct run: keep it (the layer retires it at destroy).
            amLogWarning("The voice of layer %u dropped the stream it was reading.", GetLayerIndex(layer));
            return;
        }

        const bool wasPending = stream == layer->pendingStream;
        RetireHeldStream(layer, stream);

        if (wasPending)
        {
            // The in-flight seek ended without a swap: the voice is free for the next one.
            layer->pendingStream = nullptr;
            if (layer->swapPosted)
                ++layer->swapsDropped;
            layer->swapPosted = false;
            RunQueuedSeek(layer);
        }
    }

    void AmplimixImpl::RunQueuedSeek(AmplimixLayerImpl* layer)
    {
        if (!layer->hasQueuedSeek || layer->releaseRequested || layer->stopRequested)
            return;

        layer->hasQueuedSeek = false;
        SeekStreamedLayer(layer, layer->queuedPosition, layer->queuedClock);
    }

    void AmplimixImpl::DispatchVoiceEvents()
    {
        // Streams the voices dropped are freed, and the ones that are ready start or swap.
        UpdateStreams();

        // Layers the audio thread detached since the last frame are destroyed here, on the game thread.
        DestroyDetachedLayers();

        VoiceEvent event;
        while (_voiceEvents->TryDequeue(event))
            HandleVoiceEvent(event);
    }

    void AmplimixImpl::HandleVoiceEvent(const VoiceEvent& event)
    {
        if (event.kind == eVoiceEventKind::Error)
            amLogError("Voice on layer %u failed to render and was stopped.", event.layer);

        AmplimixLayerImpl* layer = GetLayer(event.layer);

        // Stream events work on bookkeeping the layer keeps until it is destroyed, so they apply to a released layer too:
        // a dropped stream is retired at once, and the rest is retired with the layer.
        if (layer->id == event.id && layer->slot.load(std::memory_order_acquire) == eLayerSlot::Live && layer->streaming != nullptr)
        {
            switch (event.kind)
            {
            case eVoiceEventKind::StreamDropped:
                {
                    std::lock_guard streamLock(_streamMutex);
                    HandleStreamDropped(layer, const_cast<StreamSource*>(event.stream));
                    return;
                }

            case eVoiceEventKind::StreamSwapped:
                {
                    std::lock_guard streamLock(_streamMutex);
                    HandleStreamSwapped(layer, event.stream);
                    return;
                }

            case eVoiceEventKind::Underrun:
                layer->streaming->RecordUnderrun();

                if (!layer->underrunWarned && !layer->releaseRequested && !layer->suppressBegin && layer->snd != nullptr &&
                    layer->snd->sound != nullptr)
                {
                    layer->underrunWarned = true;
                    amLogWarning(
                        "Stream underrun on '%s': the streaming thread could not keep up. Consider a larger streaming buffer.",
                        layer->snd->sound->GetSound()->GetName().c_str());
                }
                return;

            default:
                break;
            }
        }

        // A layer whose release was requested is destroyed on the game thread at the next sweep: never read its sound.
        if (layer->id != event.id || layer->slot.load(std::memory_order_acquire) != eLayerSlot::Live || layer->releaseRequested ||
            layer->snd == nullptr)
            return;

        SoundInstance* sound = layer->snd->sound.get();
        ChannelInternalState* channelState = sound != nullptr ? sound->GetChannel().GetState() : nullptr;

        // The channel may have been reset and reused since: only the channel that still owns this layer hears the event.
        const bool owned = channelState != nullptr && channelState->GetRealChannel().OwnsMixerLayer(event.layer, sound);

        switch (event.kind)
        {
        case eVoiceEventKind::Started:
            if (owned)
            {
                const AmUInt64 requested = channelState->GetRealChannel().GetRequestedStartFrame(event.layer);
                if (requested != kVoiceAsap && event.frame > requested)
                    amLogDebug("Scheduled start landed %llu frames late.", static_cast<unsigned long long>(event.frame - requested));

                // Set when a stop reached the layer before it was activated.
                if (!layer->suppressBegin.load(std::memory_order_acquire))
                    channelState->TriggerBegin();
            }
            break;

        case eVoiceEventKind::Looped:
            layer->loopsSeen += event.count;
            for (AmUInt32 i = 0; i < event.count; ++i)
            {
                // A callback may give the channel to another sound.
                if (owned && channelState->GetRealChannel().OwnsMixerLayer(event.layer, sound))
                    channelState->Trigger(eChannelEvent_Loop);
            }
            break;

        case eVoiceEventKind::Underrun:
        case eVoiceEventKind::StreamSwapped:
        case eVoiceEventKind::StreamDropped:
            // Handled above, for streamed layers only.
            break;

        case eVoiceEventKind::FadedOut:
            if (owned)
                channelState->OnVoiceFadedOut(event.layer, event.target, event.frame, { event.sourcePosition, event.passesDone });
            break;

        case eVoiceEventKind::Ended:
            if (owned)
                HandleVoiceEnded(layer, event.layer, channelState);
            break;

        case eVoiceEventKind::Finished:
            if (owned)
                channelState->GetRealChannel().ForgetMixerLayer(event.layer);
            ReleaseLayer(event.id, event.layer);
            break;

        case eVoiceEventKind::Error:
            if (owned)
                channelState->HaltInternal();
            break;

        case eVoiceEventKind::Count:
            break;
        }
    }

    void AmplimixImpl::HandleVoiceEnded(AmplimixLayerImpl* layer, AmUInt32 mixerLayerId, ChannelInternalState* channelState)
    {
        const SoundInstance* sound = layer->snd->sound.get();
        amLogDebug("Ended sound: '%s'.", sound->GetSound()->GetName().c_str());

        // PlayAll collections chain the next sound, switch containers end with their last one, everything else with its sound.
        const bool stopping = _engineState != nullptr && _engineState->stopping.load(std::memory_order_acquire);
        const CollectionImpl* collection = channelState->GetCollection();
        const bool playsAll = collection != nullptr && collection->GetDefinition()->play_mode() == CollectionPlayMode_PlayAll;

        // A layer on its way out (a switch change, a demotion) ends alone: the channel goes on without it.
        // One that already stopped settled its events, possibly from its virtual layers. One that is virtual ends when its own
        // place reaches the end, which the game may have moved, or paused, since.
        RealChannel& realChannel = channelState->GetRealChannel();
        if (realChannel.IsLayerStopping(mixerLayerId) &&
            (channelState->Stopped() ||
             (!stopping &&
              (channelState->IsVirtual() || playsAll || channelState->GetSwitchContainer() != nullptr ||
               realChannel.HasOtherLayer(mixerLayerId)))))
            return;

        if (!stopping && channelState->GetSwitchContainer() != nullptr && realChannel.HasOtherLayer(mixerLayerId))
            return realChannel.StopMixerLayer(mixerLayerId);

        if (playsAll && !stopping)
        {
            realChannel.MarkAsPlayed(sound->GetSound());
            if (!realChannel.AllSoundsHasPlayed() && (!channelState->PrepareNextSound(mixerLayerId) || channelState->Play()))
                return;

            realChannel.ClearPlayedSounds();
        }

        const AmUInt64 stateId = channelState->GetChannelStateId();
        channelState->Trigger(eChannelEvent_End);

        // A callback may give the channel to another sound.
        if (channelState->GetChannelStateId() == stateId)
            channelState->HaltInternal();
    }

    static thread_local bool tl_insideAudioMutex = false;

    bool AmplimixImpl::IsInsideThreadMutex() const
    {
        return tl_insideAudioMutex;
    }

    void AmplimixImpl::PushCommand(const MixerCommand& command)
    {
        // Fast path
        if (_commandsStack.TryEnqueue(command))
            return;

        if (!IsInsideThreadMutex())
        {
            // Spin briefly — the audio thread drains at callback rate (~5ms)
            for (int i = 0; i < 256; ++i)
            {
                std::this_thread::yield();
                if (_commandsStack.TryEnqueue(command))
                    return;
            }

            // Wait for the current mix cycle to finish (drains the queue)
            amLogWarning("Amplimix command queue full, waiting for mix cycle to drain.");
            Wait();

            if (_commandsStack.TryEnqueue(command))
                return;
        }

        amLogWarning("Amplimix command queue still full after wait. Executing command inline (mixer idle).");
        if (command.callback)
            command.callback();
    }

    const Pipeline* AmplimixImpl::GetPipeline() const
    {
        return _pipeline;
    }

    Pipeline* AmplimixImpl::GetPipeline()
    {
        return _pipeline;
    }

    void AmplimixImpl::ExecuteCommands()
    {
        MixerCommand command;
        while (_commandsStack.TryDequeue(command))
            if (command.callback)
                AM_UNUSED(command.callback());
    }

    bool AmplimixImpl::MixVoice(AmplimixLayerImpl* layer, AudioBuffer* buffer, AmUInt64 offset, AmUInt64 frames, AmUInt64 blockClock)
    {
        Voice* voice = layer->voice;
        UpdateSpeed(layer, frames);
        voice->BeginBlock(blockClock, frames);

        const AmUInt16 outputChannels = GetOutputChannelCount();
        AMPLITUDE_ASSERT(outputChannels >= 1 && outputChannels <= kAmplimixMaxOutputChannels);

        const AmReal32 gain = AMPLIMIX_LOAD(&_masterGain) * AMPLIMIX_LOAD(&layer->gain);
        const bool audible = voice->IsAudible() && layer->pipeline != nullptr;

        if (!audible)
        {
            AdvanceLayerGain(layer->_mixGain, outputChannels, gain, frames);
        }
        else if (IsSeparateMode(layer))
        {
            MixVoiceInstances(layer, buffer, offset, frames, gain, outputChannels);
        }
        else
        {
            SoundChunk* source = layer->_chunkPool.Acquire(frames, voice->GetChannelCount());
            SoundChunk* out = layer->_chunkPool.Acquire(source->frames, outputChannels);

            voice->RenderPrimary(*source->buffer);
            layer->pipeline->Execute(*source->buffer, *out->buffer);
            voice->ApplyGain(*out->buffer);
            MixLayerWithGain(layer->_mixGain, outputChannels, gain, *out->buffer, *buffer, offset, frames);

            layer->_chunkPool.Release(out);
            layer->_chunkPool.Release(source);
        }

        voice->EndBlock();
        layer->voicePlace.Store(voice->GetPublishedPlace());
        layer->voiceState.store(voice->GetPublishedState(), std::memory_order_release);
        voice->GetMailbox().Publish(*_voiceEvents);
        layer->ResetPipeline();

        return audible;
    }

    bool AmplimixImpl::IsSeparateMode(const AmplimixLayerImpl* layer)
    {
        return layer->instancingEnabled && layer->instancingMode == eChannelInstanceMode_Separate && !layer->instanceData.empty();
    }

    void AmplimixImpl::UpdateSpeed(AmplimixLayerImpl* layer, AmUInt64 frames)
    {
        const AmReal32 target = AM_MAX(AMPLIMIX_LOAD(&layer->pitch) * AMPLIMIX_LOAD(&layer->userPlaySpeed), 0.001f);

        AmReal32 end = layer->currentSpeed;
        if (end != target)
        {
            // Ease toward the target, and settle exactly so the ramp collapses and the resampler is not re-tuned.
            const AmReal32 next = Lerp(0.75f, end, target);
            end = std::abs(next - target) < 1e-6f ? target : next;
        }

        // The ratio is ramped across the block's frames instead of being held at one value for all of them. A target
        // that moves every block -- a glide, Doppler, a rate change -- would otherwise leave the read position a
        // staircase, and a staircase that moves is audible as a click at every block boundary.
        layer->voice->SetSpeedRamp(layer->currentSpeed, end, frames);
        layer->currentSpeed = end;
    }

    void AmplimixImpl::MixVoiceInstances(
        AmplimixLayerImpl* layer, AudioBuffer* buffer, AmUInt64 offset, AmUInt64 frames, AmReal32 gain, AmUInt16 outputChannels)
    {
        Voice* voice = layer->voice;

        SoundChunk* source = layer->_chunkPool.Acquire(frames, voice->GetChannelCount());
        SoundChunk* out = layer->_chunkPool.Acquire(source->frames, outputChannels);

        bool allFinished = true;
        AmUInt64 lastFinish = 0;

        for (AmSize index = 0; index < layer->instanceData.size(); ++index)
        {
            auto& data = layer->instanceData[index];

            // An instance renders once its stream is attached; until then (one block at most) it is silent.
            VoiceStreamSlot* slot = layer->instanceStreams != nullptr ? layer->instanceStreams->Find(data.instanceId) : nullptr;
            if (slot == nullptr)
            {
                allFinished = false;
                continue;
            }

            if (slot->stream.IsFinished())
                continue;

            // Set instance context for pipeline nodes
            layer->processingInstance = true;
            layer->currentInstanceIndex = index;

            // Instances with their own pipeline keep independent node state; others share the layer pipeline.
            PipelineInstance* instancePipeline =
                layer->instancePipelines != nullptr ? layer->instancePipelines->Find(data.instanceId) : nullptr;
            layer->sharedInstancePipeline = instancePipeline == nullptr;

            source->buffer->Clear();
            out->buffer->Clear();

            voice->ApplySpeedTo(slot->stream);
            const auto report = voice->Render(*slot, *source->buffer);
            (instancePipeline != nullptr ? instancePipeline : layer->pipeline.get())->Execute(*source->buffer, *out->buffer);
            voice->ApplyGain(*out->buffer);
            MixLayerInstanceWithGain(layer->_mixGain, outputChannels, gain, *out->buffer, *buffer, offset, frames);

            data.cursor = slot->stream.IsFinished() ? layer->end : slot->stream.GetSourcePosition(slot->reader);
            slot->place.Store(data.cursor, slot->stream.IsFinished() ? StreamPlace::kMaxPasses : slot->stream.GetPassesDone(slot->reader));
            if (report.finished)
                lastFinish = AM_MAX(lastFinish, report.finishedFrame);
            else
                allFinished = false;

            // Write the cursor back through the channel's atomic slots (the game-owned instance containers are never
            // touched from the audio thread), for the game thread to know where the instance is. A layer that is recreated
            // does not start from it: RealChannel takes the place stored above, and the starts it is given. The id check
            // drops stores that race a re-publication.
            if (layer->cursorSlots != nullptr && index < kAmMaxChannelInstances)
            {
                auto& cursorSlot = layer->cursorSlots[index];
                if (cursorSlot.id.load(std::memory_order_acquire) == data.instanceId)
                    cursorSlot.cursor.store(data.cursor, std::memory_order_release);
            }

            // Clear per-block caches before the next instance. A per-instance pipeline keeps its DSP state; the shared
            // pipeline is reset between instances.
            if (instancePipeline != nullptr)
                instancePipeline->Reset();
            else
                layer->ResetPipeline();
        }

        // Every instance mixed through a copy of the layer ramp; advance it once for this block.
        AdvanceLayerGain(layer->_mixGain, outputChannels, gain, frames);

        // Clear instance processing context
        layer->processingInstance = false;
        layer->sharedInstancePipeline = false;
        layer->currentInstanceIndex = 0;

        layer->_chunkPool.Release(out);
        layer->_chunkPool.Release(source);

        if (allFinished)
            voice->NotifySourcesFinished(lastFinish);
    }

    AmplimixLayerImpl* AmplimixImpl::GetLayer(AmUInt32 layer)
    {
        // get layer based on the lowest bits of layer id
        return &_layers[layer & kAmplimixLayersMask];
    }

    AmUInt32 AmplimixImpl::GetLayerIndex(const AmplimixLayerImpl* layer) const
    {
        return static_cast<AmUInt32>(layer - _layers);
    }

    void AmplimixImpl::ActivateLayer(AmUInt32 layerIndex)
    {
        AmUInt32 activeLayerCount = AMPLIMIX_LOAD_RELAXED(&_activeLayerCount);
        _activeLayerIndices[activeLayerCount++] = layerIndex;
        AMPLIMIX_STORE_RELAXED(&_activeLayerCount, activeLayerCount);
    }

    void AmplimixImpl::DeactivateLayer(AmUInt32 layerIndex)
    {
        AmUInt32 activeLayerCount = AMPLIMIX_LOAD_RELAXED(&_activeLayerCount);
        for (AmUInt32 i = 0; i < activeLayerCount; ++i)
        {
            if (_activeLayerIndices[i] == layerIndex)
            {
                // Swap with last element for O(1) removal
                _activeLayerIndices[i] = _activeLayerIndices[--activeLayerCount];
                AMPLIMIX_STORE_RELAXED(&_activeLayerCount, activeLayerCount);
                return;
            }
        }
    }

    bool AmplimixImpl::ShouldMix(AmplimixLayerImpl* layer)
    {
        // Acquire pairs with the release in StartVoice(): voice, snd and pipeline are visible once the slot is Live.
        if (layer->slot.load(std::memory_order_acquire) != eLayerSlot::Live || layer->voice == nullptr)
            return false;

        // A finished voice waits for the game thread to release it; nothing left to render.
        return layer->voice->GetState() != eVoiceState::Finished;
    }

    void AmplimixImpl::LockAudioMutex()
    {
        _audioThreadMutex.lock();
        tl_insideAudioMutex = true;
    }

    void AmplimixImpl::UnlockAudioMutex()
    {
        AMPLITUDE_ASSERT(IsInsideThreadMutex());
        tl_insideAudioMutex = false;
        _audioThreadMutex.unlock();
    }

    bool AmplimixImpl::Wait(const std::chrono::milliseconds timeout)
    {
        const auto deadline = std::chrono::steady_clock::now() + timeout;

        while (_isMixing.load(std::memory_order_acquire))
        {
            if (std::chrono::steady_clock::now() >= deadline)
            {
                amLogWarning("Amplimix::Wait timed out - forcing continue");
                return false;
            }

            std::this_thread::sleep_for(std::chrono::microseconds(50));
        }

        return true;
    }

#ifdef AM_TESTING
    void AmplimixImpl::SetMixInProgressForTesting(const bool inProgress)
    {
        _isMixing.store(inProgress, std::memory_order_release);
    }

    AmplimixImpl::StreamDiagnostics AmplimixImpl::GetStreamDiagnosticsForTesting()
    {
        std::lock_guard streamLock(_streamMutex);

        StreamDiagnostics diagnostics;
        diagnostics.streamedLayers = static_cast<AmUInt32>(_streamedLayers.size());
        for (const auto& lay : _layers)
        {
            if (lay.streaming == nullptr || lay.slot.load(std::memory_order_acquire) != eLayerSlot::Live)
                continue;

            diagnostics.swapPosted |= lay.swapPosted;
            diagnostics.hasPending |= lay.pendingStream != nullptr;
            diagnostics.hasQueuedSeek |= lay.hasQueuedSeek;
            diagnostics.swapsPosted += lay.swapsPosted;
            diagnostics.swapsAdopted += lay.swapsAdopted;
            diagnostics.swapsDropped += lay.swapsDropped;
            diagnostics.pendingInstanceAttaches += static_cast<AmUInt32>(lay.pendingAttaches.size());
            diagnostics.instanceStreams += static_cast<AmUInt32>(lay.instanceEntries.size());
            diagnostics.retiringInstanceStreams += static_cast<AmUInt32>(lay.retiringInstances.size());
        }

        return diagnostics;
    }
#endif

    AmplimixLayerImpl::~AmplimixLayerImpl()
    {
        Destroy();
    }

    void AmplimixLayerImpl::Destroy()
    {
        // Runs on the game thread once the audio thread detached the layer (AmplimixImpl::TryDestroyLayer), or from
        // Deinit() when no mix can run: the audio thread never reads the layer while it is torn down.
        if (voice != nullptr)
        {
            ampooldelete(eMemoryPoolKind_Amplimix, Voice, voice);
            voice = nullptr;
        }

        fadeOutCurve = nullptr;

        // The audio thread no longer reads the layer: every stream it still holds is retired, exactly once. The streaming
        // thread outlives the layers (it is stopped before the mixer deinitializes, and frees at once when stopped).
        if (streaming != nullptr)
        {
            for (StreamSource* source : heldStreams)
                streaming->Retire(source);

            for (StreamSource* source : instanceSources)
                streaming->Retire(source);
        }

        heldStreams.clear();
        instanceSources.clear();
        pendingAttaches.clear();
        instanceEntries.clear();
        retiringInstances.clear();
        streaming = nullptr;
        stream = nullptr;
        pendingStream = nullptr;
        swapPosted = false;
        swapsPosted = swapsAdopted = swapsDropped = 0;
        hasQueuedSeek = false;
        activationPending = false;
        stopRequested = false;

        pipeline = nullptr;
        instancePipelines = nullptr;
        instanceStreams = nullptr;
        instancePipelineCount.store(0, std::memory_order_relaxed);
        pipelineEntries.clear();
        scene = nullptr;
        sceneBuffer = nullptr;

        if (snd != nullptr)
        {
            snd->sound.reset();
            snd = nullptr;
        }

        _chunkPool.Reset();
        destroyPending.store(false, std::memory_order_relaxed);
        detached.store(false, std::memory_order_relaxed);
        voiceState.store(eVoiceState::Idle, std::memory_order_relaxed);

        slot.store(eLayerSlot::Free, std::memory_order_release);
    }

    void AmplimixLayerImpl::ResetPipeline()
    {
        // Check if pipeline is valid before resetting
        // The pipeline can be nullptr if the sound is being destroyed on another thread
        if (pipeline != nullptr)
            pipeline->Reset();
    }

    AmUInt32 AmplimixLayerImpl::GetId() const
    {
        return id;
    }

    AmUInt64 AmplimixLayerImpl::GetStartPosition() const
    {
        return start;
    }

    AmUInt64 AmplimixLayerImpl::GetEndPosition() const
    {
        return end;
    }

    AmUInt64 AmplimixLayerImpl::GetCurrentPosition() const
    {
        return voice != nullptr ? voice->GetPublishedPosition() : start;
    }

    AmReal32 AmplimixLayerImpl::GetGain() const
    {
        return AMPLIMIX_LOAD_RELAXED(&gain);
    }

    AmReal32 AmplimixLayerImpl::GetPitch() const
    {
        return AMPLIMIX_LOAD_RELAXED(&pitch);
    }

    AmReal32 AmplimixLayerImpl::GetObstruction() const
    {
        if (processingInstance)
        {
            // Separate mode: an instance with a value of its own is obstructed by it only.
            if (currentInstanceIndex < instanceData.size() && instanceData[currentInstanceIndex].hasObstruction)
                return instanceData[currentInstanceIndex].obstruction;
        }
        else if (hasBlendedObstruction)
        {
            return blendedObstruction;
        }

        return AMPLIMIX_LOAD_RELAXED(&obstruction);
    }

    AmReal32 AmplimixLayerImpl::GetOcclusion() const
    {
        if (processingInstance)
        {
            // Separate mode: an instance with a value of its own is occluded by it only.
            if (currentInstanceIndex < instanceData.size() && instanceData[currentInstanceIndex].hasOcclusion)
                return instanceData[currentInstanceIndex].occlusion;
        }
        else if (hasBlendedOcclusion)
        {
            return blendedOcclusion;
        }

        return AMPLIMIX_LOAD_RELAXED(&occlusion);
    }

    AmReal32 AmplimixLayerImpl::GetPlaySpeed() const
    {
        return currentSpeed;
    }

    AmVector3 AmplimixLayerImpl::GetLocation() const
    {
        if (processingInstance && currentInstanceIndex < instanceData.size())
            return instanceData[currentInstanceIndex].location;

        return scene != nullptr ? scene->location : kVector3Zero;
    }

    namespace
    {
        // Built at load, so the audio thread neither constructs it nor takes a function-local static's guard.
        const Orientation kZeroOrientation = Orientation::Zero();

        const Orientation& GetFollowedOrientation(const AmplimixLayer& layer)
        {
            const Entity entity = layer.GetEntity();
            return entity.Valid() ? entity.GetOrientation() : kZeroOrientation;
        }
    } // namespace

    const Orientation& AmplimixLayerImpl::GetOrientation() const
    {
        if (processingInstance && currentInstanceIndex < instanceData.size() && instanceData[currentInstanceIndex].hasOrientation)
            return instanceData[currentInstanceIndex].orientation;

        return GetFollowedOrientation(*this);
    }

    // The handles below name the copies of the scene. Handles are never const, but nothing writes through these.
    Entity AmplimixLayerImpl::GetEntity() const
    {
        return scene != nullptr ? Entity(const_cast<EntityInternalState*>(&scene->entity)) : Entity();
    }

    Listener AmplimixLayerImpl::GetListener() const
    {
        return scene != nullptr ? Listener(const_cast<ListenerInternalState*>(&scene->listener)) : Listener();
    }

    Room AmplimixLayerImpl::GetSceneRoom(AmUInt32 index) const
    {
        return index != LayerScene::kNoRoom ? Room(const_cast<RoomInternalState*>(&scene->rooms[index].state)) : Room();
    }

    AmUInt32 AmplimixLayerImpl::GetCurrentRoomIndex() const
    {
        if (scene == nullptr)
            return LayerScene::kNoRoom;

        return processingInstance && currentInstanceIndex < scene->instanceRooms.size() ? scene->instanceRooms[currentInstanceIndex]
                                                                                        : scene->channelRoom;
    }

    Room AmplimixLayerImpl::GetRoom() const
    {
        return GetSceneRoom(GetCurrentRoomIndex());
    }

    AmReal32 AmplimixLayerImpl::GetRoomGain() const
    {
        const AmUInt32 index = GetCurrentRoomIndex();
        return index != LayerScene::kNoRoom ? scene->rooms[index].gain : 0.0f;
    }

    Channel AmplimixLayerImpl::GetChannel() const
    {
        if (snd == nullptr || snd->sound == nullptr)
            return Channel(nullptr);

        return snd->sound->GetChannel();
    }

    Bus AmplimixLayerImpl::GetBus() const
    {
        if (snd == nullptr || snd->sound == nullptr)
            return Bus(nullptr);

        return amEngine->FindBus(snd->sound->GetSettings().m_busID);
    }

    std::span<const AmTagID> AmplimixLayerImpl::GetTags() const
    {
        if (snd == nullptr || snd->sound == nullptr)
            return {};

        return TagSetSpan(snd->sound->GetSettings().m_tags);
    }

    bool AmplimixLayerImpl::HasTag(AmTagID tag) const
    {
        if (snd == nullptr || snd->sound == nullptr)
            return false;

        return TagSetContains(snd->sound->GetSettings().m_tags, tag);
    }

    SoundFormat AmplimixLayerImpl::GetSoundFormat() const
    {
        if (snd == nullptr || snd->sound == nullptr)
            return SoundFormat();

        return snd->format;
    }

    eSpatialization AmplimixLayerImpl::GetSpatialization() const
    {
        if (snd == nullptr || snd->sound == nullptr)
            return eSpatialization_None;

        return static_cast<eSpatialization>(snd->sound->GetSettings().m_spatialization);
    }

    bool AmplimixLayerImpl::IsLoopEnabled() const
    {
        if (snd == nullptr || snd->sound == nullptr)
            return false;

        return snd->sound->GetSettings().m_loop;
    }

    bool AmplimixLayerImpl::IsStreamEnabled() const
    {
        if (snd == nullptr || snd->sound == nullptr)
            return false;

        return snd->sound->GetSound()->IsStream();
    }

    const Sound* AmplimixLayerImpl::GetSound() const
    {
        if (snd == nullptr || snd->sound == nullptr)
            return nullptr;

        return snd->sound->GetSound();
    }

    const std::shared_ptr<EffectInstance> AmplimixLayerImpl::GetEffect() const
    {
        if (snd == nullptr || snd->sound == nullptr)
            return nullptr;

        return snd->sound->GetEffect();
    }

    const Attenuation* AmplimixLayerImpl::GetAttenuation() const
    {
        if (snd == nullptr || snd->sound == nullptr)
            return nullptr;

        return snd->sound->GetSettings().m_attenuation;
    }

    AmUInt32 AmplimixLayerImpl::GetSampleRate() const
    {
        if (snd == nullptr || snd->sound == nullptr || voice == nullptr)
            return 0;

        // The voice already resampled the sound: the pipeline always processes audio at the output rate.
        return static_cast<AmUInt32>(voice->GetOutputRate());
    }

    bool AmplimixLayerImpl::IsMultiPosition() const
    {
        // While one instance is processed on its own, the layer is not a multi-position source.
        return !processingInstance && instancingEnabled && !instanceData.empty();
    }

    eChannelInstanceMode AmplimixLayerImpl::GetInstancingMode() const
    {
        return instancingMode;
    }

    AmSize AmplimixLayerImpl::GetInstanceCount() const
    {
        return instanceData.size();
    }

    AmVector3 AmplimixLayerImpl::GetInstanceLocation(AmSize index) const
    {
        if (index >= instanceData.size())
            return kVector3Zero;

        return instanceData[index].location;
    }

    bool AmplimixLayerImpl::HasInstanceOrientation(AmSize index) const
    {
        return index < instanceData.size() && instanceData[index].hasOrientation;
    }

    const Orientation& AmplimixLayerImpl::GetInstanceOrientation(AmSize index) const
    {
        if (index < instanceData.size() && instanceData[index].hasOrientation)
            return instanceData[index].orientation;

        return GetFollowedOrientation(*this);
    }

    Room AmplimixLayerImpl::GetInstanceRoom(AmSize index) const
    {
        return scene != nullptr && index < scene->instanceRooms.size() ? GetSceneRoom(scene->instanceRooms[index]) : Room();
    }

    AmReal32 AmplimixLayerImpl::GetInstanceWeight(AmSize index) const
    {
        if (index >= instanceData.size())
            return 1.0f;

        return instanceData[index].weight;
    }

    AmReal32 AmplimixLayerImpl::GetInstanceGain(AmSize index) const
    {
        if (index >= instanceData.size())
            return 1.0f;

        return instanceData[index].computedGain;
    }

    AmReal32 AmplimixLayerImpl::GetInstanceAttenuationGain(AmSize index) const
    {
        if (index >= instanceData.size())
            return 1.0f;

        return instanceData[index].attenuationGain;
    }

    bool AmplimixLayerImpl::IsSharingPipelineAcrossInstances() const
    {
        return processingInstance && sharedInstancePipeline;
    }

    void AmplimixLayerImpl::UpdateBlendedInstanceValues()
    {
        hasBlendedObstruction = false;
        hasBlendedOcclusion = false;

        // Separate-mode instances are processed one by one, with their own values.
        if (instanceData.empty() || GetInstancingMode() != eChannelInstanceMode_Blended)
            return;

        const Listener listener = GetListener();
        const Attenuation* attenuation = GetAttenuation();

        // The audible gain of an instance, as the blended attenuation computes it, evaluated once for the obstruction
        // and occlusion blends and for the attenuation node. Without attenuation, or without a listener, every
        // instance counts with its weight alone.
        const bool attenuated = attenuation != nullptr && listener.Valid();
        for (auto& instance : instanceData)
        {
            instance.attenuationGain = attenuated
                ? ComputeInstanceGain(*attenuation, listener, instance.location, instance.hasOrientation ? &instance.orientation : nullptr)
                : 1.0f;
        }

        const auto gain = [](const InstanceData& instance) -> AmReal32
        {
            return instance.attenuationGain;
        };

        hasBlendedObstruction = BlendInstanceValues(
            instanceData, AMPLIMIX_LOAD_RELAXED(&obstruction), &InstanceData::obstruction, &InstanceData::hasObstruction, gain,
            blendedObstruction);

        hasBlendedOcclusion = BlendInstanceValues(
            instanceData, AMPLIMIX_LOAD_RELAXED(&occlusion), &InstanceData::occlusion, &InstanceData::hasOcclusion, gain, blendedOcclusion);
    }

    void AmplimixLayerImpl::UpdateScene()
    {
        previousInstanceData.clear();
        previousInstanceData.swap(instanceData);

        instancingEnabled = false;
        instancingMode = eChannelInstanceMode_Blended;
        cursorSlots = nullptr;
        hasBlendedObstruction = false;
        hasBlendedOcclusion = false;

        // Unchanged until the next call, however many scenes the game thread publishes meanwhile.
        scene = &sceneBuffer->scenes.Read();
        if (scene->instances == nullptr)
            return;

        const ChannelInstanceSnapshot& snapshot = *scene->instances;

        instancingEnabled = snapshot.instancingEnabled;
        instancingMode = snapshot.instancingMode;
        cursorSlots = snapshot.cursorSlots;

        if (!snapshot.instancingEnabled)
            return;

        instanceData.assign(snapshot.instances.begin(), snapshot.instances.end());

        // Only separate mode plays instances from a cursor of their own.
        if (instancingMode == eChannelInstanceMode_Separate)
            CarryOverInstanceCursors(previousInstanceData, instanceData);

        UpdateBlendedInstanceValues();
    }
} // namespace SparkyStudios::Audio::Amplitude
