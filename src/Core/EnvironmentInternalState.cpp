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

#include <SparkyStudios/Audio/Amplitude/Amplitude.h>

#include <Core/Engine.h>
#include <Core/EnvironmentInternalState.h>

namespace SparkyStudios::Audio::Amplitude
{
    // An environment is placed by its zone: until it has one, it is nowhere and has no effect.
    static const Orientation kDefaultOrientation = Orientation::Zero();

    static std::atomic<AmUInt64> gLastEffectVersion{ 0 };

    EnvironmentInternalState::EnvironmentInternalState()
        : _id(kAmInvalidObjectId)
        , _zone(nullptr)
        , _effect(nullptr)
        , _version(0)
    {}

    void EnvironmentInternalState::Reset()
    {
        _id = kAmInvalidObjectId;
        _zone.reset();
        SetEffect(static_cast<const Effect*>(nullptr));

        // Not rewound: entities cache the factors they computed against a version.
        IncrementVersion();
    }

    AmEnvironmentID EnvironmentInternalState::GetId() const
    {
        return _id;
    }

    void EnvironmentInternalState::SetId(AmEnvironmentID id)
    {
        _id = id;
    }

    void EnvironmentInternalState::SetLocation(const AmVector3& location)
    {
        if (_zone == nullptr)
            return;

        _zone->SetLocation(location);
        IncrementVersion();
    }

    const AmVector3& EnvironmentInternalState::GetLocation() const
    {
        return _zone != nullptr ? _zone->GetLocation() : kVector3Zero;
    }

    void EnvironmentInternalState::SetOrientation(const Orientation& orientation)
    {
        if (_zone == nullptr)
            return;

        _zone->SetOrientation(orientation);
        IncrementVersion();
    }

    const Orientation& EnvironmentInternalState::GetOrientation() const
    {
        return _zone != nullptr ? _zone->GetOrientation() : kDefaultOrientation;
    }

    AmVector3 EnvironmentInternalState::GetDirection() const
    {
        return GetOrientation().GetForward();
    }

    AmVector3 EnvironmentInternalState::GetUp() const
    {
        return GetOrientation().GetUp();
    }

    AmReal32 EnvironmentInternalState::GetFactor(const AmVector3& location) const
    {
        if (_zone == nullptr || amEngine->IsGameTrackingEnvironmentAmounts())
            return 0.0f;

        return _zone->GetFactor(location);
    }

    AmReal32 EnvironmentInternalState::GetFactor(const Entity& entity) const
    {
        return GetFactor(entity.GetLocation());
    }

    void EnvironmentInternalState::SetEffect(AmEffectID effect)
    {
        SetEffect(amEngine->GetEffectHandle(effect));
    }

    void EnvironmentInternalState::SetEffect(const AmString& effect)
    {
        SetEffect(amEngine->GetEffectHandle(effect));
    }

    void EnvironmentInternalState::SetEffect(const Effect* effect)
    {
        if (_effect == effect)
            return;

        _effect = effect;
        _effectVersion = gLastEffectVersion.fetch_add(1, std::memory_order_relaxed) + 1;
    }

    const Effect* EnvironmentInternalState::GetEffect() const
    {
        return _effect;
    }

    std::shared_ptr<const Zone> EnvironmentInternalState::GetZone() const
    {
        return _zone;
    }

    void EnvironmentInternalState::SetZone(std::shared_ptr<Zone> zone)
    {
        _zone = zone;
        IncrementVersion();
        Update(0.0);
    }

    std::shared_ptr<Zone> EnvironmentInternalState::GetZone()
    {
        return _zone;
    }

    void EnvironmentInternalState::Update([[maybe_unused]] AmTime deltaTime)
    {}
} // namespace SparkyStudios::Audio::Amplitude
