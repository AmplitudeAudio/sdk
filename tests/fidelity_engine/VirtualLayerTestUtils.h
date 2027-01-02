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
#include <filesystem>
#include <vector>

#include <Core/Engine.h>
#include <Core/Playback/ChannelInternalState.h>
#include <Mixer/Amplimix.h>

#include "EngineRenderUtils.h"

namespace SparkyStudios::Audio::Amplitude::Tests
{
    /// Output samples between two frames of the game.
    constexpr std::uint64_t kFrame = 800;

    /// Frames of each of the two tones, and of a pass of the looped one.
    constexpr AmUInt64 kToneFrames = 12000;

    /// How far from its expected place a layer can be: a voice starts, and publishes its position, block by block.
    constexpr AmUInt64 kTolerance = 1600;

    /// Distances of the attenuated sounds to the listener, which is at the origin.
    constexpr AmReal32 kNear = 50.0f;
    constexpr AmReal32 kFar = 500.0f;

    /// Frames of the 997 Hz loops.
    constexpr AmUInt64 kLoopFrames = 48000;

    /// The virtual channels of the engine, besides the real ones.
    constexpr int kVirtualChannelCount = 100;

    /// Several blocks are rendered between two frames of the game: what the engine only fixes on the next frame is heard.
    inline Fidelity::RenderSettings SmallBlocks(std::uint64_t duration)
    {
        Fidelity::RenderSettings settings;
        settings.configFile = Fidelity::ConfigName("isolated", 256, 48000, ".config.amconfig");
        settings.blockSize = 256;
        settings.durationSamples = duration;
        return settings;
    }

    inline bool IsNear(AmUInt64 value, AmUInt64 expected)
    {
        return (value > expected ? value - expected : expected - value) < kTolerance;
    }

    inline AmVector3 At(AmReal32 distance)
    {
        return { 0.0f, distance, 0.0f };
    }

    /// The largest difference between two samples in a row of the first output channel.
    inline float MaxStep(const Fidelity::RenderOutcome& outcome, std::size_t from, std::size_t to)
    {
        float step = 0.0f;
        if (!outcome.capture.channels.empty())
        {
            const auto& samples = outcome.capture.channels[0];
            for (std::size_t i = from + 1; i < std::min(to, samples.size()); ++i)
                step = std::max(step, std::abs(samples[i] - samples[i - 1]));
        }

        return step;
    }

    inline std::vector<Channel> PlayMany(int count, AmReal32 gain)
    {
        std::vector<Channel> channels;
        for (int i = 0; i < count; ++i)
            channels.push_back(amEngine->Play(amEngine->GetSoundHandle(Fidelity::kPositionalSineName), At(1.0f), gain));

        return channels;
    }

    inline Channel PlayCollection(const char* name, float gain = 0.5f)
    {
        return amEngine->Play(amEngine->GetCollectionHandle(name), kVector3Zero, gain);
    }

    inline void StopAll(const std::vector<Channel>& channels)
    {
        for (const Channel& channel : channels)
            channel.Stop(0.0);
    }

    inline bool IsVirtual(const Channel& channel)
    {
        return channel.GetState()->IsVirtual() && !channel.GetState()->IsReal();
    }

    inline bool IsPromoted(const Channel& channel)
    {
        return !channel.GetState()->IsVirtual() && channel.GetState()->IsReal();
    }

    inline void ListenTo(const Channel& channel, StopRecord& ends, StopRecord& stops)
    {
        channel.On(eChannelEvent_End, &RecordStop, &ends);
        channel.On(eChannelEvent_Stop, &RecordStop, &stops);
    }

    /// The sounds played by the voices of a real channel. Voices on their way out are left out.
    inline std::vector<AmSoundID> VoiceSounds(const Channel& channel)
    {
        const RealChannel& real = channel.GetState()->GetRealChannel();

        std::vector<AmSoundID> sounds;
        for (const AmUInt32 layer : real.GetMixerLayerIds())
            if (!real.IsLayerStopping(layer))
                sounds.push_back(real.GetSoundInstance(layer)->GetSound()->GetId());

        return sounds;
    }

    /// The source frames the voices of a real channel are at, sorted. Voices on their way out are left out.
    inline std::vector<AmUInt64> VoiceFrames(const Channel& channel)
    {
        const RealChannel& real = channel.GetState()->GetRealChannel();
        const AmplimixImpl* mixer = static_cast<EngineImpl*>(amEngine)->GetMixer();

        std::vector<AmUInt64> frames;
        for (const AmUInt32 layer : real.GetMixerLayerIds())
            if (AmUInt64 position = 0; !real.IsLayerStopping(layer) && mixer->GetVoicePosition(real.GetID(), layer, position))
                frames.push_back(position);

        std::ranges::sort(frames);
        return frames;
    }

    /// The source frames the layers of a virtual channel are at, sorted.
    inline std::vector<AmUInt64> VirtualFrames(const Channel& channel)
    {
        std::vector<AmUInt64> frames;
        for (const VirtualLayer& layer : channel.GetState()->GetVirtualLayers())
            frames.push_back(layer.cursor.PositionAt(amEngine->GetAudioClock()));

        std::ranges::sort(frames);
        return frames;
    }

    /// A copy of the assets without some of the files of the sounds.
    class AssetsWithout
    {
    public:
        AssetsWithout(const char* name, const std::vector<const char*>& files)
            : path(std::filesystem::temp_directory_path() / name)
        {
            std::filesystem::remove_all(path);
            std::filesystem::copy(Fidelity::kDefaultAssetsPath, path, std::filesystem::copy_options::recursive);
            for (const char* file : files)
                AM_UNUSED(std::filesystem::remove(path / "data" / "fidelity" / file));
        }

        ~AssetsWithout()
        {
            std::error_code error;
            std::filesystem::remove_all(path, error);
        }

        std::filesystem::path path;
    };
} // namespace SparkyStudios::Audio::Amplitude::Tests
