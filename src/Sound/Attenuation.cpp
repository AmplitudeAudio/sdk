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

#include <SparkyStudios/Audio/Amplitude/Sound/Attenuation.h>

#include <algorithm>

#include <Math/LinearAlgebra.h>
#include <Sound/Attenuation.h>

namespace SparkyStudios::Audio::Amplitude
{
    AttenuationImpl::AttenuationImpl()
        : _maxDistance(0.0f)
        , _shape(nullptr)
        , _gainCurve()
        , _airAbsorptionEnabled(true)
        , _airAbsorptionCoefficients{ 0.0002f, 0.0017f, 0.0182f }
    {}

    AttenuationImpl::~AttenuationImpl()
    {
        _maxDistance = 0.0f;

        _shape = nullptr;
    }

    AmReal32 AttenuationImpl::GetGain(const AmVector3& soundLocation, const Listener& listener) const
    {
        return _shape->GetAttenuationFactor(this, soundLocation, listener);
    }

    AmReal32 AttenuationImpl::GetGain(const Entity& entity, const Listener& listener) const
    {
        return _shape->GetAttenuationFactor(this, entity, listener);
    }

    AmReal32 AttenuationImpl::GetGain(const AmVector3& soundLocation, const Orientation& soundOrientation, const Listener& listener) const
    {
        return _shape->GetAttenuationFactor(this, soundLocation, soundOrientation, listener);
    }

    AmReal32 AttenuationImpl::GetSpreadFactor(AmReal64 distance) const
    {
        if (!_hasSpreadCurve)
            return 1.0f;

        return std::clamp(_spreadCurve.Get(distance), 0.0f, 1.0f);
    }

    AttenuationZone* AttenuationImpl::GetShape() const
    {
        return _shape.get();
    }

    AmReal32 AttenuationImpl::EvaluateAirAbsorption(const AmVector3& soundLocation, const AmVector3& listenerLocation, AmUInt32 band) const
    {
        const AmReal32 distance = Length(Sub(soundLocation, listenerLocation));
        return std::exp(-_airAbsorptionCoefficients[band] * distance);
    }

    bool AttenuationImpl::LoadDefinition(const AttenuationDefinition* definition, std::shared_ptr<EngineInternalState> state)
    {
        m_id = definition->id();
        m_name = definition->name()->str();

        _maxDistance = definition->max_distance();

        _gainCurve.Initialize(definition->gain_curve());

        _hasSpreadCurve = definition->spread_curve() != nullptr;
        _spreadCurve.Initialize(definition->spread_curve());

        _shape.reset(AttenuationZoneImpl::Create(definition->shape()));

        if (const auto* model = definition->air_absorption(); model != nullptr)
        {
            _airAbsorptionEnabled = model->enabled();

            if (_airAbsorptionEnabled)
            {
                _airAbsorptionCoefficients[0] = model->coefficients()->Get(0);
                _airAbsorptionCoefficients[1] = model->coefficients()->Get(1);
                _airAbsorptionCoefficients[2] = model->coefficients()->Get(2);
            }
        }

        return true;
    }

    const AttenuationDefinition* AttenuationImpl::GetDefinition() const
    {
        return GetAttenuationDefinition(m_source.c_str());
    }

    AmReal32 GetSpatializedAttenuationGain(
        const Attenuation& attenuation,
        const eSpatialization spatialization,
        const AmVector3& location,
        const Orientation& orientation,
        const bool hasEntity,
        const Listener& listener)
    {
        if (spatialization == eSpatialization_None)
            return 1.0f;

        if (spatialization == eSpatialization_PositionOrientation || (spatialization == eSpatialization_HRTF && hasEntity))
            return attenuation.GetGain(location, orientation, listener);

        return attenuation.GetGain(location, listener);
    }
} // namespace SparkyStudios::Audio::Amplitude