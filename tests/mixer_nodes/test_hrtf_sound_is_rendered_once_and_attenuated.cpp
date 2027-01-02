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

#include <cmath>
#include <utility>

#include <SparkyStudios/Audio/Amplitude/Amplitude.h>

#include <Core/Engine.h>
#include <Core/ListenerInternalState.h>
#include <Mixer/Pipeline.h>

#include "EngineTestCase.h"
#include "NodeTestCase.h"
#include "TestRegistry.h"

using namespace SparkyStudios::Audio::Amplitude;

namespace SparkyStudios::Audio::Amplitude::Tests
{
    AM_TEST_CASE(EngineTestCase, mixer_nodes, hrtf_sound_is_rendered_once_and_attenuated)
    {
    public:
        void Run() override
        {
            // Node ids of the shipped graph.
            constexpr AmObjectID kAttenuation = 2;
            constexpr AmObjectID kSpeakerPanning = 4;
            constexpr AmObjectID kBinauralDecoder = 10;

            ListenerInternalState listenerState;
            listenerState.SetLocation({ 0.0f, 0.0f, 0.0f });
            listenerState.SetOrientation(Orientation::Zero());
            listenerState.Update(0.0);

            MockSound sound(1.0f);
            MockAttenuation attenuation(100.0);
            SpatialMockLayer layer;
            layer.SetListener(InitTestListener(&listenerState));
            layer.SetLocation({ 90.0f, 0.0f, 0.0f });
            layer.SetSound(&sound);
            layer.SetAttenuation(&attenuation);

            PipelineImpl pipeline;
            pipeline.LoadDefinitionFromFile(
                _fileSystem->OpenFile(
                    _fileSystem->Join({ AM_OS_STRING("pipelines"), AM_OS_STRING("default.ampipeline") }), eFileOpenMode_Read),
                nullptr);

            layer.SetSpatialization(eSpatialization_Position);
            const auto positional = Render(pipeline, layer);
            AM_EXPECT(Rms(positional, kSpeakerPanning) > 0.0);
            AM_EXPECT_EQ(0.0, Rms(positional, kBinauralDecoder));

            layer.SetSpatialization(eSpatialization_HRTF);
            const auto hrtf = Render(pipeline, layer);
            AM_EXPECT_EQ(0.0, Rms(hrtf, kSpeakerPanning));
            AM_EXPECT(Rms(hrtf, kBinauralDecoder) > 0.0);

            // No entity: the distance still counts.
            AM_EXPECT(std::abs(Rms(hrtf, kAttenuation) - Rms(positional, kAttenuation)) < 1e-6);

            // A full obstruction is heard on the binaural path too.
            const AmReal64 open = Rms(hrtf, kBinauralDecoder);
            layer.SetObstruction(1.0f);
            AM_EXPECT(Rms(Render(pipeline, layer), kBinauralDecoder) < 0.5 * open);

            // Without its HRIR sphere the binaural path is silent: the sound is panned instead of lost.
            const auto& state = static_cast<EngineImpl*>(Engine::GetInstance())->GetState();
            const auto sphere = std::exchange(state->hrir_sphere, nullptr);
            layer.SetObstruction(0.0f);
            AM_EXPECT(Rms(Render(pipeline, layer), kSpeakerPanning) > 0.0);
            state->hrir_sphere = sphere;
        }

    private:
        static constexpr AmUInt64 kFrames = 512;

        std::shared_ptr<PipelineInstance> Render(const PipelineImpl& pipeline, const SpatialMockLayer& layer)
        {
            auto instance = pipeline.CreateInstance(&layer);
            AM_EXPECT(instance->Configure(kFrames, 1, kFrames, 2));

            AudioBuffer input(kFrames, 1);
            AudioBuffer output(kFrames, 2);
            for (AmUInt64 block = 0; block < 20; ++block)
            {
                for (AmUInt64 i = 0; i < kFrames; ++i)
                    input[0][i] =
                        0.5f * std::sin(2.0f * AM_PI32 * 997.0f * static_cast<AmReal32>(block * kFrames + i) / 48000.0f);

                if (block > 0)
                    instance->Reset();
                instance->Execute(input, output);
            }

            return instance;
        }

        static AmReal64 Rms(const std::shared_ptr<PipelineInstance>& instance, AmObjectID id)
        {
            const auto provider = std::dynamic_pointer_cast<ProviderNodeInstance>(instance->GetNode(id));
            const AudioBuffer* buffer = provider->Provide();
            if (buffer == nullptr)
                return 0.0;

            AmReal64 sum = 0.0;
            for (AmSize c = 0; c < buffer->GetChannelCount(); ++c)
                for (AmUInt64 i = 0; i < kFrames; ++i)
                    sum += static_cast<AmReal64>(buffer->GetChannel(c)[i]) * buffer->GetChannel(c)[i];
            return std::sqrt(sum / static_cast<AmReal64>(kFrames));
        }
    };

    AM_REGISTER_TEST(mixer_nodes, hrtf_sound_is_rendered_once_and_attenuated);
} // namespace SparkyStudios::Audio::Amplitude::Tests
