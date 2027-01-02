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

#include <SparkyStudios/Audio/Amplitude/Amplitude.h>

#include "ComponentTestCase.h"
#include "TestRegistry.h"

using namespace SparkyStudios::Audio::Amplitude;

namespace SparkyStudios::Audio::Amplitude::Tests
{
    namespace
    {
        constexpr BezierCurveControlPoints kOvershootCurve = { 0.34f, 1.56f, 0.64f, 1.0f };

        class OvershootFaderInstance final : public FaderInstance
        {
        public:
            OvershootFaderInstance()
            {
                m_curve = Transition(kOvershootCurve);
            }
        };

        class OvershootFader final : public Fader
        {
        public:
            OvershootFader()
                : Fader("Overshoot")
            {}

            std::shared_ptr<FaderInstance> CreateInstance() override
            {
                return ampoolshared(eMemoryPoolKind_Engine, OvershootFaderInstance);
            }

            [[nodiscard]] BezierCurveControlPoints GetControlPoints() const override
            {
                return kOvershootCurve;
            }
        };
    } // namespace

    // These tests guard the link on Windows, where a game only sees what the shared library exports.
    AM_TEST_CASE(ComponentTestCase, core_engine, custom_fader_links_with_the_shared_library)
    {
    public:
        void Run() override
        {
            const auto fader = std::make_shared<OvershootFader>();
            Fader::Register(fader);

            {
                const auto instance = Fader::Construct("Overshoot");
                AM_EXPECT(instance != nullptr);
                if (instance == nullptr)
                    return;

                instance->Set(0.0, 1.0, kAmSecond);
                AM_EXPECT_EQ(instance->GetFromPercentage(0.0), 0.0);
                AM_EXPECT(instance->GetFromPercentage(0.6) > 1.05);
                AM_EXPECT_EQ(instance->GetFromPercentage(1.0), 1.0);
            }

            Fader::Unregister(fader);
        }
    };

    AM_REGISTER_TEST(core_engine, custom_fader_links_with_the_shared_library);

    AM_TEST_CASE(ComponentTestCase, core_engine, dsp_utilities_link_with_the_shared_library)
    {
    public:
        void Run() override
        {
            constexpr AmSize kBlockSize = 64;
            const std::vector<AmAudioSample> impulse(1, 1.0f);
            const std::vector<AmAudioSample> input(kBlockSize, 0.5f);
            std::vector<AmAudioSample> output(kBlockSize, 0.0f);

            Convolver convolver;
            AM_EXPECT(convolver.Init(kBlockSize, impulse.data(), impulse.size()));
            convolver.Process(input.data(), output.data(), kBlockSize);
            AM_EXPECT(std::abs(output[kBlockSize / 2] - 0.5f) < 1e-3f);

            Engine::RegisterDefaultExtensions();

            {
                AudioConverter converter;
                AM_EXPECT(converter.Configure({ 48000, 48000, 1, 2 }));
                AM_EXPECT(converter.GetSettings().m_targetChannelCount == 2);
            }

            Engine::UnregisterDefaultExtensions();
        }
    };

    AM_REGISTER_TEST(core_engine, dsp_utilities_link_with_the_shared_library);
} // namespace SparkyStudios::Audio::Amplitude::Tests
