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

#include <SparkyStudios/Audio/Amplitude/Amplitude.h>

#include <Core/EngineInternalState.h>
#include <Sound/Effect.h>

#include "effect_definition_generated.h"

namespace SparkyStudios::Audio::Amplitude
{
    EffectImpl::EffectImpl()
        : _instances()
        , _parameters()
        , _filter(nullptr)
    {}

    EffectImpl::~EffectImpl()
    {
        _instances.clear();

        _filter = nullptr;

        _parameters.clear();
    }

    std::shared_ptr<EffectInstance> EffectImpl::CreateInstance() const
    {
        std::erase_if(
            _instances,
            [](const std::weak_ptr<EffectInstanceImpl>& instance)
            {
                return instance.expired();
            });

        auto effect = ampoolshared(eMemoryPoolKind_Engine, EffectInstanceImpl, this);
        _instances.push_back(effect);

        return effect;
    }

    void EffectImpl::Update([[maybe_unused]] AmTime deltaTime)
    {
        for (const auto& weakInstance : _instances)
            if (const auto instance = weakInstance.lock(); instance != nullptr)
                instance->PostParameters(_parameters);
    }

    bool EffectImpl::LoadDefinition(const EffectDefinition* definition, std::shared_ptr<EngineInternalState> state)
    {
        m_id = definition->id();
        m_name = definition->name()->str();

        _filter = Filter::Find(definition->effect()->str());

        if (_filter == nullptr)
        {
            amLogError("Effect asset %s specifies an invalid effect type: %s.", definition->name()->c_str(), definition->effect()->c_str());
            return false;
        }

        const flatbuffers::uoffset_t paramCount = definition->parameters() ? definition->parameters()->size() : 0;
        _parameters.resize(paramCount);

        for (flatbuffers::uoffset_t i = 0; i < paramCount; ++i)
            _parameters[i].Init(definition->parameters()->Get(i));

        return true;
    }

    const EffectDefinition* EffectImpl::GetDefinition() const
    {
        return GetEffectDefinition(m_source.c_str());
    }

    EffectInstanceImpl::EffectInstanceImpl(const EffectImpl* parent)
        : _filterInstance(parent->_filter->CreateInstance())
        , _postedParameters(parent->_parameters.size())
        , _appliedParameters(parent->_parameters.size())
    {
        PostParameters(parent->_parameters);

        for (AmSize i = 0, l = _appliedParameters.size(); i < l; ++i)
        {
            _appliedParameters[i] = _postedParameters[i].load(std::memory_order_relaxed);
            _filterInstance->SetParameter(static_cast<AmUInt32>(i), _appliedParameters[i]);
        }
    }

    EffectInstanceImpl::~EffectInstanceImpl()
    {
        _filterInstance = nullptr;
    }

    void EffectInstanceImpl::PostParameters(const std::vector<RtpcValue>& parameters)
    {
        for (AmSize i = 0, l = _postedParameters.size(); i < l; ++i)
            _postedParameters[i].store(parameters[i].GetValue(), std::memory_order_relaxed);
    }

    void EffectInstanceImpl::ApplyParameters()
    {
        for (AmSize i = 0, l = _postedParameters.size(); i < l; ++i)
        {
            const AmReal32 value = _postedParameters[i].load(std::memory_order_relaxed);
            if (value == _appliedParameters[i])
                continue;

            _appliedParameters[i] = value;
            _filterInstance->SetParameter(static_cast<AmUInt32>(i), value);
        }
    }

    std::shared_ptr<FilterInstance> EffectInstanceImpl::GetFilter() const
    {
        return _filterInstance;
    }
} // namespace SparkyStudios::Audio::Amplitude
