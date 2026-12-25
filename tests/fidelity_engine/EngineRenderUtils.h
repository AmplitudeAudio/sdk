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

#include <algorithm>
#include <cmath>
#include <vector>

#include <SparkyStudios/Audio/Amplitude/Amplitude.h>

#include <Core/Playback/ChannelInternalState.h>

#include <Fidelity/AssetGenerator.h>
#include <Fidelity/RenderSession.h>

namespace SparkyStudios::Audio::Amplitude::Tests
{
    /// The engine renders 50 real channels.
    constexpr int kRealChannelCount = 50;

    inline Fidelity::RenderSettings StereoSettings(std::uint64_t duration)
    {
        Fidelity::RenderSettings settings;
        settings.configFile = Fidelity::ConfigName("isolated", 1024, 48000, ".config.amconfig");
        settings.durationSamples = duration;
        return settings;
    }

    /// Peak of the first output channel between two samples.
    inline float PeakBetween(const Fidelity::RenderOutcome& outcome, std::size_t from, std::size_t to)
    {
        float peak = 0.0f;
        if (!outcome.capture.channels.empty())
            for (std::size_t i = from; i < std::min(to, outcome.capture.channels[0].size()); ++i)
                peak = std::max(peak, std::abs(outcome.capture.channels[0][i]));

        return peak;
    }

    /// Counts the sign changes of the first output channel between two samples.
    inline std::size_t ZeroCrossings(const Fidelity::RenderOutcome& outcome, std::size_t from, std::size_t to)
    {
        std::size_t count = 0;
        if (!outcome.capture.channels.empty())
        {
            const auto& samples = outcome.capture.channels[0];
            for (std::size_t i = from + 1; i < std::min(to, samples.size()); ++i)
                count += (samples[i - 1] < 0.0f) != (samples[i] < 0.0f) ? 1 : 0;
        }

        return count;
    }

    /// Takes every real channel with a loop played at @p gain.
    inline std::vector<Channel> FillRealChannels(float gain)
    {
        std::vector<Channel> channels;
        for (int i = 0; i < kRealChannelCount; ++i)
            channels.push_back(
                amEngine->Play(amEngine->GetSoundHandle(Fidelity::kPositionalSineName), AmVector3{ 0.0f, 1.0f, 0.0f }, gain));

        return channels;
    }

    /// Counts the Stop events of a channel, and keeps the audio clock of the last one.
    struct StopRecord
    {
        int count = 0;
        AmUInt64 clock = 0;
    };

    inline void RecordStop(ChannelEventInfo info)
    {
        auto* record = static_cast<StopRecord*>(info.m_userData);
        ++record->count;
        record->clock = amEngine->GetAudioClock();
    }
} // namespace SparkyStudios::Audio::Amplitude::Tests
