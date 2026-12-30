// Copyright (c) 2026-present Sparky Studios. All rights reserved.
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
#include <ranges>
#include <utility>

#include <SparkyStudios/Audio/Amplitude/Amplitude.h>

#include <Core/Playback/VirtualLayer.h>

namespace SparkyStudios::Audio::Amplitude
{
    VirtualLayer::VirtualLayer(SoundImpl* sound, SoundInstanceSettings settings, const EffectImpl* effect, const CollectionImpl* collection)
        : _sound(sound)
        , _settings(std::move(settings))
        , _effect(effect)
        , _collection(collection)
    {
        // The instances look it up again from its ID: it may be gone by then.
        _settings.m_attenuation = nullptr;
    }

    SoundInstance* VirtualLayer::CreateInstance() const
    {
        auto* instance = ampoolnew(eMemoryPoolKind_Amplimix, SoundInstance, _sound, _settings, _effect);
        instance->_collection = _collection;

        if (passesLeft)
            instance->SetLoopCount(*passesLeft);

        return instance;
    }

    bool VirtualLayer::HasEnded(AmUInt64 clock) const
    {
        if (instances.empty())
            return cursor.HasEnded(clock);

        return std::ranges::all_of(
            instances | std::views::values,
            [clock](const VirtualCursor& instance)
            {
                return instance.HasEnded(clock);
            });
    }

    AmUInt64 VirtualLayer::EndClock() const
    {
        const auto endOf = [](const VirtualCursor& cursor)
        {
            return AM_MAX(cursor.EndClock(), cursor.GetAnchorClock());
        };

        if (instances.empty())
            return endOf(cursor);

        AmUInt64 end = 0;
        for (const VirtualCursor& instance : instances | std::views::values)
            end = AM_MAX(end, endOf(instance));

        return end;
    }
} // namespace SparkyStudios::Audio::Amplitude
