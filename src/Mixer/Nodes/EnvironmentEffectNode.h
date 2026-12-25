// Copyright (c) 2024-present Sparky Studios. All rights reserved.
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

#ifndef _AM_IMPLEMENTATION_MIXER_NODES_ENVIRONMENT_EFFECT_NODE_H
#define _AM_IMPLEMENTATION_MIXER_NODES_ENVIRONMENT_EFFECT_NODE_H

#include <unordered_map>
#include <vector>

#include <SparkyStudios/Audio/Amplitude/Core/Memory.h>
#include <SparkyStudios/Audio/Amplitude/Mixer/Node.h>
#include <SparkyStudios/Audio/Amplitude/Sound/Effect.h>

#include <Mixer/LayerScene.h>
#include <Utils/TripleBuffer.h>

namespace SparkyStudios::Audio::Amplitude
{
    class EnvironmentEffectNodeInstance final
        : public ProcessorNodeInstance
        , public SceneNodeInstance
    {
    public:
        EnvironmentEffectNodeInstance();

        void Configure(AmUInt64 frameCount, AmUInt16 channelCount) override;

        bool ShouldSkip() const override;

        const AudioBuffer* Process(const AudioBuffer* input) override;

        void PrepareScene(const LayerScene& scene) override;

    private:
        /// The effect of an environment the entity is in, and how much of the sound goes through it.
        struct Send
        {
            AmReal32 amount = 0.0f;
            std::shared_ptr<EffectInstance> instance;
        };

        /// The effect instance created for an environment, and the version of the effect it was created from.
        struct EnvironmentEffect
        {
            AmUInt64 effectVersion = 0;
            std::shared_ptr<EffectInstance> instance;
        };

        AudioBuffer _scratch;

        // Game thread only.
        std::unordered_map<AmEnvironmentID, EnvironmentEffect> _effects;

        // From the game thread to the audio thread, the loudest first.
        mutable TripleBuffer<std::vector<Send>> _sends;
    };

    class EnvironmentEffectNode final : public Node
    {
    public:
        EnvironmentEffectNode();

        [[nodiscard]] AM_INLINE std::shared_ptr<NodeInstance> CreateInstance() const override
        {
            return ampoolshared(eMemoryPoolKind_Amplimix, EnvironmentEffectNodeInstance);
        }

        [[nodiscard]] AM_INLINE bool CanConsume() const override
        {
            return true;
        }

        [[nodiscard]] AM_INLINE bool CanProduce() const override
        {
            return true;
        }

        [[nodiscard]] AM_INLINE AmSize GetMaxInputCount() const override
        {
            return 1;
        }

        [[nodiscard]] AM_INLINE AmSize GetMinInputCount() const override
        {
            return 1;
        }

        [[nodiscard]] AM_INLINE eNodeChannelPolicy GetChannelPolicy() const override
        {
            return eNodeChannelPolicy_PerChannel;
        }
    };
} // namespace SparkyStudios::Audio::Amplitude

#endif // _AM_IMPLEMENTATION_MIXER_NODES_ENVIRONMENT_EFFECT_NODE_H
