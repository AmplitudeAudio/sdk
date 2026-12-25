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

#pragma once

#ifndef _AM_IMPLEMENTATION_DSP_FILTERS_ROBOTIZE_FILTER_H
#define _AM_IMPLEMENTATION_DSP_FILTERS_ROBOTIZE_FILTER_H

#include <SparkyStudios/Audio/Amplitude/DSP/Filter.h>

namespace SparkyStudios::Audio::Amplitude
{
    class RobotizeFilter;

    class RobotizeFilterInstance final : public FilterInstance
    {
    public:
        explicit RobotizeFilterInstance(RobotizeFilter* parent);

        void Process(const AudioBuffer& in, AudioBuffer& out, AmUInt64 frames, AmUInt32 sampleRate) override;

    protected:
        void ProcessChannel(const AudioBuffer& in, AudioBuffer& out, AmUInt16 channel, AmUInt64 frames, AmUInt32 sampleRate) override;

    private:
        static AmReal32 GenerateWaveform(AmInt32 waveform, AmReal32 p);

        // Position in the waveform at the start of the next block, in the [0, 1) range.
        AmReal64 _phase;
    };

    class RobotizeFilter final : public Filter
    {
        friend class RobotizeFilterInstance;

    public:
        enum ATTRIBUTES
        {
            ATTRIBUTE_WET = 0,
            ATTRIBUTE_FREQUENCY,
            ATTRIBUTE_WAVEFORM,
            ATTRIBUTE_LAST
        };

        enum WAVEFORM
        {
            WAVE_SQUARE = 0,
            WAVE_SAW,
            WAVE_SIN,
            WAVE_TRIANGLE,
            WAVE_BOUNCE,
            WAVE_JAWS,
            WAVE_HUMPS,
            WAVE_FSQUARE,
            WAVE_FSAW,
            WAVE_LAST
        };

        RobotizeFilter();

        AmResult Initialize(AmReal32 frequency, AmInt32 waveform);

        [[nodiscard]] AmUInt32 GetParameterCount() const override;

        [[nodiscard]] AmString GetParameterName(AmUInt32 index) const override;

        [[nodiscard]] eParameterType GetParameterType(AmUInt32 index) const override;

        [[nodiscard]] AmReal32 GetParameterMax(AmUInt32 index) const override;

        [[nodiscard]] AmReal32 GetParameterMin(AmUInt32 index) const override;

        std::shared_ptr<FilterInstance> CreateInstance() override;

    protected:
        AmReal32 m_frequency;
        AmInt32 m_waveform;
    };
} // namespace SparkyStudios::Audio::Amplitude

#endif // _AM_IMPLEMENTATION_DSP_FILTERS_ROBOTIZE_FILTER_H
