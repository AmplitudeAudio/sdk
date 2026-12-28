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

#include <Sound/AttenuationShapes.h>

#include <SparkyStudios/Audio/Amplitude/Core/Engine.h>

#include <Core/EngineInternalState.h>

namespace SparkyStudios::Audio::Amplitude
{
    AttenuationZoneImpl::AttenuationZoneImpl()
        : m_maxAttenuationFactor(1.0f)
    {}

    AmReal32 AttenuationZoneImpl::GetAttenuationFactor(
        const Attenuation* attenuation, const AmVector3& soundLocation, const Listener& listener)
    {
        return m_maxAttenuationFactor;
    }

    AmReal32 AttenuationZoneImpl::GetAttenuationFactor(const Attenuation*, const Entity&, const Listener&)
    {
        return m_maxAttenuationFactor;
    }

    AmReal32 AttenuationZoneImpl::GetAttenuationFactor(const Attenuation*, const AmVector3&, const Orientation&, const Listener&)
    {
        return m_maxAttenuationFactor;
    }

    AttenuationZone* AttenuationZoneImpl::Create(const AttenuationShapeDefinition* definition)
    {
        if (definition == nullptr)
            return nullptr;

        AttenuationZoneImpl* shape = nullptr;

        switch (definition->zone_type())
        {
        default:
        case ZoneDefinition_Cone:
            shape = ampoolnew(eMemoryPoolKind_Engine, ConeAttenuationZone, definition->zone_as_Cone());
            break;
        case ZoneDefinition_Sphere:
            shape = ampoolnew(eMemoryPoolKind_Engine, SphereAttenuationZone, definition->zone_as_Sphere());
            break;
        case ZoneDefinition_Box:
            shape = ampoolnew(eMemoryPoolKind_Engine, BoxAttenuationZone, definition->zone_as_Box());
            break;
        case ZoneDefinition_Capsule:
            shape = ampoolnew(eMemoryPoolKind_Engine, CapsuleAttenuationZone, definition->zone_as_Capsule());
            break;
        }

        shape->m_maxAttenuationFactor = definition->max_attenuation_factor();

        return shape;
    }

    namespace
    {
        /// The listener seen from a sound that has no facing direction.
        AmVector3 ToSoundFrame(const AmVector3& soundLocation, const Listener& listener)
        {
            return Sub(listener.GetLocation(), soundLocation);
        }

        /// The listener seen from a turned sound: x to its right, y forward, z up.
        AmVector3 ToSoundFrame(const AmVector3& soundLocation, const Orientation& soundOrientation, const Listener& listener)
        {
            const AmVector3 offset = ToSoundFrame(soundLocation, listener);
            const AmMatrix3 rotation = soundOrientation.GetRotationMatrix();

            return { Dot(offset, Transform(rotation, kVector3UnitX)), Dot(offset, Transform(rotation, kVector3UnitY)),
                     Dot(offset, Transform(rotation, kVector3UnitZ)) };
        }

        /// The distance to the segment joining the centres of the caps of a capsule at the origin.
        AmReal32 DistanceToAxisSegment(const CapsuleShape& capsule, const AmVector3& position)
        {
            const AmReal32 half = AM_MAX(capsule.GetHalfHeight() - capsule.GetRadius(), 0.0f);
            return Length(Sub(position, { 0.0f, 0.0f, AM_CLAMP(position.z, -half, half) }));
        }
    } // namespace

    AmReal32 ConeAttenuationZone::GetAttenuationFactor(
        const Attenuation* attenuation, const AmVector3& soundLocation, const Listener& listener)
    {
        // Without an orientation there is no direction to aim the cone at: only the distance counts.
        const AmReal32 distance = Length(ToSoundFrame(soundLocation, listener));
        return distance < attenuation->GetMaxDistance() ? attenuation->GetGainCurve().Get(distance) : 0.0f;
    }

    AmReal32 ConeAttenuationZone::GetAttenuationFactor(const Attenuation* attenuation, const Entity& entity, const Listener& listener)
    {
        return GetAttenuationFactor(attenuation, entity.GetLocation(), entity.GetOrientation(), listener);
    }

    AmReal32 ConeAttenuationZone::GetAttenuationFactor(
        const Attenuation* attenuation, const AmVector3& soundLocation, const Orientation& soundOrientation, const Listener& listener)
    {
        const AmVector3 position = ToSoundFrame(soundLocation, soundOrientation, listener);
        const AmReal32 distance = Length(position);
        if (distance >= attenuation->GetMaxDistance())
            return 0.0f;

        const AmReal32 gain = attenuation->GetGainCurve().Get(distance);

        if (!m_outerShape->Contains(position))
            return gain * m_maxAttenuationFactor;

        return gain * Lerp(GetFactor(position), m_maxAttenuationFactor, 1.0f);
    }

    AmReal32 SphereAttenuationZone::GetAttenuationFactor(
        const Attenuation* attenuation, const AmVector3& soundLocation, const Listener& listener)
    {
        const AmVector3 position = ToSoundFrame(soundLocation, listener);
        const AmReal32 distance = Length(position);
        if (distance >= attenuation->GetMaxDistance())
            return 0.0f;

        const AmReal32 gain = attenuation->GetGainCurve().Get(distance);

        return gain * Lerp(GetFactor(position), m_maxAttenuationFactor, 1.0f);
    }

    AmReal32 SphereAttenuationZone::GetAttenuationFactor(const Attenuation* attenuation, const Entity& entity, const Listener& listener)
    {
        return GetAttenuationFactor(attenuation, entity.GetLocation(), listener);
    }

    AmReal32 SphereAttenuationZone::GetAttenuationFactor(
        const Attenuation* attenuation, const AmVector3& soundLocation, const Orientation&, const Listener& listener)
    {
        // A sphere has no facing direction.
        return GetAttenuationFactor(attenuation, soundLocation, listener);
    }

    AmReal32 BoxAttenuationZone::GetAttenuationFactor(
        const Attenuation* attenuation, const AmVector3& soundLocation, const Listener& listener)
    {
        return GetAttenuationFactor(attenuation, soundLocation, Orientation::Zero(), listener);
    }

    AmReal32 BoxAttenuationZone::GetAttenuationFactor(const Attenuation* attenuation, const Entity& entity, const Listener& listener)
    {
        return GetAttenuationFactor(attenuation, entity.GetLocation(), entity.GetOrientation(), listener);
    }

    AmReal32 BoxAttenuationZone::GetAttenuationFactor(
        const Attenuation* attenuation, const AmVector3& soundLocation, const Orientation& soundOrientation, const Listener& listener)
    {
        const AmVector3 position = ToSoundFrame(soundLocation, soundOrientation, listener);
        const AmReal32 distance = Length(position);
        if (distance >= attenuation->GetMaxDistance())
            return 0.0f;

        const AmReal32 gain = attenuation->GetGainCurve().Get(distance);

        return gain * Lerp(GetFactor(position), m_maxAttenuationFactor, 1.0f);
    }

    AmReal32 CapsuleAttenuationZone::GetAttenuationFactor(
        const Attenuation* attenuation, const AmVector3& soundLocation, const Listener& listener)
    {
        return GetGainAt(attenuation, ToSoundFrame(soundLocation, listener));
    }

    AmReal32 CapsuleAttenuationZone::GetAttenuationFactor(const Attenuation* attenuation, const Entity& entity, const Listener& listener)
    {
        return GetAttenuationFactor(attenuation, entity.GetLocation(), entity.GetOrientation(), listener);
    }

    AmReal32 CapsuleAttenuationZone::GetAttenuationFactor(
        const Attenuation* attenuation, const AmVector3& soundLocation, const Orientation& soundOrientation, const Listener& listener)
    {
        return GetGainAt(attenuation, ToSoundFrame(soundLocation, soundOrientation, listener));
    }

    AmReal32 CapsuleAttenuationZone::GetGainAt(const Attenuation* attenuation, const AmVector3& position) const
    {
        const auto* inner = dynamic_cast<const CapsuleShape*>(m_innerShape.get());
        const auto* outer = dynamic_cast<const CapsuleShape*>(m_outerShape.get());

        const AmReal32 innerDistance = DistanceToAxisSegment(*inner, position);
        const AmReal32 outerDistance = DistanceToAxisSegment(*outer, position);

        if (outerDistance >= attenuation->GetMaxDistance())
            return 0.0f;

        const AmReal32 gain = attenuation->GetGainCurve().Get(innerDistance);

        if (innerDistance <= inner->GetRadius())
            return gain;

        const AmReal32 rDelta = 1.0f - (outerDistance - inner->GetRadius()) / (outer->GetRadius() - inner->GetRadius());
        const AmReal32 hDelta = 1.0f - (Length(position) - inner->GetHalfHeight()) / (outer->GetHalfHeight() - inner->GetHalfHeight());

        const AmReal32 delta = AM_MIN(rDelta, hDelta);

        return gain * Lerp(AM_CLAMP(delta, 0.0f, 1.0f), m_maxAttenuationFactor, 1.0f);
    }
} // namespace SparkyStudios::Audio::Amplitude
