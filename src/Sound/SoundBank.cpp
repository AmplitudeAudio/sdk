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

#include <SparkyStudios/Audio/Amplitude/IO/Log.h>
#include <SparkyStudios/Audio/Amplitude/Sound/SoundBank.h>

#include <Core/DefinitionVerifier.h>
#include <Core/Engine.h>
#include <Utils/OsString.h>

#include "attenuation_definition_generated.h"
#include "collection_definition_generated.h"
#include "effect_definition_generated.h"
#include "event_definition_generated.h"
#include "rtpc_definition_generated.h"
#include "sound_bank_definition_generated.h"
#include "sound_definition_generated.h"
#include "switch_container_definition_generated.h"
#include "switch_definition_generated.h"

namespace SparkyStudios::Audio::Amplitude
{
    SoundBank::SoundBank()
        : _refCounter()
        , _soundBankDefSource()
        , _name()
        , _id(kAmInvalidObjectId)
    {}

    SoundBank::SoundBank(const std::string& source)
        : SoundBank()
    {
        _soundBankDefSource = source;

        if (!VerifyDefinition<SoundBankDefinition>(_soundBankDefSource.data(), _soundBankDefSource.size()))
            return;

        const SoundBankDefinition* definition = GetSoundBankDefinition();

        _id = definition->id();
        _name = definition->name()->str();
    }

    static bool InitializeSwitchContainer(const AmOsString& filename, const EngineImpl* engine)
    {
        // Find the ID.
        if (SwitchContainerHandle handle = engine->GetSwitchContainerHandleFromFile(filename))
        {
            // We've seen this ID before, update it.
            static_cast<SwitchContainerImpl*>(handle)->GetRefCounter()->Increment();
        }
        else
        {
            auto fs = engine->GetFileSystem();
            const AmOsString& filePath = fs->Join({ AM_OS_STRING("switch_containers"), filename });

            // This is a new switch container, load it and update it.
            auto switch_container = ampoolunique(eMemoryPoolKind_Engine, SwitchContainerImpl);
            if (!switch_container->LoadDefinitionFromPath(filePath, engine->GetState()))
                return false;

            const SwitchContainerDefinition* definition = switch_container->GetDefinition();
            const AmSwitchContainerID id = definition->id();
            if (id == kAmInvalidObjectId)
            {
                amLogError("Cannot load switch container '%s'. Invalid ID.", definition->name()->c_str());
                return false;
            }

            switch_container->AcquireReferences(engine->GetState());
            switch_container->GetRefCounter()->Increment();

            engine->GetState()->switch_container_map[id] = std::move(switch_container);
            engine->GetState()->switch_container_id_map[filename] = id;
        }

        return true;
    }

    static bool InitializeCollection(const AmOsString& filename, const EngineImpl* engine)
    {
        // Find the ID.
        if (CollectionHandle handle = engine->GetCollectionHandleFromFile(filename))
        {
            // We've seen this ID before, update it.
            static_cast<CollectionImpl*>(handle)->GetRefCounter()->Increment();
        }
        else
        {
            auto fs = engine->GetFileSystem();
            const AmOsString& filePath = fs->Join({ AM_OS_STRING("collections"), filename });

            // This is a new collection, load it and update it.
            auto collection = ampoolunique(eMemoryPoolKind_Engine, CollectionImpl);
            if (!collection->LoadDefinitionFromPath(filePath, engine->GetState()))
                return false;

            const CollectionDefinition* definition = collection->GetDefinition();
            const AmCollectionID id = definition->id();
            if (id == kAmInvalidObjectId)
            {
                amLogError("Cannot load collection '%s'. Invalid ID.", definition->name()->c_str());
                return false;
            }

            collection->AcquireReferences(engine->GetState());
            collection->GetRefCounter()->Increment();

            engine->GetState()->collection_map[id] = std::move(collection);
            engine->GetState()->collection_id_map[filename] = id;
        }

        return true;
    }

    static bool InitializeSound(const AmOsString& filename, const EngineImpl* engine, std::vector<SoundImpl*>& pendingSounds)
    {
        // Find the ID
        if (SoundHandle handle = engine->GetSoundHandleFromFile(filename))
        {
            // We've seen this id before, update it
            auto* sound = static_cast<SoundImpl*>(handle);
            sound->GetRefCounter()->Increment();

            // The bank that loaded it may be unloaded before it loads its files.
            pendingSounds.push_back(sound);
        }
        else
        {
            auto fs = engine->GetFileSystem();
            const AmOsString& filePath = fs->Join({ AM_OS_STRING("sounds"), filename });

            // This is a new sound, load it and update it.
            auto sound = ampoolunique(eMemoryPoolKind_Engine, SoundImpl);
            if (!sound->LoadDefinitionFromPath(filePath, engine->GetState()))
                return false;

            const SoundDefinition* definition = sound->GetDefinition();
            const AmSoundID id = definition->id();
            if (id == kAmInvalidObjectId)
            {
                amLogError("Cannot load sound '%s'. Invalid ID.", definition->name()->c_str());
                return false;
            }

            sound->AcquireReferences(engine->GetState());
            sound->GetRefCounter()->Increment();

            pendingSounds.push_back(sound.get());

            engine->GetState()->sound_map[id] = std::move(sound);
            engine->GetState()->sound_id_map[filename] = id;
        }

        return true;
    }

    static bool InitializeEvent(const AmOsString& filename, const EngineImpl* engine)
    {
        // Find the ID.
        if (EventHandle handle = engine->GetEventHandleFromFile(filename))
        {
            // We've seen this ID before, update it.
            static_cast<EventImpl*>(handle)->GetRefCounter()->Increment();
        }
        else
        {
            auto fs = engine->GetFileSystem();
            const AmOsString& filePath = fs->Join({ AM_OS_STRING("events"), filename });

            // This is a new event, load it and update it.
            auto event = ampoolunique(eMemoryPoolKind_Engine, EventImpl);
            if (!event->LoadDefinitionFromPath(filePath, engine->GetState()))
                return false;

            const EventDefinition* definition = event->GetDefinition();
            const AmEventID id = definition->id();
            if (id == kAmInvalidObjectId)
            {
                amLogError("Cannot load event '%s'. Invalid ID.", definition->name()->c_str());
                return false;
            }

            event->AcquireReferences(engine->GetState());
            event->GetRefCounter()->Increment();

            engine->GetState()->event_map[id] = std::move(event);
            engine->GetState()->event_id_map[filename] = id;
        }

        return true;
    }

    static bool InitializeAttenuation(const AmOsString& filename, const EngineImpl* engine)
    {
        // Find the ID.
        if (AttenuationHandle handle = engine->GetAttenuationHandleFromFile(filename))
        {
            // We've seen this ID before, update it.
            static_cast<AttenuationImpl*>(handle)->GetRefCounter()->Increment();
        }
        else
        {
            auto fs = engine->GetFileSystem();
            const AmOsString& filePath = fs->Join({ AM_OS_STRING("attenuators"), filename });

            // This is a new event, load it and update it.
            auto attenuation = ampoolunique(eMemoryPoolKind_Engine, AttenuationImpl);
            if (!attenuation->LoadDefinitionFromPath(filePath, engine->GetState()))
                return false;

            const AttenuationDefinition* definition = attenuation->GetDefinition();
            const AmAttenuationID id = definition->id();
            if (id == kAmInvalidObjectId)
            {
                amLogError("Cannot load attenuation '%s'. Invalid ID.", definition->name()->c_str());
                return false;
            }

            attenuation->AcquireReferences(engine->GetState());
            attenuation->GetRefCounter()->Increment();

            engine->GetState()->attenuation_map[id] = std::move(attenuation);
            engine->GetState()->attenuation_id_map[filename] = id;
        }

        return true;
    }

    static bool InitializeSwitch(const AmOsString& filename, const EngineImpl* engine)
    {
        // Find the ID.
        if (SwitchHandle handle = engine->GetSwitchHandleFromFile(filename))
        {
            // We've seen this ID before, update it.
            static_cast<SwitchImpl*>(handle)->GetRefCounter()->Increment();
        }
        else
        {
            auto fs = engine->GetFileSystem();
            const AmOsString& filePath = fs->Join({ AM_OS_STRING("switches"), filename });

            // This is a new event, load it and update it.
            auto _switch = ampoolunique(eMemoryPoolKind_Engine, SwitchImpl);
            if (!_switch->LoadDefinitionFromPath(filePath, engine->GetState()))
            {
                return false;
            }

            const SwitchDefinition* definition = _switch->GetDefinition();
            const AmSwitchID id = definition->id();
            if (id == kAmInvalidObjectId)
            {
                amLogError("Cannot load switch '%s'. Invalid ID.", definition->name()->c_str());
                return false;
            }

            _switch->AcquireReferences(engine->GetState());
            _switch->GetRefCounter()->Increment();

            engine->GetState()->switch_map[id] = std::move(_switch);
            engine->GetState()->switch_id_map[filename] = id;
        }

        return true;
    }

    static bool InitializeRtpc(const AmOsString& filename, const EngineImpl* engine)
    {
        // Find the ID.
        if (RtpcHandle handle = engine->GetRtpcHandleFromFile(filename))
        {
            // We've seen this ID before, update it.
            static_cast<RtpcImpl*>(handle)->GetRefCounter()->Increment();
        }
        else
        {
            auto fs = engine->GetFileSystem();
            const AmOsString& filePath = fs->Join({ AM_OS_STRING("rtpc"), filename });

            // This is a new rtpc, load it and update it.
            auto rtpc = ampoolshared(eMemoryPoolKind_Engine, RtpcImpl);
            if (!rtpc->LoadDefinitionFromPath(filePath, engine->GetState()))
            {
                return false;
            }

            const RtpcDefinition* definition = rtpc->GetDefinition();
            const AmRtpcID id = definition->id();
            if (id == kAmInvalidObjectId)
            {
                amLogError("Cannot load RTPC '%s'. Invalid ID.", definition->name()->c_str());
                return false;
            }

            rtpc->AcquireReferences(engine->GetState());
            rtpc->GetRefCounter()->Increment();

            engine->GetState()->rtpc_map[id] = std::move(rtpc);
            engine->GetState()->rtpc_id_map[filename] = id;
        }

        return true;
    }

    static bool InitializeEffect(const AmOsString& filename, const EngineImpl* engine)
    {
        // Find the ID.
        if (EffectHandle handle = engine->GetEffectHandleFromFile(filename))
        {
            // We've seen this ID before, update it.
            static_cast<EffectImpl*>(handle)->GetRefCounter()->Increment();
        }
        else
        {
            auto fs = engine->GetFileSystem();
            const AmOsString& filePath = fs->Join({ AM_OS_STRING("effects"), filename });

            // This is a new effect, load it and update it.
            auto effect = ampoolunique(eMemoryPoolKind_Engine, EffectImpl);
            if (!effect->LoadDefinitionFromPath(filePath, engine->GetState()))
            {
                return false;
            }

            const EffectDefinition* definition = effect->GetDefinition();
            const AmEffectID id = definition->id();
            if (id == kAmInvalidObjectId)
            {
                amLogError("Cannot load effect '%s'. Invalid ID.", definition->name()->c_str());
                return false;
            }

            effect->AcquireReferences(engine->GetState());
            effect->GetRefCounter()->Increment();

            engine->GetState()->effect_map[id] = std::move(effect);
            engine->GetState()->effect_id_map[filename] = id;
        }

        return true;
    }

    bool SoundBank::Initialize(const AmOsString& filename, Engine* engine)
    {
        auto fs = engine->GetFileSystem();
        const AmOsString& filePath = fs->Join({ AM_OS_STRING("soundbanks"), filename });

        if (!LoadFile(fs->OpenFile(filePath), &_soundBankDefSource))
            return false;

        return InitializeInternal(engine);
    }

    bool SoundBank::InitializeFromMemoryView(AmConstVoidPtr ptr, AmUInt32 size, Engine* engine)
    {
        if (!ptr)
            return false;

        MemoryFile mf;
        mf.OpenMem(static_cast<AmConstUInt8Buffer>(ptr), size, false, false);
        _soundBankDefSource.assign(size + 1, 0);

        if (const AmUInt32 len = mf.Read(reinterpret_cast<AmUInt8Buffer>(&_soundBankDefSource[0]), mf.Length()); len != size)
            return false;

        return InitializeInternal(engine);
    }

    static bool DeinitializeSwitchContainer(const AmOsString& filename, std::shared_ptr<EngineInternalState> state)
    {
        const auto id_iter = state->switch_container_id_map.find(filename);
        if (id_iter == state->switch_container_id_map.end())
            return false;

        DereferenceSwitchContainer(state, id_iter->second);
        return true;
    }

    static bool DeinitializeCollection(const AmOsString& filename, std::shared_ptr<EngineInternalState> state)
    {
        const auto id_iter = state->collection_id_map.find(filename);
        if (id_iter == state->collection_id_map.end())
            return false;

        DereferenceCollection(state, id_iter->second);
        return true;
    }

    static bool DeinitializeSound(const AmOsString& filename, std::shared_ptr<EngineInternalState> state)
    {
        const auto id_iter = state->sound_id_map.find(filename);
        if (id_iter == state->sound_id_map.end())
            return false;

        DereferenceSound(state, id_iter->second);
        return true;
    }

    static bool DeinitializeEvent(const AmOsString& filename, std::shared_ptr<EngineInternalState> state)
    {
        const auto id_iter = state->event_id_map.find(filename);
        if (id_iter == state->event_id_map.end())
            return false;

        DereferenceEvent(state, id_iter->second);
        return true;
    }

    static bool DeinitializeAttenuation(const AmOsString& filename, std::shared_ptr<EngineInternalState> state)
    {
        const auto id_iter = state->attenuation_id_map.find(filename);
        if (id_iter == state->attenuation_id_map.end())
            return false;

        DereferenceAttenuation(state, id_iter->second);
        return true;
    }

    static bool DeinitializeSwitch(const AmOsString& filename, std::shared_ptr<EngineInternalState> state)
    {
        const auto id_iter = state->switch_id_map.find(filename);
        if (id_iter == state->switch_id_map.end())
            return false;

        DereferenceSwitch(state, id_iter->second);
        return true;
    }

    static bool DeinitializeEffect(const AmOsString& filename, std::shared_ptr<EngineInternalState> state)
    {
        const auto id_iter = state->effect_id_map.find(filename);
        if (id_iter == state->effect_id_map.end())
            return false;

        DereferenceEffect(state, id_iter->second);
        return true;
    }

    static bool DeinitializeRtpc(const AmOsString& filename, std::shared_ptr<EngineInternalState> state)
    {
        const auto id_iter = state->rtpc_id_map.find(filename);
        if (id_iter == state->rtpc_id_map.end())
            return false;

        DereferenceRtpc(state, id_iter->second);
        return true;
    }

    void SoundBank::Deinitialize(Engine* engine)
    {
        auto* engineImpl = static_cast<EngineImpl*>(engine);
        const SoundBankDefinition* definition = GetSoundBankDefinition();

        for (flatbuffers::uoffset_t i = 0; i < definition->events()->size(); ++i)
        {
            const auto* filename = definition->events()->Get(i);
            if (!DeinitializeEvent(ToOsString(filename->string_view()), engineImpl->GetState()))
            {
                amLogError("Error while deinitializing event %s in sound bank.", filename->c_str());
                AMPLITUDE_ASSERT(false);
            }
        }

        for (flatbuffers::uoffset_t i = 0; i < definition->switch_containers()->size(); ++i)
        {
            const auto* filename = definition->switch_containers()->Get(i);
            if (!DeinitializeSwitchContainer(ToOsString(filename->string_view()), engineImpl->GetState()))
            {
                amLogError("Error while deinitializing switch container %s in sound bank.", filename->c_str());
                AMPLITUDE_ASSERT(false);
            }
        }

        for (flatbuffers::uoffset_t i = 0; i < definition->collections()->size(); ++i)
        {
            const auto* filename = definition->collections()->Get(i);
            if (!DeinitializeCollection(ToOsString(filename->string_view()), engineImpl->GetState()))
            {
                amLogError("Error while deinitializing collection %s in sound bank.", filename->c_str());
                AMPLITUDE_ASSERT(false);
            }
        }

        for (flatbuffers::uoffset_t i = 0; i < definition->sounds()->size(); ++i)
        {
            const auto* filename = definition->sounds()->Get(i);
            if (!DeinitializeSound(ToOsString(filename->string_view()), engineImpl->GetState()))
            {
                amLogError("Error while deinitializing sound %s in sound bank.", filename->c_str());
                AMPLITUDE_ASSERT(false);
            }
        }

        for (flatbuffers::uoffset_t i = 0; i < definition->attenuators()->size(); ++i)
        {
            const auto* filename = definition->attenuators()->Get(i);
            if (!DeinitializeAttenuation(ToOsString(filename->string_view()), engineImpl->GetState()))
            {
                amLogError("Error while deinitializing attenuation %s in sound bank.", filename->c_str());
                AMPLITUDE_ASSERT(false);
            }
        }

        for (flatbuffers::uoffset_t i = 0; i < definition->switches()->size(); ++i)
        {
            const auto* filename = definition->switches()->Get(i);
            if (!DeinitializeSwitch(ToOsString(filename->string_view()), engineImpl->GetState()))
            {
                amLogError("Error while deinitializing switch %s in sound bank.", filename->c_str());
                AMPLITUDE_ASSERT(false);
            }
        }

        for (flatbuffers::uoffset_t i = 0; i < definition->effects()->size(); ++i)
        {
            const auto* filename = definition->effects()->Get(i);
            if (!DeinitializeEffect(ToOsString(filename->string_view()), engineImpl->GetState()))
            {
                amLogError("Error while deinitializing effect %s in sound bank.", filename->c_str());
                AMPLITUDE_ASSERT(false);
            }
        }

        for (flatbuffers::uoffset_t i = 0; i < definition->rtpc()->size(); ++i)
        {
            const auto* filename = definition->rtpc()->Get(i);
            if (!DeinitializeRtpc(ToOsString(filename->string_view()), engineImpl->GetState()))
            {
                amLogError("Error while deinitializing RTPC %s in sound bank.", filename->c_str());
                AMPLITUDE_ASSERT(false);
            }
        }
    }

    AmBankID SoundBank::GetId() const
    {
        return _id;
    }

    const std::string& SoundBank::GetName() const
    {
        return _name;
    }

    const SoundBankDefinition* SoundBank::GetSoundBankDefinition() const
    {
        return Amplitude::GetSoundBankDefinition(_soundBankDefSource.c_str());
    }

    RefCounter* SoundBank::GetRefCounter()
    {
        return &_refCounter;
    }

    std::vector<SoundImpl*> SoundBank::TakePendingSounds()
    {
        std::vector<SoundImpl*> sounds = std::exchange(_pendingSoundsToLoad, {});
        std::erase_if(
            sounds,
            [](SoundImpl* sound)
            {
                return !sound->RequestLoad();
            });

        return sounds;
    }

    void SoundBank::LoadSoundFiles(const Engine* engine)
    {
        for (SoundImpl* sound : TakePendingSounds())
            sound->Load(engine->GetFileSystem());
    }

    bool SoundBank::InitializeInternal(Engine* engine)
    {
        if (!VerifyDefinition<SoundBankDefinition>(_soundBankDefSource))
            return false;

        const SoundBankDefinition* definition = GetSoundBankDefinition();

        _id = definition->id();
        _name = definition->name()->str();

        auto* engineImpl = static_cast<EngineImpl*>(engine);

        using Unload = bool (*)(const AmOsString&, std::shared_ptr<EngineInternalState>);
        std::vector<std::pair<Unload, AmOsString>> loaded;

        const auto loadEach = [&](const auto* filenames, auto&& load, Unload unload)
        {
            for (flatbuffers::uoffset_t i = 0; i < filenames->size(); ++i)
            {
                const AmOsString filename = ToOsString(filenames->Get(i)->string_view());
                if (!load(filename))
                {
                    amLogError("Could not load the asset '" AM_OS_CHAR_FMT "' of the sound bank '%s'.", filename.c_str(), _name.c_str());
                    return false;
                }

                loaded.emplace_back(unload, filename);
            }

            return true;
        };

        const auto with = [engineImpl](bool (*load)(const AmOsString&, const EngineImpl*))
        {
            return [engineImpl, load](const AmOsString& filename)
            {
                return load(filename, engineImpl);
            };
        };

        const auto loadSound = [this, engineImpl](const AmOsString& filename)
        {
            return InitializeSound(filename, engineImpl, _pendingSoundsToLoad);
        };

        // Each asset only refers to the ones loaded before it.
        const bool success = loadEach(definition->rtpc(), with(InitializeRtpc), DeinitializeRtpc) &&
            loadEach(definition->effects(), with(InitializeEffect), DeinitializeEffect) &&
            loadEach(definition->switches(), with(InitializeSwitch), DeinitializeSwitch) &&
            loadEach(definition->attenuators(), with(InitializeAttenuation), DeinitializeAttenuation) &&
            loadEach(definition->sounds(), loadSound, DeinitializeSound) &&
            loadEach(definition->collections(), with(InitializeCollection), DeinitializeCollection) &&
            loadEach(definition->switch_containers(), with(InitializeSwitchContainer), DeinitializeSwitchContainer) &&
            loadEach(definition->events(), with(InitializeEvent), DeinitializeEvent);

        if (!success)
        {
            // Nobody will unload a bank that failed to load.
            _pendingSoundsToLoad.clear();

            for (auto it = loaded.rbegin(); it != loaded.rend(); ++it)
                it->first(it->second, engineImpl->GetState());
        }

        return success;
    }
} // namespace SparkyStudios::Audio::Amplitude
