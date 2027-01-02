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

#pragma once

#ifndef _AM_IMPLEMENTATION_CORE_PLAYBACK_VIRTUAL_LAYER_H
#define _AM_IMPLEMENTATION_CORE_PLAYBACK_VIRTUAL_LAYER_H

#include <optional>
#include <unordered_map>

#include <SparkyStudios/Audio/Amplitude/Core/Common.h>

#include <Mixer/RealChannel.h>
#include <Mixer/Voice/VirtualCursor.h>
#include <Sound/Sound.h>

namespace SparkyStudios::Audio::Amplitude
{
    class EffectImpl;

    /**
     * @brief A layer of a channel that is not being rendered: what it takes to start its voice again, and where that voice would be.
     *
     * The sound is not a counted reference: the last voice of an unloaded sound has to release it, which stops the
     * virtual channels that still play it.
     */
    class VirtualLayer
    {
    public:
        /**
         * @brief Creates a layer whose cursor is not anchored yet.
         *
         * @param sound The sound of the layer.
         * @param settings The settings its instances are created with.
         * @param effect The effect its instances are created with. Can be null.
         * @param collection The collection the sound was selected from. Null for any other sound.
         */
        VirtualLayer(SoundImpl* sound, SoundInstanceSettings settings, const EffectImpl* effect, const CollectionImpl* collection);

        VirtualLayer(const VirtualLayer&) = delete;
        VirtualLayer& operator=(const VirtualLayer&) = delete;
        VirtualLayer(VirtualLayer&&) = default;
        VirtualLayer& operator=(VirtualLayer&&) = default;

        /**
         * @brief Creates the sound instance to play this layer with, for the passes it has left. The caller owns it.
         */
        [[nodiscard]] SoundInstance* CreateInstance() const;

        /**
         * @brief Checks whether the layer reached its end by @p clock. With separate instances, all of them have to.
         */
        [[nodiscard]] bool HasEnded(AmUInt64 clock) const;

        /**
         * @brief Gets the audio-clock frame at which HasEnded() becomes true, or VirtualCursor::kUnbounded if it never does.
         *
         * A cursor anchored on its end, like one that was paused there, ends at its anchor.
         */
        [[nodiscard]] AmUInt64 EndClock() const;

        [[nodiscard]] SoundImpl* GetSound() const
        {
            return _sound;
        }

        [[nodiscard]] const SoundInstanceSettings& GetSettings() const
        {
            return _settings;
        }

        /// Where the layer would be if it was still rendered. It holds its anchor position as long as there are separate
        /// instances: the voice does not play its own stream then. Its anchor clock stays the start of the layer.
        VirtualCursor cursor;

        /// The mixer layer whose Released event may still refine the cursor.
        AmUInt32 releasedLayerId = kAmInvalidObjectId;

        /// Whether the layer started virtual, and its channel did not compete for a real channel since: a voice that takes over
        /// now is its actual start, whatever the clock did in between.
        bool justStarted = false;

        /// The fade-in, in milliseconds, the game asked for when this layer started or was resumed. It runs from the anchor.
        AmTime fadeIn = 0.0;

        /// Passes left of a finite loop, counting the current one. Empty means the full count of the sound.
        std::optional<AmUInt32> passesLeft;

        /// The seek the layer waits for. Its cursor goes on until then.
        std::optional<ScheduledSeek> seek;

        /// The cursor of each instance of the channel, when they are rendered separately. Empty otherwise.
        std::unordered_map<AmChannelInstanceID, VirtualCursor> instances;

    private:
        SoundImpl* _sound;
        SoundInstanceSettings _settings;
        const EffectImpl* _effect;
        const CollectionImpl* _collection;
    };
} // namespace SparkyStudios::Audio::Amplitude

#endif // _AM_IMPLEMENTATION_CORE_PLAYBACK_VIRTUAL_LAYER_H
