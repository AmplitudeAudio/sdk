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

#include <atomic>
#include <utility>

#include <SparkyStudios/Audio/Amplitude/Amplitude.h>

#include <Core/Engine.h>
#include <Core/TagRegistry.h>
#include <Mixer/SoundData.h>
#include <Sound/Sound.h>

#include "sound_definition_generated.h"

namespace SparkyStudios::Audio::Amplitude
{
    static std::atomic<AmObjectID> gLastSoundInstanceID{ 0 };

    void SoundImpl::DestroyInstance(SoundInstance* soundInstance)
    {
        if (soundInstance == nullptr)
            return;

        ampooldelete(eMemoryPoolKind_Amplimix, SoundInstance, soundInstance);
    }

    SoundImpl::SoundImpl()
        : SoundObjectImpl()
        , _loaded(false)
        , _codec(nullptr)
        , _decoder(nullptr)
        , _stream(false)
        , _loop(false)
        , _loopCount(0)
        , _soundData(nullptr)
        , _format()
        , _soundDataRefCounter()
        , _settings()
    {}

    SoundImpl::~SoundImpl()
    {
        if (_decoder != nullptr)
        {
            _decoder->Close();

            _decoder = nullptr;
            _codec = nullptr;
        }

        if (_soundData != nullptr)
        {
            AMPLITUDE_ASSERT(_soundDataRefCounter.GetCount() == 0);

            SoundChunk::DestroyChunk(_soundData);
            _soundData = nullptr;
        }

        m_bus = nullptr;
        m_effect = nullptr;
        m_attenuation = nullptr;

        m_id = kAmInvalidObjectId;
        m_name.clear();

        m_spatialization = eSpatialization_None;
        m_scope = eScope_World;
        m_tags.clear();
    }

    SoundInstance* SoundImpl::CreateInstance()
    {
        AMPLITUDE_ASSERT(m_id != kAmInvalidObjectId);
        return ampoolnew(eMemoryPoolKind_Amplimix, SoundInstance, this, _settings, m_effect);
    }

    SoundInstance* SoundImpl::CreateInstance(const TagSet& tags)
    {
        AMPLITUDE_ASSERT(m_id != kAmInvalidObjectId);

        SoundInstanceSettings settings = _settings;
        settings.m_tags = tags;

        return ampoolnew(eMemoryPoolKind_Amplimix, SoundInstance, this, settings, m_effect);
    }

    SoundInstance* SoundImpl::CreateInstance(const CollectionImpl* collection)
    {
        if (collection == nullptr)
            return CreateInstance();

        AMPLITUDE_ASSERT(m_id != kAmInvalidObjectId);

        auto* sound = ampoolnew(eMemoryPoolKind_Amplimix, SoundInstance, this, collection->_soundSettings.at(m_id), collection->m_effect);
        sound->_collection = collection;

        return sound;
    }

    SoundChunk* SoundImpl::AcquireSoundData()
    {
        if (_stream)
            return nullptr;

        if (_soundDataRefCounter.GetCount() == 0)
        {
            if (_decoder == nullptr)
            {
                amLogError(
                    "Could not load a sound instance. No decoder was initialized. Make sure the codec able to decode the audio file "
                    "at '" AM_OS_CHAR_FMT "' is registered to the engine.",
                    m_filename.c_str());
                return nullptr;
            }

            _soundData = SoundChunk::CreateChunk(_format.GetFramesCount(), _format.GetNumChannels());

            if (_decoder->Load(_soundData->buffer) != _format.GetFramesCount())
            {
                SoundChunk::DestroyChunk(_soundData);
                _soundData = nullptr;

                amLogError("Could not load a sound instance. Unable to read data from the parent sound.");
                return nullptr;
            }
        }

        _soundDataRefCounter.Increment();
        return _soundData;
    }

    void SoundImpl::ReleaseSoundData()
    {
        if (_stream)
            return;

        _soundDataRefCounter.Decrement();

        if (_soundDataRefCounter.GetCount() == 0)
        {
            SoundChunk::DestroyChunk(_soundData);
            _soundData = nullptr;
        }
    }

    AmObjectID SoundImpl::GetId() const
    {
        return AssetImpl::GetId();
    }

    const AmString& SoundImpl::GetName() const
    {
        return AssetImpl::GetName();
    }

    bool SoundImpl::IsStream() const
    {
        return _stream;
    }

    bool SoundImpl::IsLoop() const
    {
        return _loop;
    }

    AmUInt32 SoundImpl::GetLoopCount() const
    {
        return _loopCount;
    }

    void SoundImpl::Load(std::shared_ptr<const FileSystem> loader)
    {
        if (_loaded)
        {
            amLogWarning("Sound is already loaded.");
            return;
        }

        const AmOsString& filename = GetPath();

        if (filename.empty())
        {
            amLogError("Cannot load the sound: the filename is empty.");
            return;
        }

        if (!loader->Exists(filename))
        {
            amLogError("Cannot load the sound: the file '" AM_OS_CHAR_FMT "' does not exist.", filename.c_str());
            return;
        }

        const auto file = loader->OpenFile(filename);

        _codec = Codec::FindForFile(file);
        if (_codec == nullptr)
        {
            amLogError("Cannot load the sound: unable to find codec for '" AM_OS_CHAR_FMT "'.", filename.c_str());
            return;
        }

        _decoder = _codec->CreateDecoder();
        if (!_decoder->Open(file))
        {
            amLogError("Cannot load the sound: unable to initialize a decoder for '" AM_OS_CHAR_FMT "'.", filename.c_str());
            return;
        }

        _format = _decoder->GetFormat();
        _loaded.store(true, std::memory_order_release);
    }

    const RtpcValue& SoundImpl::GetGain() const
    {
        return SoundObjectImpl::GetGain();
    }

    const RtpcValue& SoundImpl::GetNearFieldGain() const
    {
        return _nearFieldGain;
    }

    const RtpcValue& SoundImpl::GetSpread() const
    {
        return _spread;
    }

    const RtpcValue& SoundImpl::GetPitch() const
    {
        return SoundObjectImpl::GetPitch();
    }

    const RtpcValue& SoundImpl::GetPriority() const
    {
        return SoundObjectImpl::GetPriority();
    }

    const Effect* SoundImpl::GetEffect() const
    {
        return SoundObjectImpl::GetEffect();
    }

    const Attenuation* SoundImpl::GetAttenuation() const
    {
        return SoundObjectImpl::GetAttenuation();
    }

    Bus SoundImpl::GetBus() const
    {
        return SoundObjectImpl::GetBus();
    }

    bool SoundImpl::LoadDefinition(const SoundDefinition* definition, std::shared_ptr<EngineInternalState> state)
    {
        if (definition->id() == kAmInvalidObjectId)
        {
            amLogError("Invalid ID for sound.");
            return false;
        }

        const uint64_t busID = definition->bus();
        if (busID == kAmInvalidObjectId)
        {
            amLogError("Sound definition is invalid: no bus ID defined.");
            return false;
        }

        m_bus = FindBusInternalState(state, busID);
        if (!m_bus)
        {
            amLogError("Sound %s specifies an unknown bus ID: " AM_ID_CHAR_FMT ".", definition->name()->c_str(), definition->bus());
            return false;
        }

        const uint64_t effectID = definition->effect();
        if (effectID != kAmInvalidObjectId)
        {
            if (const auto findIt = state->effect_map.find(effectID); findIt != state->effect_map.end())
            {
                m_effect = findIt->second.get();
            }
            else
            {
                amLogError("Sound definition is invalid: invalid effect ID '" AM_ID_CHAR_FMT "'", definition->effect());
                return false;
            }
        }

        const uint64_t attenuationID = definition->attenuation();
        if (attenuationID != kAmInvalidObjectId)
        {
            if (const auto findIt = state->attenuation_map.find(attenuationID); findIt != state->attenuation_map.end())
            {
                m_attenuation = findIt->second.get();
            }
            else
            {
                amLogError("Sound definition is invalid: invalid attenuation ID '" AM_ID_CHAR_FMT "'", definition->attenuation());
                return false;
            }
        }

        m_id = definition->id();
        m_name = definition->name()->str();
        m_spatialization = static_cast<eSpatialization>(definition->spatialization());
        m_scope = static_cast<eScope>(definition->scope());

        if (!LoadTags(definition->tags(), "sound", definition->name()->c_str(), state->tag_registry, m_tags))
            return false;

        auto fs = amEngine->GetFileSystem();

        const SoundLoopConfig* loopConfig = definition->loop();

        _stream = definition->stream();
        _loop = loopConfig != nullptr && loopConfig->enabled();
        _loopCount = loopConfig ? loopConfig->loop_count() : 0;
        m_filename = fs->Join({ AM_OS_STRING("data"), AM_STRING_TO_OS_STRING(definition->path()->str()) });

        RtpcValue::Init(m_gain, definition->gain(), 1);
        RtpcValue::Init(_nearFieldGain, definition->near_field_gain(), 1);
        RtpcValue::Init(_spread, definition->spread(), kAmSpreadNative);
        RtpcValue::Init(m_pitch, definition->pitch(), 1);
        RtpcValue::Init(m_priority, definition->priority(), 1);

        _settings.m_id = m_id;
        _settings.m_kind = SoundKind::Standalone;
        _settings.m_busID = busID;
        _settings.m_effectID = effectID;
        _settings.m_attenuationID = attenuationID;
        _settings.m_spatialization = m_spatialization;
        _settings.m_priority = RtpcValue(m_priority);
        _settings.m_gain = RtpcValue(m_gain);
        _settings.m_nearFieldGain = RtpcValue(_nearFieldGain);
        _settings.m_pitch = RtpcValue(m_pitch);
        _settings.m_loop = _loop;
        _settings.m_loopCount = _loopCount;
        _settings.m_tags = MakeTagSet(GetTags());

        return true;
    }

    const SoundDefinition* SoundImpl::GetDefinition() const
    {
        return GetSoundDefinition(m_source.c_str());
    }

    void SoundImpl::AcquireReferences(std::shared_ptr<EngineInternalState> state)
    {
        AMPLITUDE_ASSERT(m_id != kAmInvalidObjectId);

        if (m_effect)
            m_effect->GetRefCounter()->Increment();

        if (m_attenuation)
            m_attenuation->GetRefCounter()->Increment();
    }

    void SoundImpl::ReleaseReferences(std::shared_ptr<EngineInternalState> state)
    {
        AMPLITUDE_ASSERT(m_id != kAmInvalidObjectId);

        if (m_effect)
            DereferenceEffect(state, m_effect->GetId());

        if (m_attenuation)
            DereferenceAttenuation(state, m_attenuation->GetId());
    }

    const AmOsString& SoundImpl::GetPath() const
    {
        return ResourceImpl::GetPath();
    }

    SoundInstance::SoundInstance(SoundImpl* parent, SoundInstanceSettings settings, const EffectImpl* effect)
        : _userData(nullptr)
        , _channel(nullptr)
        , _parent(parent)
        , _collection(nullptr)
        , _holdsAttenuation(false)
        , _effect(effect)
        , _effectInstance(nullptr)
        , _decoder(nullptr)
        , _settings(std::move(settings))
        , _currentLoopCount(0)
        , _id(gLastSoundInstanceID.fetch_add(1, std::memory_order_relaxed) + 1)
    {
        if (_effect != nullptr)
            _effectInstance = _effect->CreateInstance();

        // Taken before any early return: Destroy() always releases it.
        _parent->GetRefCounter()->Increment();

        if (_parent->_stream)
        {
            const auto filename = _parent->GetPath();

            if (!_parent->IsLoaded())
            {
                amLogError("Cannot stream '" AM_OS_CHAR_FMT "': the sound file is not loaded.", filename.c_str());
                return;
            }

            const auto file = amEngine->GetFileSystem()->OpenFile(filename);
            if (file == nullptr || !file->IsValid())
            {
                amLogError("Cannot load the sound: unable to open '" AM_OS_CHAR_FMT "'.", filename.c_str());
                return;
            }

            _decoder = _parent->_codec->CreateDecoder();
            if (!_decoder->Open(file))
            {
                amLogError("Cannot load the sound: unable to initialize a decoder for '" AM_OS_CHAR_FMT "'.", filename.c_str());
                return;
            }
        }

        if (_settings.m_attenuationID != kAmInvalidObjectId)
        {
            if (const auto state = amEngine->GetState())
            {
                const auto& attenuations = state->attenuation_map;
                if (const auto it = attenuations.find(_settings.m_attenuationID); it != attenuations.end())
                {
                    _settings.m_attenuation = it->second.get();
                    it->second->GetRefCounter()->Increment();
                    _holdsAttenuation = true;
                }
            }
        }
    }

    SoundInstance::~SoundInstance()
    {
        Destroy();
    }

    void SoundInstance::Load()
    {
        AMPLITUDE_ASSERT(Valid());

        if (!_parent->IsLoaded())
        {
            amLogError("Could not load a sound instance. The file of sound '%s' is not loaded.", _parent->GetName().c_str());
            return;
        }

        const AmUInt16 channels = _parent->_format.GetNumChannels();
        const AmUInt64 frames = _parent->_format.GetFramesCount();

        SoundData* data;
        SoundChunk* chunk;

        if (_parent->_stream)
        {
            chunk = SoundChunk::CreateChunk(amEngine->GetSamplesPerStream(), channels);
            data = SoundData::CreateMusic(_parent->_format, chunk, frames, this);
        }
        else
        {
            chunk = _parent->AcquireSoundData();
            if (chunk == nullptr)
                return; // Already logged.

            data = SoundData::CreateSound(_parent->_format, chunk, frames, this);
        }

        if (data == nullptr)
        {
            amLogError("Could not load a sound instance. Unable to read data from the parent sound.");

            if (chunk != nullptr)
            {
                if (_parent->_stream)
                    SoundChunk::DestroyChunk(chunk);
                else
                    _parent->ReleaseSoundData();
            }

            return;
        }

        SetUserData(data);
    }

    const SoundInstanceSettings& SoundInstance::GetSettings() const
    {
        return _settings;
    }

    AmVoidPtr SoundInstance::GetUserData() const
    {
        return _userData;
    }

    void SoundInstance::SetUserData(AmVoidPtr userData)
    {
        _userData = userData;
    }

    std::shared_ptr<Codec::Decoder> SoundInstance::TakeStreamDecoder()
    {
        return std::exchange(_decoder, nullptr);
    }

    std::function<std::shared_ptr<Codec::Decoder>()> SoundInstance::MakeStreamDecoderOpener() const
    {
        AMPLITUDE_ASSERT(Valid());

        if (!_parent->_stream || _parent->_codec == nullptr)
            return {};

        return [codec = _parent->_codec, fileSystem = amEngine->GetFileSystem(),
                filename = _parent->GetPath()]() -> std::shared_ptr<Codec::Decoder>
        {
            const auto file = fileSystem != nullptr ? fileSystem->OpenFile(filename) : nullptr;
            if (file == nullptr || !file->IsValid())
            {
                amLogError("Cannot open a stream decoder: unable to open '" AM_OS_CHAR_FMT "'.", filename.c_str());
                return nullptr;
            }

            auto decoder = codec->CreateDecoder();
            if (decoder == nullptr || !decoder->Open(file))
            {
                if (decoder != nullptr)
                    decoder->Close();

                amLogError("Cannot open a stream decoder: unable to initialize a decoder for '" AM_OS_CHAR_FMT "'.", filename.c_str());
                return nullptr;
            }

            return decoder;
        };
    }

    void SoundInstance::Destroy()
    {
        AMPLITUDE_ASSERT(Valid());

        if (auto* data = static_cast<SoundData*>(std::exchange(_userData, nullptr)); data != nullptr)
        {
            // The data owns this instance: without this, deleting it would delete the instance a second time.
            AM_UNUSED(data->sound.release());

            SoundData::Destroy(data, _parent->_stream);
            _parent->ReleaseSoundData();
        }

        _effectInstance = nullptr;

        if (_parent->_stream && _decoder != nullptr)
            _decoder->Close();

        _decoder = nullptr;

        if (auto state = amEngine->GetState())
        {
            if (std::exchange(_holdsAttenuation, false))
                DereferenceAttenuation(state, _settings.m_attenuationID);

            DereferenceSound(state, _parent->GetId());
        }
        else
            _parent->GetRefCounter()->Decrement();

        _parent = nullptr;
    }

    bool SoundInstance::Valid() const
    {
        return _parent != nullptr;
    }

    Channel SoundInstance::GetChannel() const
    {
        return _channel != nullptr ? Channel(_channel->GetParentChannelState()) : Channel(nullptr);
    }

    void SoundInstance::SetChannel(RealChannel* channel)
    {
        _channel = channel;
    }

    RealChannel* SoundInstance::GetRealChannel() const
    {
        return _channel;
    }

    const Sound* SoundInstance::GetSound() const
    {
        return _parent;
    }

    const CollectionImpl* SoundInstance::GetCollection() const
    {
        return _collection;
    }

    AmUInt32 SoundInstance::GetCurrentLoopCount() const
    {
        return _currentLoopCount;
    }

    void SoundInstance::SetLoopCount(AmUInt32 loopCount)
    {
        _settings.m_loopCount = loopCount;
    }

    const std::shared_ptr<EffectInstance> SoundInstance::GetEffect() const
    {
        return _effectInstance;
    }

    AmObjectID SoundInstance::GetId() const
    {
        return _id;
    }
} // namespace SparkyStudios::Audio::Amplitude
