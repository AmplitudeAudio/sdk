// Copyright (c) 2024-present Sparky Studios. All rights reserved.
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

#ifndef _AM_IMPLEMENTATION_CORE_ENGINE_H
#define _AM_IMPLEMENTATION_CORE_ENGINE_H

#include <SparkyStudios/Audio/Amplitude/Core/Engine.h>
#include <SparkyStudios/Audio/Amplitude/Core/MPSCQueue.h>

#include <Core/EngineInternalState.h>

#include "engine_config_definition_generated.h"

#define amEngine static_cast<EngineImpl*>(SparkyStudios::Audio::Amplitude::Engine::GetInstance())

namespace SparkyStudios::Audio::Amplitude
{
    class EngineImpl final : public Engine
    {
        friend class Engine;

    public:
        /**
         * @brief Construct an uninitialized Engine.
         */
        EngineImpl();

        ~EngineImpl() override;

        /**
         * @brief Initializes the Amplitude engine.
         *
         * @param config A pointer to a loaded EngineConfigDefinition object.
         *
         * @return Whether the engine has been successfully initialized.
         */
        bool Initialize(const EngineConfigDefinition* config);

        [[nodiscard]] const EngineConfigDefinition* GetEngineConfigDefinition() const;

        /**
         * @brief Gets the current state of this Engine.
         *
         * @return The current state of this Engine.
         */
        [[nodiscard]] std::shared_ptr<EngineInternalState> GetState() const;

        /**
         * @brief Gets the shared AllRAD decoder of a layout and order, building and caching it on first use.
         *
         * Called from the speaker decoder node's Configure, which normally runs on the game thread. A dimension change can re-run
         * Configure on the audio thread, where a cache hit for the node's own matrix is skipped entirely.
         *
         * @return The matrix, or nullptr when it cannot be built.
         */
        std::shared_ptr<const SpeakerDecodingMatrix> GetSpeakerDecodingMatrix(AmUInt32 order, const ChannelLayout& layout);

        [[nodiscard]] const struct AmVersion* Version() const override;
        bool Initialize(const AmOsString& configFile) override;
        bool Deinitialize() override;
        [[nodiscard]] bool IsInitialized() const override;
        void SetFileSystem(std::shared_ptr<FileSystem> fs) override;
        [[nodiscard]] std::shared_ptr<const FileSystem> GetFileSystem() const override;
        void StartOpenFileSystem() override;
        bool TryFinalizeOpenFileSystem() override;
        void StartCloseFileSystem() override;
        bool TryFinalizeCloseFileSystem() override;
        void AdvanceFrame(AmTime delta) const override;
        bool OnNextFrame(std::function<void(AmTime delta)> callback) const override;
        void WaitUntilNextFrame() const override;
        void WaitUntilFrames(AmUInt64 frameCount) const override;
        [[nodiscard]] AmTime GetTotalTime() const override;
        [[nodiscard]] AmUInt64 GetAudioClock() const override;
        [[nodiscard]] AmUInt32 GetAudioClockRate() const override;
        bool LoadSoundBank(const AmOsString& filename) override;
        bool LoadSoundBank(const AmOsString& filename, AmBankID& outID) override;
        bool LoadSoundBankFromMemoryView(AmConstVoidPtr ptr, AmSize size) override;
        bool LoadSoundBankFromMemoryView(AmConstVoidPtr ptr, AmSize size, AmBankID& outID) override;
        void UnloadSoundBank(const AmOsString& filename) override;
        void UnloadSoundBank(AmBankID id) override;
        void UnloadSoundBanks() override;
        void EnsureSoundBankLoaded(const AmOsString& filename) override;
        [[nodiscard]] bool HasLoadedSoundBank(const AmOsString& filename) const override;
        [[nodiscard]] bool HasLoadedSoundBank(AmBankID id) const override;
        [[nodiscard]] bool HasLoadedSoundBanks() const override;
        void StartLoadSoundFiles() override;
        bool TryFinalizeLoadSoundFiles() override;
        [[nodiscard]] SwitchContainerHandle GetSwitchContainerHandle(const AmString& name) const override;
        [[nodiscard]] SwitchContainerHandle GetSwitchContainerHandle(AmSwitchContainerID id) const override;
        [[nodiscard]] SwitchContainerHandle GetSwitchContainerHandleFromFile(const AmOsString& filename) const override;
        [[nodiscard]] CollectionHandle GetCollectionHandle(const AmString& name) const override;
        [[nodiscard]] CollectionHandle GetCollectionHandle(AmCollectionID id) const override;
        [[nodiscard]] CollectionHandle GetCollectionHandleFromFile(const AmOsString& filename) const override;
        [[nodiscard]] SoundHandle GetSoundHandle(const AmString& name) const override;
        [[nodiscard]] SoundHandle GetSoundHandle(AmSoundID id) const override;
        [[nodiscard]] SoundHandle GetSoundHandleFromFile(const AmOsString& filename) const override;
        [[nodiscard]] SoundObjectHandle GetSoundObjectHandle(const AmString& name) const override;
        [[nodiscard]] SoundObjectHandle GetSoundObjectHandle(AmSoundID id) const override;
        [[nodiscard]] SoundObjectHandle GetSoundObjectHandleFromFile(const AmOsString& filename) const override;
        [[nodiscard]] EventHandle GetEventHandle(const AmString& name) const override;
        [[nodiscard]] EventHandle GetEventHandle(AmEventID id) const override;
        [[nodiscard]] EventHandle GetEventHandleFromFile(const AmOsString& filename) const override;
        [[nodiscard]] AttenuationHandle GetAttenuationHandle(const AmString& name) const override;
        [[nodiscard]] AttenuationHandle GetAttenuationHandle(AmAttenuationID id) const override;
        [[nodiscard]] AttenuationHandle GetAttenuationHandleFromFile(const AmOsString& filename) const override;
        [[nodiscard]] SwitchHandle GetSwitchHandle(const AmString& name) const override;
        [[nodiscard]] SwitchHandle GetSwitchHandle(AmSwitchID id) const override;
        [[nodiscard]] SwitchHandle GetSwitchHandleFromFile(const AmOsString& filename) const override;
        [[nodiscard]] RtpcHandle GetRtpcHandle(const AmString& name) const override;
        [[nodiscard]] RtpcHandle GetRtpcHandle(AmRtpcID id) const override;
        [[nodiscard]] RtpcHandle GetRtpcHandleFromFile(const AmOsString& filename) const override;
        [[nodiscard]] EffectHandle GetEffectHandle(const AmString& name) const override;
        [[nodiscard]] EffectHandle GetEffectHandle(AmEffectID id) const override;
        [[nodiscard]] EffectHandle GetEffectHandleFromFile(const AmOsString& filename) const override;
        [[nodiscard]] PipelineHandle GetPipelineHandle() const override;
        void SetMasterGain(AmReal32 gain) const override;
        [[nodiscard]] AmReal32 GetMasterGain() const override;
        void SetMute(bool mute) const override;
        [[nodiscard]] bool IsMuted() const override;
        void Pause(bool pause) const override;
        [[nodiscard]] bool IsPaused() const override;
        void SetDefaultListener(const Listener* listener) override;
        void SetDefaultListener(AmListenerID id) override;
        [[nodiscard]] Listener GetDefaultListener() const override;
        [[nodiscard]] Listener AddListener(AmListenerID id) const override;
        [[nodiscard]] Listener GetListener(AmListenerID id) const override;
        void RemoveListener(AmListenerID id) const override;
        void RemoveListener(const Listener* listener) const override;
        [[nodiscard]] Entity AddEntity(AmEntityID id) const override;
        [[nodiscard]] Entity GetEntity(AmEntityID id) const override;
        void RemoveEntity(const Entity* entity) const override;
        void RemoveEntity(AmEntityID id) const override;
        [[nodiscard]] Environment AddEnvironment(AmEnvironmentID id) const override;
        [[nodiscard]] Environment GetEnvironment(AmEnvironmentID id) const override;
        void RemoveEnvironment(const Environment* Environment) const override;
        void RemoveEnvironment(AmEnvironmentID id) const override;
        [[nodiscard]] Room AddRoom(AmRoomID id) const override;
        [[nodiscard]] Room GetRoom(AmRoomID id) const override;
        void RemoveRoom(const Room* room) const override;
        void RemoveRoom(AmRoomID id) const override;
        [[nodiscard]] Bus FindBus(const AmString& name) const override;
        [[nodiscard]] Bus FindBus(AmBusID id) const override;
        [[nodiscard]] Channel Play(SwitchContainerHandle handle) const override;
        [[nodiscard]] Channel Play(SwitchContainerHandle handle, const AmVector3& location) const override;
        [[nodiscard]] Channel Play(SwitchContainerHandle handle, const AmVector3& location, AmReal32 userGain) const override;
        [[nodiscard]] Channel Play(SwitchContainerHandle handle, const Entity& entity) const override;
        [[nodiscard]] Channel Play(SwitchContainerHandle handle, const Entity& entity, AmReal32 userGain) const override;
        [[nodiscard]] Channel Play(CollectionHandle handle) const override;
        [[nodiscard]] Channel Play(CollectionHandle handle, const AmVector3& location) const override;
        [[nodiscard]] Channel Play(CollectionHandle handle, const AmVector3& location, AmReal32 userGain) const override;
        [[nodiscard]] Channel Play(CollectionHandle handle, const Entity& entity) const override;
        [[nodiscard]] Channel Play(CollectionHandle handle, const Entity& entity, AmReal32 userGain) const override;
        [[nodiscard]] Channel Play(SoundHandle handle) const override;
        [[nodiscard]] Channel Play(SoundHandle handle, const AmVector3& location) const override;
        [[nodiscard]] Channel Play(SoundHandle handle, const AmVector3& location, AmReal32 userGain) const override;
        [[nodiscard]] Channel Play(SoundHandle handle, const Entity& entity) const override;
        [[nodiscard]] Channel Play(SoundHandle handle, const Entity& entity, AmReal32 userGain) const override;
        [[nodiscard]] Channel Play(const AmString& name) const override;
        [[nodiscard]] Channel Play(const AmString& name, const AmVector3& location) const override;
        [[nodiscard]] Channel Play(const AmString& name, const AmVector3& location, AmReal32 userGain) const override;
        [[nodiscard]] Channel Play(const AmString& name, const Entity& entity) const override;
        [[nodiscard]] Channel Play(const AmString& name, const Entity& entity, AmReal32 userGain) const override;
        [[nodiscard]] Channel Play(AmObjectID id) const override;
        [[nodiscard]] Channel Play(AmObjectID id, const AmVector3& location) const override;
        [[nodiscard]] Channel Play(AmObjectID id, const AmVector3& location, AmReal32 userGain) const override;
        [[nodiscard]] Channel Play(AmObjectID id, const Entity& entity) const override;
        [[nodiscard]] Channel Play(AmObjectID id, const Entity& entity, AmReal32 userGain) const override;
        void StopAll() const override;
        [[nodiscard]] EventCanceler Trigger(EventHandle handle, const Entity& entity) const override;
        [[nodiscard]] EventCanceler Trigger(const AmString& name, const Entity& entity) const override;
        [[nodiscard]] EventCanceler Trigger(AmEventID id, const Entity& entity) const override;
        void CancelEvents(const Entity& entity) const override;
        void CancelAllEvents() const override;
        void SetSwitchState(SwitchHandle handle, AmObjectID stateId) const override;
        void SetSwitchState(SwitchHandle handle, const AmString& stateName) const override;
        void SetSwitchState(SwitchHandle handle, const SwitchState& state) const override;
        void SetSwitchState(AmSwitchID id, AmObjectID stateId) const override;
        void SetSwitchState(AmSwitchID id, const AmString& stateName) const override;
        void SetSwitchState(AmSwitchID id, const SwitchState& state) const override;
        void SetSwitchState(const AmString& name, AmObjectID stateId) const override;
        void SetSwitchState(const AmString& name, const AmString& stateName) const override;
        void SetSwitchState(const AmString& name, const SwitchState& state) const override;
        void SetRtpcValue(RtpcHandle handle, double value) const override;
        void SetRtpcValue(AmRtpcID id, double value) const override;
        void SetRtpcValue(const AmString& name, double value) const override;
        [[nodiscard]] std::shared_ptr<Driver> GetDriver() const override;
        [[nodiscard]] AmplimixImpl* GetMixer() const override;
        [[nodiscard]] AmUInt64 GetStreamUnderrunCount() const;
        [[nodiscard]] const AmOsString& GetConfigurationPath() const override;
        [[nodiscard]] AmReal32 GetSoundSpeed() const override;
        [[nodiscard]] AmReal32 GetDopplerFactor() const override;
        [[nodiscard]] AmUInt32 GetActiveEntitiesCount() const override;
        [[nodiscard]] AmUInt32 GetActiveListenersCount() const override;
        [[nodiscard]] AmUInt32 GetActiveEnvironmentsCount() const override;
        [[nodiscard]] AmUInt32 GetActiveRoomsCount() const override;
        [[nodiscard]] AmUInt32 GetSamplesPerStream() const override;
        [[nodiscard]] const ChannelLayout& GetOutputLayout() const override;
        [[nodiscard]] bool IsGameTrackingEnvironmentAmounts() const override;
        [[nodiscard]] bool IsGameTrackingRooms() const override;
        [[nodiscard]] AmUInt32 GetMaxListenersCount() const override;
        [[nodiscard]] AmUInt32 GetMaxEntitiesCount() const override;
        [[nodiscard]] AmUInt32 GetMaxEnvironmentsCount() const override;
        [[nodiscard]] AmUInt32 GetMaxRoomsCount() const override;
        [[nodiscard]] const Curve& GetOcclusionCoefficientCurve() const override;
        [[nodiscard]] const Curve& GetOcclusionGainCurve() const override;
        [[nodiscard]] const Curve& GetObstructionCoefficientCurve() const override;
        [[nodiscard]] const Curve& GetObstructionGainCurve() const override;
        [[nodiscard]] ePanningMode GetPanningMode() const override;
        [[nodiscard]] eHRIRSphereSamplingMode GetHRIRSphereSamplingMode() const override;
        [[nodiscard]] std::shared_ptr<const HRIRSphere> GetHRIRSphere() const override;
        [[nodiscard]] const AmString& GetResampler() const override;
        [[nodiscard]] Channel GetChannel(AmChannelID channelID) const override;
        [[nodiscard]] bool IsStopping() const override;

        /**
         * @brief Starts a channel on the next frame, unless it is stopped or paused before.
         *
         * No voice starts while the engine is paused: the next frame is the one after it is resumed.
         *
         * @param[in] channel The channel to start. It must have been given its state id.
         * @param[in] kind What the channel plays, for the error log.
         * @param[in] name The name of the played object, for the error log.
         */
        void StartOnNextFrame(ChannelInternalState* channel, const char* kind, const AmString& name) const;

    private:
        Channel PlayScopedSwitchContainer(
            SwitchContainerHandle handle, const Entity& entity, const AmVector3& location, AmReal32 userGain) const;
        Channel PlayScopedCollection(CollectionHandle handle, const Entity& entity, const AmVector3& location, AmReal32 userGain) const;
        Channel PlayScopedSound(SoundHandle handle, const Entity& entity, const AmVector3& location, AmReal32 userGain) const;

        /// Waits for the sound files being loaded: they are loaded into sounds which are about to be released.
        void WaitForSoundFiles();

        static std::mutex _instanceMutex;

        // The list of paths in which search for plugins.
        static std::set<AmOsString> _pluginSearchPaths;

        mutable std::recursive_mutex _frameThreadMutex;
        mutable std::recursive_mutex _updateMutex;

        // The list of pending next frame callbacks.
        mutable MPSCQueue<std::function<void(AmTime)>, 1024> _nextFrameCallbacks;

        // The path to the config file.
        AmOsString _configFilePath;

        // Hold the engine config file contents.
        AmString _configSrc;

        // The current state of the engine.
        std::shared_ptr<EngineInternalState> _state;

        // The default audio listener.
        ListenerInternalState* _defaultListener;

        // The file loader implementation.
        std::shared_ptr<FileSystem> _fs;

        // The audio driver used by the engine.
        std::shared_ptr<Driver> _audioDriver;

        // The thread pool used to load audio files.
        AmUniquePtr<Thread::Pool, eMemoryPoolKind_Engine> _soundLoaderThreadPool;
    };
} // namespace SparkyStudios::Audio::Amplitude

#endif // _AM_IMPLEMENTATION_CORE_ENGINE_H
