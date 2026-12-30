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

#ifndef _AM_IMPLEMENTATION_CORE_ENGINE_INTERNAL_STATE_H
#define _AM_IMPLEMENTATION_CORE_ENGINE_INTERNAL_STATE_H

#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>

#include <SparkyStudios/Audio/Amplitude/Amplitude.h>

#include <Core/EntityInternalState.h>
#include <Core/EnvironmentInternalState.h>
#include <Core/ListenerInternalState.h>
#include <Core/Playback/BusInternalState.h>
#include <Core/Playback/ChannelInternalState.h>
#include <Core/RoomInternalState.h>
#include <Core/TagRegistry.h>

#include <Ambisonics/BinauralDecodingFilters.h>
#include <Ambisonics/SpeakerDecodingMatrix.h>
#include <Core/Event.h>
#include <HRTF/HRIRSphere.h>
#include <Mixer/Amplimix.h>
#include <Mixer/Pipeline.h>
#include <Mixer/Streaming/StreamingThread.h>
#include <Sound/Attenuation.h>
#include <Sound/Collection.h>
#include <Sound/Effect.h>
#include <Sound/Rtpc.h>
#include <Sound/Sound.h>
#include <Sound/Switch.h>
#include <Sound/SwitchContainer.h>

#include <Utils/intrusive_list.h>

#include "engine_config_definition_generated.h"

namespace SparkyStudios::Audio::Amplitude
{
    struct EngineConfigDefinition;
    struct BusDefinitionList;
    struct SoundBankDefinition;

    typedef std::map<AmOsString, AmEffectID> EffectIdMap;
    typedef std::map<AmOsString, AmRtpcID> RtpcIdMap;
    typedef std::map<AmOsString, AmSwitchID> SwitchIdMap;
    typedef std::map<AmOsString, AmAttenuationID> AttenuationIdMap;
    typedef std::map<AmOsString, AmCollectionID> CollectionIdMap;
    typedef std::map<AmOsString, AmSwitchContainerID> SwitchContainerIdMap;
    typedef std::map<AmOsString, AmSoundID> SoundIdMap;
    typedef std::map<AmOsString, AmEventID> EventIdMap;
    typedef std::map<AmOsString, AmBankID> SoundBankIdMap;

    typedef std::unordered_map<AmSwitchContainerID, AmUniquePtr<SwitchContainerImpl, eMemoryPoolKind_Engine>> SwitchContainerMap;

    typedef std::unordered_map<AmCollectionID, AmUniquePtr<CollectionImpl, eMemoryPoolKind_Engine>> CollectionMap;

    typedef std::unordered_map<AmSoundID, AmUniquePtr<SoundImpl, eMemoryPoolKind_Engine>> SoundMap;

    typedef std::unordered_map<AmAttenuationID, AmUniquePtr<AttenuationImpl, eMemoryPoolKind_Engine>> AttenuationMap;

    typedef std::unordered_map<AmSwitchID, AmUniquePtr<SwitchImpl, eMemoryPoolKind_Engine>> SwitchMap;

    typedef std::unordered_map<AmRtpcID, std::shared_ptr<RtpcImpl>> RtpcMap;

    typedef std::unordered_map<AmEffectID, AmUniquePtr<EffectImpl, eMemoryPoolKind_Engine>> EffectMap;

    typedef std::unordered_map<AmEventID, AmUniquePtr<EventImpl, eMemoryPoolKind_Engine>> EventMap;

    typedef std::unordered_map<AmBankID, AmUniquePtr<SoundBank, eMemoryPoolKind_Engine>> SoundBankMap;

    typedef std::vector<std::shared_ptr<EventInstanceImpl>> EventInstanceVector;

    typedef std::vector<ChannelInternalState> ChannelStateVector;

    typedef fplutil::intrusive_list<ChannelInternalState> PriorityList;

    typedef fplutil::intrusive_list<ChannelInternalState> FreeList;

    typedef std::vector<EntityInternalState> EntityStateVector;
    typedef fplutil::intrusive_list<EntityInternalState> EntityList;

    typedef std::vector<ListenerInternalState> ListenerStateVector;
    typedef fplutil::intrusive_list<ListenerInternalState> ListenerList;

    typedef std::vector<EnvironmentInternalState> EnvironmentStateVector;
    typedef fplutil::intrusive_list<EnvironmentInternalState> EnvironmentList;

    typedef std::vector<RoomInternalState> RoomStateVector;
    typedef fplutil::intrusive_list<RoomInternalState> RoomList;

    struct ListenerCache
    {
        std::unordered_map<AmSize, ListenerInternalState*> cache;

        AM_INLINE void Clear()
        {
            cache.clear();
        }
    };

    struct ObstructionOcclusionState
    {
        Curve lpf;
        Curve gain;

        AM_INLINE void Init(const ObstructionOcclusionConfig* config)
        {
            lpf = Curve();
            lpf.Initialize(config->lpf_curve());

            gain = Curve();
            gain.Initialize(config->gain_curve());
        }
    };

    struct EngineInternalState
    {
        explicit EngineInternalState()
            : mixer(1.0f)
            , streaming(nullptr)
            , buses_source()
            , buses()
            , master_bus(nullptr)
            , master_gain(1.0f)
            , mute(true)
            , paused(true)
            , stopping(false)
            , channelPriorityDirty(true)
            , rtpc_map()
            , rtpc_id_map()
            , switch_map()
            , switch_id_map()
            , attenuation_map()
            , attenuation_id_map()
            , effect_map()
            , effect_id_map()
            , sound_map()
            , sound_id_map()
            , collection_map()
            , collection_id_map()
            , switch_container_map()
            , switch_container_id_map()
            , event_map()
            , event_id_map()
            , running_events()
            , sound_bank_id_map()
            , sound_bank_map()
            , pipeline()
            , pipeline_source()
            , channel_state_memory()
            , playing_channel_list(&ChannelInternalState::priority_node)
            , real_channel_free_list(&ChannelInternalState::free_node)
            , virtual_channel_free_list(&ChannelInternalState::free_node)
            , listener_list(&ListenerInternalState::node)
            , listener_state_memory()
            , listener_state_free_list()
            , entity_list(&EntityInternalState::node)
            , entity_state_memory()
            , entity_state_free_list()
            , environment_list(&EnvironmentInternalState::node)
            , environment_state_memory()
            , environment_state_free_list()
            , room_list(&RoomInternalState::node)
            , room_state_memory()
            , room_state_free_list()
            , current_frame(0)
            , total_time(0.0)
            , listener_fetch_mode(eListenerFetchMode_None)
            , sound_speed(343.0)
            , doppler_factor(1.0)
            , obstruction_config()
            , occlusion_config()
            , track_environments(false)
            , track_rooms(false)
            , samples_per_stream(512)
            , panning_mode(ePanningMode_Stereo)
            , hrir_sampling_mode(eHRIRSphereSamplingMode_NearestNeighbor)
            , hrir_sphere(nullptr)
            , binaural_filters(nullptr)
            , resampler("default")
            , version(nullptr)
        {}

        AmplimixImpl mixer;

        // Decodes streamed sounds ahead of their readers. Declared after the mixer so it is destroyed before it.
        AmUniquePtr<StreamingThread, eMemoryPoolKind_Engine> streaming;

        // Hold the audio buses definition file contents.
        AmString buses_source;

        // The state of the buses.
        std::vector<std::shared_ptr<BusInternalState>> buses;

        // The master bus, cached to prevent needless lookups.
        std::shared_ptr<BusInternalState> master_bus;

        // Written on the game thread only; read on the audio callback thread. Do not write these from the audio thread.

        // The gain applied to all buses.
        std::atomic<AmReal32> master_gain;

        // If true, the master gain is ignored and all channels have a gain of 0.
        std::atomic<bool> mute;

        // If true, the entire audio engine has paused all playback.
        std::atomic<bool> paused;

        // If true, the engine is in the process of shutting down.
        std::atomic<bool> stopping;

        // If true, the engine is fully initialized and ready to start playback.
        bool initialized;

        // If true, channel priorities need to be re-sorted this frame.
        bool channelPriorityDirty;

        // Cache listener lookup results per frame.
        ListenerCache listenerCache;

        // A map of RTPC ids to Rtpc (declared before sounds that reference them). Shared with the values that follow an
        // RTPC: it stays here, and under the control of the game, until its banks are unloaded and no value follows it.
        RtpcMap rtpc_map;
        RtpcIdMap rtpc_id_map;

        // A map of switch ids to Switch (declared before sounds that reference them)
        SwitchMap switch_map;
        SwitchIdMap switch_id_map;

        // A map of attenuation ids to Attenuation (declared before sounds that reference them)
        AttenuationMap attenuation_map;
        AttenuationIdMap attenuation_id_map;

        // A map of effect ids to Effect (declared before sounds that reference them)
        EffectMap effect_map;
        EffectIdMap effect_id_map;

        // A map of sound names to SoundCollections.
        SoundMap sound_map;
        SoundIdMap sound_id_map;

        CollectionMap collection_map;
        CollectionIdMap collection_id_map;

        SwitchContainerMap switch_container_map;
        SwitchContainerIdMap switch_container_id_map;

        EventMap event_map;
        EventIdMap event_id_map;

        // The registry of sound tags.
        TagRegistry tag_registry;

        EventInstanceVector running_events;

        SoundBankIdMap sound_bank_id_map;
        SoundBankMap sound_bank_map;

        // Hold the pipelines.
        PipelineImpl pipeline;

        // Hold the audio buses definition file contents.
        AmString pipeline_source;

        // The pre-allocated pool of all ChannelInternalState objects
        ChannelStateVector channel_state_memory;

        // The lists that track currently playing channels and free channels.
        PriorityList playing_channel_list;
        FreeList real_channel_free_list;
        FreeList virtual_channel_free_list;

        // The events of evicted sounds, fired on the next frame.
        std::vector<OwedChannelEvent> owed_channel_events;

        // The starts of the sounds played while the engine was paused and its callback queue full, for the next frame.
        std::vector<std::function<void(AmTime)>> delayed_starts;

        // The list of listeners.
        ListenerList listener_list;
        ListenerStateVector listener_state_memory;
        std::vector<ListenerInternalState*> listener_state_free_list;

        // The list of entities.
        EntityList entity_list;
        EntityStateVector entity_state_memory;
        std::vector<EntityInternalState*> entity_state_free_list;

        // The list of environments.
        EnvironmentList environment_list;
        EnvironmentStateVector environment_state_memory;
        std::vector<EnvironmentInternalState*> environment_state_free_list;

        // The list of rooms.
        RoomList room_list;
        RoomStateVector room_state_memory;
        std::vector<RoomInternalState*> room_state_free_list;

        // Written on the game thread only; read on the audio callback thread. Do not write these from the audio thread.

        // The current frame, i.e. the number of times AdvanceFrame has been called.
        std::atomic<AmUInt64> current_frame;

        // The total elapsed time in milliseconds since the start of the game.
        std::atomic<AmTime> total_time;

        // The way Amplitude should fetch the best listener for an audio source.
        eListenerFetchMode listener_fetch_mode;

        AmReal32 sound_speed;

        AmReal32 doppler_factor;

        ObstructionOcclusionState obstruction_config;

        ObstructionOcclusionState occlusion_config;

        bool track_environments;

        bool track_rooms;

        AmUInt32 samples_per_stream;

        ePanningMode panning_mode;

        eHRIRSphereSamplingMode hrir_sampling_mode;

        std::shared_ptr<HRIRSphereImpl> hrir_sphere;

        /**
         * @brief The binaural decoding filters shared by every voice, built at init in a binaural panning mode.
         */
        std::shared_ptr<const BinauralDecodingFilters> binaural_filters;

        /**
         * @brief AllRAD speaker decoders shared by every voice, keyed by (output layout, ambisonic order).
         */
        std::map<std::pair<AmUInt8, AmUInt32>, std::shared_ptr<const SpeakerDecodingMatrix>> speaker_decoders;

        /**
         * @brief Guards speaker_decoders. Taken from the speaker decoder node's Configure, normally on the game thread; a dimension change
         * can re-run it on the audio thread, where a matrix the node already holds never reaches the cache.
         */
        std::mutex speaker_decoders_mutex;

        AmString resampler;

        const struct AmVersion* version;
    };

    /**
     * @brief Removes all the finished sounds from the playing list.
     * @param state The engine state to update.
     */
    void EraseFinishedSounds(const std::shared_ptr<EngineInternalState>& state);

    // Returns this channel to the appropriate free list based on whether it's
    // backed by a real channel or not.
    void InsertIntoFreeList(const std::shared_ptr<EngineInternalState>& state, ChannelInternalState* channel);

    // Dereference functions decrement an object's ref count and, if it reaches zero,
    // release its sub-references and erase it from the state map. The dependency graph
    // is always acyclic (RTPC/Switch/Attenuation/Effect -> Sound/Collection -> SwitchContainer -> Event)
    // so ReleaseReferences can be called on any object in the graph without risk.
    void DereferenceSound(const std::shared_ptr<EngineInternalState>& state, AmSoundID id);
    void DereferenceCollection(const std::shared_ptr<EngineInternalState>& state, AmCollectionID id);
    void DereferenceSwitchContainer(const std::shared_ptr<EngineInternalState>& state, AmSwitchContainerID id);
    void DereferenceEffect(const std::shared_ptr<EngineInternalState>& state, AmEffectID id);
    void DereferenceAttenuation(const std::shared_ptr<EngineInternalState>& state, AmAttenuationID id);
    void DereferenceSwitch(const std::shared_ptr<EngineInternalState>& state, AmSwitchID id);
    void DereferenceRtpc(const std::shared_ptr<EngineInternalState>& state, AmRtpcID id);
    void DereferenceEvent(const std::shared_ptr<EngineInternalState>& state, AmEventID id);

    // Find a bus with the given ID.
    std::shared_ptr<BusInternalState> FindBusInternalState(const std::shared_ptr<EngineInternalState>& state, AmBusID id);

    // Find a bus with the given name.
    std::shared_ptr<BusInternalState> FindBusInternalState(const std::shared_ptr<EngineInternalState>& state, const AmString& name);

    // Given a playing sound, find where a new sound with the given priority should
    // be inserted into the list.
    PriorityList::iterator FindInsertionPoint(PriorityList* list, const ChannelPriority& priority);

    // Given a playing sound's insertion point and the current priority and free lists,
    // find or allocate a ChannelInternalState for the new sound.
    ChannelInternalState* FindFreeChannelInternalState(
        PriorityList::iterator insertionPoint,
        PriorityList* list,
        FreeList* realChannelFreeList,
        FreeList* virtualChannelFreeList,
        bool paused,
        std::vector<OwedChannelEvent>& owedEvents);

    // Give the free real channels, then the ones of less important sounds, to the virtual channels
    // that need one. The list must be sorted by priority.
    void UpdateRealChannels(PriorityList* priorityList, FreeList* realFreeList, FreeList* virtualFreeList);

    // Given a list of listeners and a location, find which listener is closest.
    // Additionally, return the square of the distance between the closest listener
    // and the location, as well as the given location translated into listener
    // space.  Returns true on success, or false if the list was empty.
    bool BestListener(
        ListenerList::const_iterator* bestListener,
        AmReal32* distanceSquared,
        AmVector3* listenerSpaceLocation,
        const ListenerList& listeners,
        const AmVector3& location);

    bool LoadFile(const std::shared_ptr<File>& file, AmString* dest);

    AmUInt32 GetMaxNumberOfChannels(const EngineConfigDefinition* config);

    struct ChannelPriorityComparator
    {
        bool operator()(const ChannelInternalState& a, const ChannelInternalState& b) const
        {
            return a.Priority() > b.Priority();
        }
    };
} // namespace SparkyStudios::Audio::Amplitude

#endif // _AM_IMPLEMENTATION_CORE_ENGINE_INTERNAL_STATE_H
