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

#ifndef _AM_FIDELITY_ASSET_GENERATOR_H
#define _AM_FIDELITY_ASSET_GENERATOR_H

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include <Fidelity/Stimuli.h>

namespace SparkyStudios::Audio::Amplitude::Fidelity
{
    /// Engine name of the looping sine whose pitch the RTPC drives.
    constexpr const char* kGlideSoundName = "fidelity.glide";

    /// Engine name of the 997 Hz loop played as a positional sound (the pan scenarios place it with a location).
    constexpr const char* kPositionalSineName = "fidelity.positional_sine";

    /// Engine name of the looping white noise (white_48000, not in the stimulus catalog) played with HRTF spatialization: the ambisonic
    /// scenarios place it with a location.
    constexpr const char* kHrtfNoiseName = "fidelity.hrtf_noise";

    /// Engine name of the independent stereo pink noise whose spread follows an RTPC.
    constexpr const char* kSpreadSweepSoundName = "fidelity.spread_sweep";

    /// Engine name of the RTPC the spread sweep's spread curve follows (0 - 360).
    constexpr const char* kSpreadRtpcName = "fidelity_spread";

    /// Engine name of the RTPC the glide sound's pitch curve follows.
    constexpr const char* kGlideRtpcName = "fidelity_pitch";

    /// Engine names of two short, distinct 2D tones (on the buses "duck_hard" and "duck_soft"), and of the play-all collection
    /// that plays the first, then the second.
    constexpr const char* kFirstToneName = "fidelity.tone_a";
    constexpr const char* kSecondToneName = "fidelity.tone_b";
    constexpr const char* kPlayAllCollectionName = "fidelity.play_all";

    /// Same as the play-all collection, with a sound that cannot start (3 channels) between the two tones.
    constexpr const char* kPlayAllWithBrokenSoundName = "fidelity.play_all_broken";

    /// Same as the play-all collection, with the first tone only, whose entry has its own gain and pitch.
    constexpr const char* kCollectionEntryName = "fidelity.collection_entry";
    constexpr double kCollectionEntryGain = 0.25;
    constexpr double kCollectionEntryPitch = 2.0;

    /// Same collection, with the two tones streamed.
    constexpr const char* kStreamedPlayAllCollectionName = "fidelity.play_all_streamed";

    /// Engine name of kPositionalSineName, streamed.
    constexpr const char* kStreamedPositionalSineName = "fidelity.positional_sine_stream";

    /// Engine name of a collection that plays one of the two tones, picked at random but never the last one it played.
    constexpr const char* kPlayOneCollectionName = "fidelity.play_one";

    /// Engine name of the first tone played three times in a row.
    constexpr const char* kLoopedToneName = "fidelity.tone_looped";

    /// Length of each of the two tones, in seconds.
    constexpr double kToneSeconds = 0.25;

    /// Engine name of a 2D switch container that follows its switch: a 997 Hz loop for each of its two states.
    constexpr const char* kSwitchContainerName = "fidelity.switch_container";
    /// Same container, but one that only reads its switch when it is played.
    constexpr const char* kOnPlaySwitchContainerName = "fidelity.switch_container_on_play";
    /// kSwitchContainerName, with the first tone, not looped, for its first state.
    constexpr const char* kOneShotSwitchContainerName = "fidelity.switch_container_one_shot";
    /// Same container, with the first tone and the looped one, which lasts longer, both for its first state.
    constexpr const char* kLayeredSwitchContainerName = "fidelity.switch_container_layered";
    /// Same container, with kCollectionEntryName for its first state.
    constexpr const char* kCollectionSwitchContainerName = "fidelity.switch_container_collection";
    /// Same container, with the looped tone and a 997 Hz loop, both for its first state, and each with its own fades. The
    /// loop is also registered to the third state, with other fades.
    constexpr const char* kEntryFadesSwitchContainerName = "fidelity.switch_container_entry_fades";
    /// Same container, where entries share their object. The loop has an entry for the first state, and another one for the
    /// second and third states, which continues between them. The looped tone has two entries for the third state.
    constexpr const char* kSharedSoundSwitchContainerName = "fidelity.switch_container_shared_sound";
    constexpr const char* kSwitchName = "fidelity.switch";
    constexpr const char* kFirstSwitchStateName = "first";
    constexpr const char* kSecondSwitchStateName = "second";
    constexpr const char* kThirdSwitchStateName = "third";

    /// A fade of a switch container entry.
    struct EntryFade
    {
        double milliseconds = 100.0;
        const char* fader = "Linear";
    };

    /// Fades of the entries of kEntryFadesSwitchContainerName in its first state. The fader of the container is Linear.
    constexpr EntryFade kToneFadeIn{ 100.0, "EaseIn" };
    constexpr EntryFade kToneFadeOut{ 200.0, "EaseOut" };
    constexpr EntryFade kLoopFadeIn{ 200.0, "EaseOut" };
    constexpr EntryFade kLoopFadeOut{ 100.0, "EaseIn" };

    /// Engine names of positional objects with the same attenuation: a flat gain of 1 up to kAttenuationDistance, and 0 from there
    /// on. A 997 Hz loop that ducks the "ducked" bus, the same loop streamed, which ducks nothing, a collection that plays one of
    /// two 997 Hz loops, and a switch container that plays two of them together in its first state.
    constexpr const char* kAttenuatedSoundName = "fidelity.attenuated";
    constexpr const char* kStreamedAttenuatedSoundName = "fidelity.attenuated_stream";
    constexpr const char* kAttenuatedCollectionName = "fidelity.attenuated_collection";
    constexpr const char* kAttenuatedSwitchContainerName = "fidelity.attenuated_switch_container";
    constexpr double kAttenuationDistance = 100.0;

    /// Engine names of short 2D tones in every multichannel layout.
    constexpr const char* kQuadToneName = "fidelity.tone_quad";
    constexpr const char* kSurround51ToneName = "fidelity.tone_surround51";
    constexpr const char* kSurround71ToneName = "fidelity.tone_surround71";

    /**
     * @brief Where the generated project (JSON sources) and the compiled assets (with stimulus WAVs) live.
     */
    struct AssetPaths
    {
        std::filesystem::path project;
        std::filesystem::path assets;
    };

    /**
     * @brief A generated engine config: block size in frames and output rate.
     */
    struct ConfigVariant
    {
        std::uint32_t blockSize = 1024;
        std::uint32_t outputRate = 48000;
        /// Output channels: 2 (stereo), 6 (5.1) or 8 (7.1).
        std::uint16_t channels = 2;
        /// Renders through the ambisonic pipeline in BinauralHighQuality mode (needs the HRIR sphere).
        bool ambisonic = false;
    };

    /**
     * @brief Block sizes 256/1024/4096 at 48 kHz and 44.1 kHz.
     */
    [[nodiscard]] std::vector<ConfigVariant> IsolatedConfigVariants();

    /**
     * @brief 5.1 and 7.1 at block 1024, 48 kHz.
     */
    [[nodiscard]] std::vector<ConfigVariant> SurroundConfigVariants();

    /**
     * @brief 5.1, block 1024, 48 kHz, ambisonic.
     */
    [[nodiscard]] std::vector<ConfigVariant> AmbisonicConfigVariants();

    /**
     * @brief "isolated" for stereo, "surround51", "surround71", "ambisonic51".
     */
    [[nodiscard]] std::string ConfigKind(const ConfigVariant& variant);

    /**
     * @brief "fidelity.<kind>.b<blockSize>[.r<rate>]<extension>"; the rate is omitted at 48 kHz.
     */
    [[nodiscard]] std::string ConfigName(
        std::string_view kind, std::uint32_t blockSize, std::uint32_t outputRate, std::string_view extension);

    /**
     * @brief Engine sound name of a stimulus: "fidelity.<name>", with "_stream" for the streamed definition.
     */
    [[nodiscard]] std::string SoundName(const StimulusSpec& spec, bool streamed);

    /**
     * @brief Writes the generated configs, sound definitions and soundbank under paths.project, and the stimulus WAVs
     * under paths.assets/data/fidelity. Unchanged files are not rewritten. Returns false (and reports on stderr) on failure.
     */
    bool GenerateAssets(const AssetPaths& paths);
} // namespace SparkyStudios::Audio::Amplitude::Fidelity

#endif // _AM_FIDELITY_ASSET_GENERATOR_H
