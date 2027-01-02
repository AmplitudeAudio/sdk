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

#ifndef _AM_IMPLEMENTATION_SOUND_ATTENUATION_SHAPES_H
#define _AM_IMPLEMENTATION_SOUND_ATTENUATION_SHAPES_H

#include <SparkyStudios/Audio/Amplitude/Core/Common.h>

#include <SparkyStudios/Audio/Amplitude/Core/Entity.h>
#include <SparkyStudios/Audio/Amplitude/Core/Listener.h>

#include <SparkyStudios/Audio/Amplitude/Math/Shape.h>

#include <SparkyStudios/Audio/Amplitude/Sound/Attenuation.h>

#include <Sound/Attenuation.h>

namespace SparkyStudios::Audio::Amplitude
{
    class ConeAttenuationZone final
        : public AttenuationZoneImpl
        , public ConeZone
    {
    public:
        explicit ConeAttenuationZone(const ConeZoneSettings* settings)
            : AttenuationZoneImpl()
            , ConeZone(ConeShape::Create(settings->inner()), ConeShape::Create(settings->outer()))
        {
            SetLocation(kVector3Zero);
        }

        float GetAttenuationFactor(const Attenuation*, const AmVector3& soundLocation, const Listener& listener) override;
        float GetAttenuationFactor(const Attenuation*, const Entity& entity, const Listener& listener) override;
        float GetAttenuationFactor(
            const Attenuation*, const AmVector3& soundLocation, const Orientation& soundOrientation, const Listener& listener) override;
    };

    class SphereAttenuationZone final
        : public AttenuationZoneImpl
        , public SphereZone
    {
    public:
        explicit SphereAttenuationZone(const SphereZoneSettings* settings)
            : AttenuationZoneImpl()
            , SphereZone(SphereShape::Create(settings->inner()), SphereShape::Create(settings->outer()))
        {
            SetLocation(kVector3Zero);
        }

        float GetAttenuationFactor(const Attenuation*, const AmVector3& soundLocation, const Listener& listener) override;
        float GetAttenuationFactor(const Attenuation*, const Entity& entity, const Listener& listener) override;
        float GetAttenuationFactor(
            const Attenuation*, const AmVector3& soundLocation, const Orientation& soundOrientation, const Listener& listener) override;
    };

    class BoxAttenuationZone final
        : public AttenuationZoneImpl
        , public BoxZone
    {
    public:
        explicit BoxAttenuationZone(const BoxZoneSettings* settings)
            : AttenuationZoneImpl()
            , BoxZone(BoxShape::Create(settings->inner()), BoxShape::Create(settings->outer()))
        {
            SetLocation(kVector3Zero);
        }

        float GetAttenuationFactor(const Attenuation*, const AmVector3& soundLocation, const Listener& listener) override;
        float GetAttenuationFactor(const Attenuation*, const Entity& entity, const Listener& listener) override;
        float GetAttenuationFactor(
            const Attenuation*, const AmVector3& soundLocation, const Orientation& soundOrientation, const Listener& listener) override;
    };

    class CapsuleAttenuationZone final
        : public AttenuationZoneImpl
        , public CapsuleZone
    {
    public:
        explicit CapsuleAttenuationZone(const CapsuleZoneSettings* settings)
            : AttenuationZoneImpl()
            , CapsuleZone(CapsuleShape::Create(settings->inner()), CapsuleShape::Create(settings->outer()))
        {
            SetLocation(kVector3Zero);
        }

        float GetAttenuationFactor(const Attenuation*, const AmVector3& soundLocation, const Listener& listener) override;
        float GetAttenuationFactor(const Attenuation*, const Entity& entity, const Listener& listener) override;
        float GetAttenuationFactor(
            const Attenuation*, const AmVector3& soundLocation, const Orientation& soundOrientation, const Listener& listener) override;

    private:
        [[nodiscard]] AmReal32 GetGainAt(const Attenuation* attenuation, const AmVector3& position) const;
    };
} // namespace SparkyStudios::Audio::Amplitude

#endif // _AM_IMPLEMENTATION_SOUND_ATTENUATION_SHAPES_H
