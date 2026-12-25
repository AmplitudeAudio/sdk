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

#include <ranges>

#include <algorithm>

#include <SparkyStudios/Audio/Amplitude/Core/Environment.h>
#include <SparkyStudios/Audio/Amplitude/DSP/Filter.h>
#include <SparkyStudios/Audio/Amplitude/Mixer/Amplimix.h>

#include <Core/Engine.h>
#include <Core/EnvironmentInternalState.h>
#include <DSP/Gain.h>
#include <Mixer/Nodes/EnvironmentEffectNode.h>

namespace SparkyStudios::Audio::Amplitude
{
    EnvironmentEffectNodeInstance::EnvironmentEffectNodeInstance()
        : _scratch()
        , _effects()
    {}

    void EnvironmentEffectNodeInstance::Configure(AmUInt64 frameCount, AmUInt16 channelCount)
    {
        ProcessorNodeInstance::Configure(frameCount, channelCount);

        _scratch = AudioBuffer(frameCount, channelCount);
    }

    void EnvironmentEffectNodeInstance::PrepareScene(const LayerScene& scene)
    {
        std::vector<Send>& sends = _sends.Write();
        sends.clear();

        const auto& environments = scene.entity.GetEnvironments();
        const bool hasEntity = scene.entity.IsAlive();

        // An environment the entity knows keeps its effect, heard or not, so that its tail is there on the way back.
        std::erase_if(
            _effects,
            [&](const auto& item)
            {
                return !hasEntity || !environments.contains(item.first);
            });

        if (hasEntity)
        {
            for (const auto& [id, amount] : environments)
            {
                const Environment environment = amEngine->GetEnvironment(id);
                const Effect* effect = environment.GetEffect();
                if (effect == nullptr)
                {
                    _effects.erase(id);
                    continue;
                }

                const auto it = _effects.find(id);
                if (amount < kEpsilon && it == _effects.end())
                    continue;

                EnvironmentEffect& entry = it != _effects.end() ? it->second : _effects[id];
                if (const AmUInt64 version = environment.GetState()->GetEffectVersion(); entry.effectVersion != version)
                    entry = { version, effect->CreateInstance() };

                if (amount >= kEpsilon)
                    sends.push_back({ amount, entry.instance });
            }

            std::ranges::sort(sends, std::ranges::greater{}, &Send::amount);
        }

        _sends.Publish();
    }

    bool EnvironmentEffectNodeInstance::ShouldSkip() const
    {
        return _sends.Read().empty();
    }

    const AudioBuffer* EnvironmentEffectNodeInstance::Process(const AudioBuffer* input)
    {
        _output.Clear();

        for (const Send& send : _sends.Read())
        {
            _scratch.Clear();

            send.instance->ApplyParameters();

            // The dry sound reaches the output through the rest of the pipeline: this node only adds the wet part. The
            // effect only sets the parameters that change, so its wet amount has to be put back.
            const auto filter = send.instance->GetFilter();
            const AmReal32 wet = filter->GetParameter(0);
            filter->SetParameter(0, 1.0f);
            filter->Process(*input, _scratch, input->GetFrameCount(), GetLayer()->GetSampleRate());
            filter->SetParameter(0, wet);

            for (AmSize c = 0, l = _output.GetChannelCount(); c < l; ++c)
                Gain::ApplyAccumulateConstantGain(send.amount * wet, _scratch[c], 0, _output[c], 0, input->GetFrameCount());
        }

        return &_output;
    }

    EnvironmentEffectNode::EnvironmentEffectNode()
        : Node("EnvironmentEffect")
    {}
} // namespace SparkyStudios::Audio::Amplitude
