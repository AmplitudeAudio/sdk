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

#ifndef _AM_IMPLEMENTATION_MIXER_LAYER_SCENE_H
#define _AM_IMPLEMENTATION_MIXER_LAYER_SCENE_H

#include <deque>
#include <limits>
#include <memory>
#include <vector>

#include <SparkyStudios/Audio/Amplitude/Core/Common.h>

#include <Core/EntityInternalState.h>
#include <Core/ListenerInternalState.h>
#include <Core/Playback/ChannelInstanceInternalState.h>
#include <Core/RoomInternalState.h>
#include <Utils/TripleBuffer.h>

namespace SparkyStudios::Audio::Amplitude
{
    /**
     * @brief What a mixer layer can read of the scene, copied by the game thread.
     *
     * The game changes entities, listeners, rooms and channels while the audio thread mixes: the audio thread reads
     * these copies instead. An entity, a listener or a room the channel does not have is an invalid one here too.
     */
    struct LayerScene
    {
        /// The index of a room that is not there.
        static constexpr AmUInt32 kNoRoom = std::numeric_limits<AmUInt32>::max();

        /// A room, and how much of the channel is heard in it.
        struct SceneRoom
        {
            RoomInternalState state;
            AmReal32 gain = 0.0f;
        };

        AmVector3 location = kVector3Zero;
        EntityInternalState entity;
        ListenerInternalState listener;

        /// The rooms of the channel, of its entity and of its instances, each of them once. Never shrinks: the states
        /// are not movable, and a scene is filled again and again. Only the first @c roomCount ones are in use.
        std::deque<SceneRoom> rooms;
        AmUInt32 roomCount = 0;

        AmUInt32 channelRoom = kNoRoom; ///< Index in @c rooms.
        std::vector<AmUInt32> instanceRooms; ///< Indices in @c rooms, one for each of @c instances.

        /// The instances of the channel, never @c nullptr for a layer that has a channel. Only the game thread copies
        /// or releases the pointer.
        std::shared_ptr<const ChannelInstanceSnapshot> instances;
    };

    /// The scenes of a layer, on their way from the game thread to the audio thread.
    struct LayerSceneBuffer
    {
        TripleBuffer<LayerScene> scenes;
    };

    /**
     * @brief A node instance that needs the game thread to prepare what it renders with, because that allocates.
     */
    class SceneNodeInstance
    {
    public:
        virtual ~SceneNodeInstance() = default;

        /**
         * @brief Called on the game thread with every scene of the layer, just before the audio thread can read it.
         */
        virtual void PrepareScene(const LayerScene& scene) = 0;
    };
} // namespace SparkyStudios::Audio::Amplitude

#endif // _AM_IMPLEMENTATION_MIXER_LAYER_SCENE_H
