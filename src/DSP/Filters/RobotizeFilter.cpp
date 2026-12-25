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

#include <SparkyStudios/Audio/Amplitude/Core/Memory.h>

#include <DSP/Filters/RobotizeFilter.h>
#include <Utils/Utils.h>

namespace SparkyStudios::Audio::Amplitude
{
    RobotizeFilter::RobotizeFilter()
        : Filter("Robotize")
        , m_frequency(30)
        , m_waveform(0)
    {}

    AmResult RobotizeFilter::Initialize(AmReal32 frequency, AmInt32 waveform)
    {
        m_frequency = frequency;
        m_waveform = waveform;

        return eErrorCode_Success;
    }

    AmUInt32 RobotizeFilter::GetParameterCount() const
    {
        return ATTRIBUTE_LAST;
    }

    AmString RobotizeFilter::GetParameterName(AmUInt32 index) const
    {
        if (index >= ATTRIBUTE_LAST)
            return "Unknown";

        static const AmString names[ATTRIBUTE_LAST] = { "Wet", "Frequency", "Waveform" };
        return names[index];
    }

    eParameterType RobotizeFilter::GetParameterType(AmUInt32 index) const
    {
        if (index == ATTRIBUTE_WAVEFORM)
            return eParameterType_Int;

        return eParameterType_Float;
    }

    AmReal32 RobotizeFilter::GetParameterMax(AmUInt32 index) const
    {
        if (index >= ATTRIBUTE_LAST)
            return 0.0f;

        static const AmReal32 values[ATTRIBUTE_LAST] = { 1.0f, 100.0f, WAVE_LAST - 1 };

        return values[index];
    }

    AmReal32 RobotizeFilter::GetParameterMin(AmUInt32 index) const
    {
        if (index >= ATTRIBUTE_LAST)
            return 0.0f;

        static const AmReal32 values[ATTRIBUTE_LAST] = { 0.0f, 0.1f, 0.0f };

        return values[index];
    }

    std::shared_ptr<FilterInstance> RobotizeFilter::CreateInstance()
    {
        return ampoolshared(eMemoryPoolKind_Filtering, RobotizeFilterInstance, this);
    }

    RobotizeFilterInstance::RobotizeFilterInstance(RobotizeFilter* parent)
        : FilterInstance(parent)
    {
        Initialize(RobotizeFilter::ATTRIBUTE_LAST);

        _phase = 0.0;
        m_parameters[RobotizeFilter::ATTRIBUTE_FREQUENCY] = parent->m_frequency;
        m_parameters[RobotizeFilter::ATTRIBUTE_WAVEFORM] = static_cast<AmReal32>(parent->m_waveform);
    }

    void RobotizeFilterInstance::Process(const AudioBuffer& in, AudioBuffer& out, AmUInt64 frames, AmUInt32 sampleRate)
    {
        FilterInstance::Process(in, out, frames, sampleRate);

        _phase += static_cast<AmReal64>(frames) * m_parameters[RobotizeFilter::ATTRIBUTE_FREQUENCY] / sampleRate;
        _phase -= std::floor(_phase);
    }

    void RobotizeFilterInstance::ProcessChannel(
        const AudioBuffer& in, AudioBuffer& out, AmUInt16 channel, AmUInt64 frames, AmUInt32 sampleRate)
    {
        const AmReal64 step = static_cast<AmReal64>(m_parameters[RobotizeFilter::ATTRIBUTE_FREQUENCY]) / sampleRate;

        const auto& inChannel = in.GetChannel(channel);
        auto& outChannel = out.GetChannel(channel);

        for (AmUInt64 f = 0; f < frames; f++)
        {
            const AmReal32 x = inChannel[f];
            /* */ AmReal32 y;

            const AmReal64 position = _phase + static_cast<AmReal64>(f) * step;
            const auto wPos = static_cast<AmReal32>(position - std::floor(position));

            y = x * (GenerateWaveform(static_cast<AmInt32>(m_parameters[RobotizeFilter::ATTRIBUTE_WAVEFORM]), wPos) + 0.5f);

            y = x + (y - x) * m_parameters[RobotizeFilter::ATTRIBUTE_WET];

            outChannel[f] = static_cast<AmAudioSample>(y);
        }
    }

    AmReal32 RobotizeFilterInstance::GenerateWaveform(AmInt32 waveform, AmReal32 p)
    {
        switch (waveform)
        {
        default:
        case RobotizeFilter::WAVE_SQUARE:
            return p > 0.5f ? 0.5f : -0.5f;
        case RobotizeFilter::WAVE_SAW:
            return p - 0.5f;
        case RobotizeFilter::WAVE_SIN:
            return std::sin(p * M_PI * 2.0f) * 0.5f;
        case RobotizeFilter::WAVE_TRIANGLE:
            return (p > 0.5f ? (1.0f - (p - 0.5f) * 2) : p * 2.0f) - 0.5f;
        case RobotizeFilter::WAVE_BOUNCE:
            return (p < 0.5f ? std::sin(p * M_PI * 2.0f) * 0.5f : -std::sin(p * M_PI * 2.0f) * 0.5f) - 0.5f;
        case RobotizeFilter::WAVE_JAWS:
            return (p < 0.25f ? std::sin(p * M_PI * 2.0f) * 0.5f : 0) - 0.5f;
        case RobotizeFilter::WAVE_HUMPS:
            return (p < 0.5f ? std::sin(p * M_PI * 2.0f) * 0.5f : 0) - 0.5f;
        case RobotizeFilter::WAVE_FSQUARE:
            {
                AmReal32 f = 0;
                for (AmInt32 i = 1; i < 22; i += 2)
                {
                    f += 4.0f / (M_PI * i) * std::sin(2.0f * M_PI * i * p);
                }
                return f * 0.5f;
            }
        case RobotizeFilter::WAVE_FSAW:
            {
                AmReal32 f = 0;
                for (AmInt32 i = 1; i < 15; i++)
                {
                    if (i & 1)
                        f += 1.0f / (M_PI * i) * std::sin(p * 2.0f * M_PI * i);
                    else
                        f -= 1.0f / (M_PI * i) * std::sin(p * 2.0f * M_PI * i);
                }
                return f;
            }
        }
    }
} // namespace SparkyStudios::Audio::Amplitude
