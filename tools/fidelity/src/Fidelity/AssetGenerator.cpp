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

#include <Fidelity/AssetGenerator.h>

#include <fstream>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <limits>
#include <sstream>

#include <Fidelity/Wav.h>

namespace SparkyStudios::Audio::Amplitude::Fidelity
{
    namespace
    {
        constexpr std::uint64_t kFirstSoundId = 910000;
        constexpr std::uint64_t kSoundBankId = 910;
        constexpr std::uint64_t kGlideRtpcId = 9101;
        constexpr std::uint64_t kSpreadRtpcId = 9102;
        constexpr std::uint64_t kPlayAllCollectionId = 9201;
        constexpr std::uint64_t kSwitchContainerId = 9202;
        constexpr std::uint64_t kSwitchId = 9203;
        constexpr std::uint64_t kFirstSwitchStateId = 9204;
        constexpr std::uint64_t kSecondSwitchStateId = 9205;
        constexpr std::uint64_t kPlayAllWithBrokenSoundId = 9206;
        constexpr std::uint64_t kOneShotSwitchContainerId = 9207;
        constexpr std::uint64_t kCollectionEntryId = 9208;
        constexpr std::uint64_t kLayeredSwitchContainerId = 9209;
        constexpr std::uint64_t kCollectionSwitchContainerId = 9210;
        constexpr std::uint64_t kThirdSwitchStateId = 9211;
        constexpr std::uint64_t kEntryFadesSwitchContainerId = 9212;
        constexpr std::uint64_t kSharedSoundSwitchContainerId = 9213;
        constexpr std::uint64_t kPlayOneCollectionId = 9214;
        constexpr std::uint64_t kOnPlaySwitchContainerId = 9215;
        constexpr std::uint64_t kStreamedPlayAllCollectionId = 9216;
        constexpr std::uint64_t kAttenuationId = 9217;
        constexpr std::uint64_t kAttenuatedCollectionId = 9218;
        constexpr std::uint64_t kAttenuatedSwitchContainerId = 9219;

        bool WriteIfChanged(const std::filesystem::path& path, std::string_view content)
        {
            {
                std::ifstream existing(path, std::ios::binary);
                if (existing)
                {
                    const std::string current((std::istreambuf_iterator<char>(existing)), std::istreambuf_iterator<char>());
                    if (current == content)
                        return true;
                }
            }

            std::ofstream file(path, std::ios::binary | std::ios::trunc);
            file.write(content.data(), static_cast<std::streamsize>(content.size()));
            if (!file.good())
            {
                std::cerr << "Cannot write " << path.string() << "\n";
                return false;
            }

            return true;
        }

        /// A decimal that reads back as @p value. An ostream's default precision is six significant digits, which would
        /// rewrite the number the engine then loads. std::to_chars needs macOS 13.3 for floating point values.
        std::string JsonNumber(double value)
        {
            std::ostringstream text;
            text << std::setprecision(std::numeric_limits<double>::max_digits10) << value;
            return text.str();
        }

        std::string CurveJson(double y0, double y1)
        {
            std::ostringstream json;
            json << "{ \"parts\": [ { \"start\": { \"x\": 0, \"y\": " << JsonNumber(y0)
                 << " }, \"end\": { \"x\": 1, \"y\": " << JsonNumber(y1) << " }, \"fader\": \"Linear\" } ] }";
            return json.str();
        }

        const char* Pipeline(const ConfigVariant& variant)
        {
            if (variant.ambisonic)
                return "fidelity.ambisonic-surround.ampipeline";

            return variant.channels == 2 ? "fidelity.stereo.ampipeline" : "fidelity.surround.ampipeline";
        }

        std::string ConfigJson(const ConfigVariant& variant)
        {
            std::ostringstream json;
            json << "{\n"
                 << "  \"driver\": \"offline\",\n"
                 << "  \"output\": { \"frequency\": " << variant.outputRate << ", \"buffer_size\": " << variant.channels * variant.blockSize
                 << ", \"format\": \"Float32\", \"channels\": \""
                 << (variant.channels == 8       ? "Surround_7_1"
                         : variant.channels == 6 ? "Surround_5_1"
                                                 : "Stereo")
                 << "\" },\n"
                 << "  \"mixer\": { \"panning_mode\": \"" << (variant.ambisonic ? "BinauralHighQuality" : "Stereo")
                 << "\", \"active_channels\": 50, \"virtual_channels\": 100, "
                 << "\"pipeline\": \"" << Pipeline(variant) << "\" },\n"
                 << (variant.ambisonic ? "  \"hrtf\": { \"amir_file\": \"data/sadie_h12.amir\", \"hrir_sampling\": \"Bilinear\" },\n" : "")
                 << "  \"game\": {\n"
                 << "    \"listener_fetch_mode\": \"Nearest\", \"track_environments\": false, \"listeners\": 100, \"entities\": 4096,\n"
                 << "    \"environments\": 512, \"rooms\": 1024, \"doppler_factor\": 1.0, \"sound_speed\": 343,\n"
                 << "    \"obstruction\": { \"lpf_curve\": " << CurveJson(0, 1) << ", \"gain_curve\": " << CurveJson(1, 1) << " },\n"
                 << "    \"occlusion\": { \"lpf_curve\": " << CurveJson(0, 1) << ", \"gain_curve\": " << CurveJson(1, 0) << " }\n"
                 << "  },\n"
                 << "  \"streaming\": { \"synchronous\": true },\n"
                 << "  \"buses_file\": \"fidelity.buses.ambus\"\n"
                 << "}\n";
            return json.str();
        }

        std::string SoundJson(std::uint64_t id, const StimulusSpec& spec, bool streamed, std::uint64_t bus = 1, int loopCount = 0)
        {
            const bool loop = loopCount > 0 || spec.kind == StimulusKind::LoopSine;
            if (loop && loopCount == 0)
                loopCount = 1000;

            std::ostringstream json;
            json << "{\"id\":" << id << ",\"name\":\"" << SoundName(spec, streamed) << "\",\"effect\":0,"
                 << "\"gain\":{\"kind\":\"Static\",\"value\":1},\"pitch\":{\"kind\":\"Static\",\"value\":" << JsonNumber(spec.pitch)
                 << "},\"bus\":" << bus << ","
                 << "\"priority\":{\"kind\":\"Static\",\"value\":1},\"spatialization\":0,\"attenuation\":0,\"scope\":0,"
                 << "\"fader\":\"Linear\",\"stream\":" << (streamed ? "true" : "false")
                 << ",\"loop\":{\"enabled\":" << (loop ? "true" : "false") << ",\"loop_count\":" << loopCount << "},"
                 << "\"near_field_gain\":{\"kind\":\"Static\",\"value\":0},\"path\":\"fidelity/" << spec.name << ".wav\"}\n";
            return json.str();
        }

        /// The glide sound's pitch curve, and its priority. The engine normalises a curve's x over the RTPC's own value range, so the
        /// identity over [0.25, 4] is a straight run from 0 to 1 in x.
        std::string GlideSoundJson(std::uint64_t id)
        {
            std::ostringstream json;
            json << "{\"id\":" << id << ",\"name\":\"" << kGlideSoundName << "\",\"effect\":0,"
                 << "\"gain\":{\"kind\":\"Static\",\"value\":1},"
                 << "\"pitch\":{\"kind\":\"RTPC\",\"value\":1,\"rtpc\":{\"id\":" << kGlideRtpcId << ",\"curve\":{\"parts\":[{"
                 << "\"start\":{\"x\":0,\"y\":0.25},\"end\":{\"x\":1,\"y\":4},\"fader\":\"Linear\"}]}}},"
                 << "\"bus\":1,\"priority\":{\"kind\":\"RTPC\",\"value\":1,\"rtpc\":{\"id\":" << kGlideRtpcId << ",\"curve\":{\"parts\":[{"
                 << "\"start\":{\"x\":0,\"y\":0},\"end\":{\"x\":1,\"y\":1},\"fader\":\"Linear\"}]}}},"
                 << "\"spatialization\":0,\"attenuation\":0,\"scope\":0,"
                 << "\"fader\":\"Linear\",\"stream\":false,\"loop\":{\"enabled\":true,\"loop_count\":0},"
                 << "\"near_field_gain\":{\"kind\":\"Static\",\"value\":0},\"path\":\"fidelity/loop_sine_48000.wav\"}\n";
            return json.str();
        }

        /// The 997 Hz loop, positional: the pan scenarios place it with a channel location. No attenuation by default.
        std::string PositionalSineJson(
            std::uint64_t id, const char* name, bool streamed = false, std::uint64_t bus = 1, std::uint64_t attenuation = 0)
        {
            std::ostringstream json;
            json << "{\"id\":" << id << ",\"name\":\"" << name << "\",\"effect\":0,"
                 << "\"gain\":{\"kind\":\"Static\",\"value\":1},\"pitch\":{\"kind\":\"Static\",\"value\":1},"
                 << "\"bus\":" << bus
                 << ",\"priority\":{\"kind\":\"Static\",\"value\":1},\"spatialization\":1,\"attenuation\":" << attenuation
                 << ",\"scope\":0,"
                 << "\"fader\":\"Linear\",\"stream\":" << (streamed ? "true" : "false") << ",\"loop\":{\"enabled\":true,\"loop_count\":0},"
                 << "\"near_field_gain\":{\"kind\":\"Static\",\"value\":0},\"path\":\"fidelity/loop_sine_48000.wav\"}\n";
            return json.str();
        }

        /// The seeded white noise (white_48000) loop, HRTF-spatialized, no attenuation: the ambisonic scenarios place it with a location.
        std::string HrtfNoiseJson(std::uint64_t id)
        {
            std::ostringstream json;
            json << "{\"id\":" << id << ",\"name\":\"" << kHrtfNoiseName << "\",\"effect\":0,"
                 << "\"gain\":{\"kind\":\"Static\",\"value\":1},\"pitch\":{\"kind\":\"Static\",\"value\":1},"
                 << "\"bus\":1,\"priority\":{\"kind\":\"Static\",\"value\":1},\"spatialization\":3,\"attenuation\":0,\"scope\":0,"
                 << "\"fader\":\"Linear\",\"stream\":false,\"loop\":{\"enabled\":true,\"loop_count\":0},"
                 << "\"near_field_gain\":{\"kind\":\"Static\",\"value\":0},\"path\":\"fidelity/white_48000.wav\"}\n";
            return json.str();
        }

        /// Independent stereo pink noise, positional, its spread following the fidelity_spread RTPC (identity over 0 - 360).
        std::string SpreadSweepJson(std::uint64_t id)
        {
            std::ostringstream json;
            json << "{\"id\":" << id << ",\"name\":\"" << kSpreadSweepSoundName << "\",\"effect\":0,"
                 << "\"gain\":{\"kind\":\"Static\",\"value\":1},\"pitch\":{\"kind\":\"Static\",\"value\":1},"
                 << "\"bus\":1,\"priority\":{\"kind\":\"Static\",\"value\":1},\"spatialization\":1,\"attenuation\":0,\"scope\":0,"
                 << "\"fader\":\"Linear\",\"stream\":false,\"loop\":{\"enabled\":false,\"loop_count\":0},"
                 << "\"near_field_gain\":{\"kind\":\"Static\",\"value\":0},\"path\":\"fidelity/pink_stereo_independent_48000.wav\","
                 << "\"spread\":{\"kind\":\"RTPC\",\"value\":0,\"rtpc\":{\"id\":" << kSpreadRtpcId << ",\"curve\":{\"parts\":[{"
                 << "\"start\":{\"x\":0,\"y\":0},\"end\":{\"x\":1,\"y\":360},\"fader\":\"Linear\"}]}}}}\n";
            return json.str();
        }

        StimulusSpec ToneSpec(std::string name, std::uint16_t channels, double frequencyHz)
        {
            StimulusSpec spec;
            spec.name = std::move(name);
            spec.channels = channels;
            spec.durationSeconds = kToneSeconds;
            spec.frequencyHz = frequencyHz;
            return spec;
        }

        /// Sounds of the behaviour tests. Not part of StimulusCatalog(), so no scenario gains rows. The first two are the
        /// play-all collection's.
        const std::vector<StimulusSpec>& ToneSpecs()
        {
            static const std::vector<StimulusSpec> specs{
                ToneSpec("tone_a", 1, 500.0),          ToneSpec("tone_b", 1, 2000.0),         ToneSpec("tone_quad", 4, 997.0),
                ToneSpec("tone_surround51", 6, 997.0), ToneSpec("tone_surround71", 8, 997.0), ToneSpec("tone_three_channels", 3, 997.0),
                ToneSpec("tone_looped", 1, 500.0),
            };
            return specs;
        }

        /// What makes a container positional and attenuated, or neither.
        std::string SpatializationJson(bool attenuated)
        {
            return attenuated ? "\"spatialization\":1,\"attenuation\":" + std::to_string(kAttenuationId)
                              : "\"spatialization\":0,\"attenuation\":0";
        }

        std::string AttenuationJson()
        {
            const std::string distance = JsonNumber(kAttenuationDistance);

            std::ostringstream json;
            json << "{\"id\":" << kAttenuationId << ",\"name\":\"fidelity.attenuation\",\"max_distance\":" << distance
                 << ",\"shape\":{\"zone_type\":\"Sphere\",\"zone\":{\"inner\":{\"radius\":" << distance
                 << "},\"outer\":{\"radius\":" << distance << "}},\"max_attenuation_factor\":1},"
                 << "\"gain_curve\":{\"parts\":[{\"start\":{\"x\":0,\"y\":1},\"end\":{\"x\":" << distance
                 << ",\"y\":1},\"fader\":\"Linear\"}]},\"air_absorption\":{\"enabled\":false,\"coefficients\":[]}}\n";
            return json.str();
        }

        std::string CollectionJson(
            std::uint64_t id,
            const char* name,
            const std::vector<std::uint64_t>& soundIds,
            double entryGain,
            double entryPitch,
            const char* playMode,
            const std::string& scheduler,
            const std::string& schedulerConfig,
            bool attenuated = false)
        {
            const auto entry = [&](std::uint64_t sound)
            {
                return "{\"sound\":" + std::to_string(sound) + ",\"gain\":{\"kind\":\"Static\",\"value\":" + JsonNumber(entryGain) +
                    "},\"pitch\":{\"kind\":\"Static\",\"value\":" + JsonNumber(entryPitch) + "}}";
            };

            std::string types;
            std::string entries;
            for (const std::uint64_t sound : soundIds)
            {
                types += (types.empty() ? "\"" : ",\"") + scheduler + "\"";
                entries += (entries.empty() ? "" : ",") + entry(sound);
            }

            std::ostringstream json;
            json << "{\"id\":" << id << ",\"name\":\"" << name << "\",\"effect\":0,"
                 << "\"gain\":{\"kind\":\"Static\",\"value\":1},\"pitch\":{\"kind\":\"Static\",\"value\":1},"
                 << "\"bus\":1,\"priority\":{\"kind\":\"Static\",\"value\":1}," << SpatializationJson(attenuated) << ",\"scope\":0,"
                 << "\"fader\":\"Linear\",\"sounds_type\":[" << types << "],\"sounds\":[" << entries << "],\"play_mode\":\"" << playMode
                 << "\","
                 << "\"scheduler\":{\"mode\":\"" << scheduler << "\",\"config_type\":\"" << scheduler << "\",\"config\":" << schedulerConfig
                 << "}}\n";
            return json.str();
        }

        std::string PlayAllCollectionJson(
            std::uint64_t id, const char* name, const std::vector<std::uint64_t>& soundIds, double entryGain = 1.0, double entryPitch = 1.0)
        {
            return CollectionJson(id, name, soundIds, entryGain, entryPitch, "PlayAll", "Sequence", "{\"end_behavior\":\"Restart\"}");
        }

        std::string SwitchJson()
        {
            std::ostringstream json;
            json << "{\"id\":" << kSwitchId << ",\"name\":\"" << kSwitchName << "\",\"states\":[{\"id\":" << kFirstSwitchStateId
                 << ",\"name\":\"" << kFirstSwitchStateName << "\"},{\"id\":" << kSecondSwitchStateId << ",\"name\":\""
                 << kSecondSwitchStateName << "\"},{\"id\":" << kThirdSwitchStateId << ",\"name\":\"" << kThirdSwitchStateName << "\"}]}\n";
            return json.str();
        }

        struct SwitchEntry
        {
            std::uint64_t sound = 0;
            std::vector<std::uint64_t> states{ kFirstSwitchStateId };
            EntryFade fadeIn;
            EntryFade fadeOut;
            bool continues = false;
        };

        std::string SwitchContainerJson(
            std::uint64_t id,
            const char* name,
            const std::vector<SwitchEntry>& switchEntries,
            const char* updateBehavior = "UpdateOnChange",
            bool attenuated = false)
        {
            const auto fade = [](const EntryFade& settings)
            {
                return "{\"duration\":" + JsonNumber(settings.milliseconds) + ",\"fader\":\"" + settings.fader + "\"}";
            };

            std::string entries;
            for (const SwitchEntry& entry : switchEntries)
            {
                std::string states;
                for (const std::uint64_t state : entry.states)
                    states += (states.empty() ? "" : ",") + std::to_string(state);

                entries += (entries.empty() ? "" : ",") + ("{\"object\":" + std::to_string(entry.sound)) +
                    ",\"continue_between_states\":" + (entry.continues ? "true" : "false") + ",\"fade_in\":" + fade(entry.fadeIn) +
                    ",\"fade_out\":" + fade(entry.fadeOut) +
                    ",\"gain\":{\"kind\":\"Static\",\"value\":1},\"pitch\":{\"kind\":\"Static\",\"value\":1},\"switch_states\":[" + states +
                    "]}";
            }

            std::ostringstream json;
            json << "{\"id\":" << id << ",\"name\":\"" << name << "\",\"effect\":0,"
                 << "\"gain\":{\"kind\":\"Static\",\"value\":1},\"pitch\":{\"kind\":\"Static\",\"value\":1},"
                 << "\"bus\":1,\"priority\":{\"kind\":\"Static\",\"value\":1}," << SpatializationJson(attenuated) << ",\"scope\":0,"
                 << "\"fader\":\"Linear\",\"update_behavior\":\"" << updateBehavior << "\",\"switch_group\":" << kSwitchId
                 << ",\"default_switch_state\":" << kFirstSwitchStateId << ",\"entries\":[" << entries << "]}\n";
            return json.str();
        }
    } // namespace

    std::vector<ConfigVariant> SurroundConfigVariants()
    {
        return { { 1024, 48000, 6 }, { 1024, 48000, 8 } };
    }

    std::vector<ConfigVariant> AmbisonicConfigVariants()
    {
        return { { 1024, 48000, 6, true } };
    }

    std::string ConfigKind(const ConfigVariant& variant)
    {
        if (variant.ambisonic)
            return "ambisonic51";

        return variant.channels == 8 ? "surround71" : variant.channels == 6 ? "surround51" : "isolated";
    }

    std::vector<ConfigVariant> IsolatedConfigVariants()
    {
        std::vector<ConfigVariant> variants;
        for (const std::uint32_t rate : { 48000u, 44100u })
            for (const std::uint32_t block : { 256u, 1024u, 4096u })
                variants.push_back({ block, rate });

        return variants;
    }

    std::string ConfigName(std::string_view kind, std::uint32_t blockSize, std::uint32_t outputRate, std::string_view extension)
    {
        std::string name = "fidelity." + std::string(kind) + ".b" + std::to_string(blockSize);
        if (outputRate != 48000)
            name += ".r" + std::to_string(outputRate);

        return name + std::string(extension);
    }

    std::string SoundName(const StimulusSpec& spec, bool streamed)
    {
        return "fidelity." + spec.name + (streamed ? "_stream" : "");
    }

    bool GenerateAssets(const AssetPaths& paths)
    {
        std::error_code error;
        const std::filesystem::path sounds = paths.project / "sounds" / "fidelity";
        const std::filesystem::path banks = paths.project / "soundbanks";
        const std::filesystem::path rtpcs = paths.project / "rtpc";
        const std::filesystem::path collections = paths.project / "collections";
        const std::filesystem::path switches = paths.project / "switches";
        const std::filesystem::path containers = paths.project / "switch_containers";
        const std::filesystem::path attenuators = paths.project / "attenuators";
        const std::filesystem::path data = paths.assets / "data" / "fidelity";
        for (const auto& directory : { sounds, banks, rtpcs, collections, switches, containers, attenuators, data })
        {
            std::filesystem::create_directories(directory, error);
            if (error)
            {
                std::cerr << "Cannot create " << directory.string() << ": " << error.message() << "\n";
                return false;
            }
        }

        bool ok = true;
        const std::string rtpc = "{\"id\":" + std::to_string(kGlideRtpcId) + ",\"name\":\"" + kGlideRtpcName +
            "\",\"min_value\":0.25,\"max_value\":4,\"default_value\":1,\"fade_settings\":{\"enabled\":false,"
            "\"fade_attack\":{\"duration\":0,\"fader\":\"Linear\"},\"fade_release\":{\"duration\":0,\"fader\":\"Linear\"}}}\n";
        ok = WriteIfChanged(rtpcs / "fidelity_pitch.json", rtpc) && ok;

        const std::string spreadRtpc = "{\"id\":" + std::to_string(kSpreadRtpcId) + ",\"name\":\"" + kSpreadRtpcName +
            "\",\"min_value\":0,\"max_value\":360,\"default_value\":0,\"fade_settings\":{\"enabled\":false,"
            "\"fade_attack\":{\"duration\":0,\"fader\":\"Linear\"},\"fade_release\":{\"duration\":0,\"fader\":\"Linear\"}}}\n";
        ok = WriteIfChanged(rtpcs / "fidelity_spread.json", spreadRtpc) && ok;

        std::vector<ConfigVariant> configs = IsolatedConfigVariants();
        for (const ConfigVariant& variant : SurroundConfigVariants())
            configs.push_back(variant);

        for (const ConfigVariant& variant : AmbisonicConfigVariants())
            configs.push_back(variant);

        for (const ConfigVariant& variant : configs)
            ok = WriteIfChanged(
                     paths.project / ConfigName(ConfigKind(variant), variant.blockSize, variant.outputRate, ".config.json"),
                     ConfigJson(variant)) &&
                ok;

        std::ostringstream bank;
        // The engine reads every list of a soundbank without a null check, so the empty ones are written explicitly.
        bank << "{\"id\":" << kSoundBankId << ",\"name\":\"fidelity\","
             << "\"switch_containers\":[\"fidelity.amswitchcontainer\",\"fidelity_one_shot.amswitchcontainer\","
             << "\"fidelity_layered.amswitchcontainer\",\"fidelity_collection.amswitchcontainer\","
             << "\"fidelity_entry_fades.amswitchcontainer\",\"fidelity_shared_sound.amswitchcontainer\","
             << "\"fidelity_on_play.amswitchcontainer\",\"fidelity_attenuated.amswitchcontainer\"],"
             << "\"collections\":[\"fidelity_play_all.amcollection\",\"fidelity_play_all_broken.amcollection\","
             << "\"fidelity_collection_entry.amcollection\",\"fidelity_play_one.amcollection\","
             << "\"fidelity_play_all_streamed.amcollection\",\"fidelity_attenuated.amcollection\"],"
             << "\"events\":[],\"attenuators\":[\"fidelity.amattenuation\"],\"switches\":[\"fidelity.amswitch\"],"
             << "\"rtpc\":[\"fidelity_pitch.amrtpc\",\"fidelity_spread.amrtpc\"],\"effects\":[],\"sounds\":[";

        std::uint64_t loopSoundId = 0;
        const std::vector<StimulusSpec>& catalog = StimulusCatalog();
        for (std::size_t i = 0; i < catalog.size(); ++i)
        {
            const StimulusSpec& spec = catalog[i];
            for (const bool streamed : { false, true })
            {
                const std::uint64_t id = kFirstSoundId + 2 * i + (streamed ? 1 : 0);
                const std::string file = spec.name + (streamed ? "_stream" : "");
                if (file == "loop_sine_48000")
                    loopSoundId = id;

                ok = WriteIfChanged(sounds / (file + ".json"), SoundJson(id, spec, streamed)) && ok;
                bank << (i == 0 && !streamed ? "" : ",") << "\"fidelity/" << file << ".amsound\"";
            }

            const std::vector<char> wav = EncodeWavFloat32(spec.sampleRate, spec.channels, RenderStimulusInterleaved(spec));
            ok = WriteIfChanged(data / (spec.name + ".wav"), std::string_view(wav.data(), wav.size())) && ok;
        }

        // The glide sound carries no catalog spec: its pitch comes from the RTPC at run time.
        ok = WriteIfChanged(sounds / "glide.json", GlideSoundJson(kFirstSoundId + 2 * catalog.size())) && ok;

        ok = WriteIfChanged(
                 sounds / "positional_sine.json", PositionalSineJson(kFirstSoundId + 2 * catalog.size() + 1, kPositionalSineName)) &&
            ok;
        ok = WriteIfChanged(sounds / "spread_sweep.json", SpreadSweepJson(kFirstSoundId + 2 * catalog.size() + 2)) && ok;

        const StimulusSpec& white = WhiteNoiseSpec();
        const std::vector<char> whiteWav = EncodeWavFloat32(white.sampleRate, white.channels, RenderStimulusInterleaved(white));
        ok = WriteIfChanged(data / (white.name + ".wav"), std::string_view(whiteWav.data(), whiteWav.size())) && ok;
        ok = WriteIfChanged(sounds / "hrtf_noise.json", HrtfNoiseJson(kFirstSoundId + 2 * catalog.size() + 3)) && ok;

        const std::uint64_t firstToneId = kFirstSoundId + 2 * catalog.size() + 4;
        for (std::size_t i = 0; i < ToneSpecs().size(); ++i)
        {
            const StimulusSpec& spec = ToneSpecs()[i];
            const std::vector<char> wav = EncodeWavFloat32(spec.sampleRate, spec.channels, RenderStimulusInterleaved(spec));
            ok = WriteIfChanged(data / (spec.name + ".wav"), std::string_view(wav.data(), wav.size())) && ok;
            const int loopCount = "fidelity." + spec.name == kLoopedToneName ? 3 : 0;
            ok =
                WriteIfChanged(sounds / (spec.name + ".json"), SoundJson(firstToneId + i, spec, false, i < 2 ? 2 + i : 1, loopCount)) && ok;
            bank << ",\"fidelity/" << spec.name << ".amsound\"";
        }

        const std::uint64_t streamedToneId = firstToneId + ToneSpecs().size();
        for (std::size_t i = 0; i < 2; ++i)
        {
            const StimulusSpec& spec = ToneSpecs()[i];
            ok = WriteIfChanged(sounds / (spec.name + "_stream.json"), SoundJson(streamedToneId + i, spec, true)) && ok;
            bank << ",\"fidelity/" << spec.name << "_stream.amsound\"";
        }

        ok = WriteIfChanged(
                 sounds / "positional_sine_stream.json", PositionalSineJson(streamedToneId + 2, kStreamedPositionalSineName, true)) &&
            ok;
        bank << ",\"fidelity/positional_sine_stream.amsound\"";

        const std::string playAllStreamed =
            PlayAllCollectionJson(kStreamedPlayAllCollectionId, kStreamedPlayAllCollectionName, { streamedToneId, streamedToneId + 1 });
        ok = WriteIfChanged(collections / "fidelity_play_all_streamed.json", playAllStreamed) && ok;

        const std::string playAll = PlayAllCollectionJson(kPlayAllCollectionId, kPlayAllCollectionName, { firstToneId, firstToneId + 1 });
        const std::string playAllWithBrokenSound = PlayAllCollectionJson(
            kPlayAllWithBrokenSoundId, kPlayAllWithBrokenSoundName, { firstToneId, firstToneId + 5, firstToneId + 1 });
        const std::string collectionEntry =
            PlayAllCollectionJson(kCollectionEntryId, kCollectionEntryName, { firstToneId }, kCollectionEntryGain, kCollectionEntryPitch);
        ok = WriteIfChanged(collections / "fidelity_collection_entry.json", collectionEntry) && ok;
        ok = WriteIfChanged(collections / "fidelity_play_all.json", playAll) && ok;
        const std::string playOne = CollectionJson(
            kPlayOneCollectionId, kPlayOneCollectionName, { firstToneId, firstToneId + 1 }, 1.0, 1.0, "PlayOne", "Random",
            "{\"avoid_repeat\":true,\"repeat_count\":1}");
        ok = WriteIfChanged(collections / "fidelity_play_one.json", playOne) && ok;
        ok = WriteIfChanged(collections / "fidelity_play_all_broken.json", playAllWithBrokenSound) && ok;
        ok = WriteIfChanged(switches / "fidelity.json", SwitchJson()) && ok;

        const std::uint64_t otherLoopId = kFirstSoundId + 2 * catalog.size();
        const std::string container =
            SwitchContainerJson(kSwitchContainerId, kSwitchContainerName, { { loopSoundId }, { otherLoopId, { kSecondSwitchStateId } } });
        const std::string oneShotContainer = SwitchContainerJson(
            kOneShotSwitchContainerId, kOneShotSwitchContainerName, { { firstToneId }, { loopSoundId, { kSecondSwitchStateId } } });
        ok = WriteIfChanged(containers / "fidelity.json", container) && ok;
        ok = WriteIfChanged(containers / "fidelity_one_shot.json", oneShotContainer) && ok;

        const std::string layeredContainer =
            SwitchContainerJson(kLayeredSwitchContainerId, kLayeredSwitchContainerName, { { firstToneId }, { firstToneId + 6 } });
        ok = WriteIfChanged(containers / "fidelity_layered.json", layeredContainer) && ok;

        const std::string collectionContainer = SwitchContainerJson(
            kCollectionSwitchContainerId, kCollectionSwitchContainerName,
            { { kCollectionEntryId }, { loopSoundId, { kSecondSwitchStateId } } });
        ok = WriteIfChanged(containers / "fidelity_collection.json", collectionContainer) && ok;

        const std::string entryFadesContainer = SwitchContainerJson(
            kEntryFadesSwitchContainerId, kEntryFadesSwitchContainerName,
            { { firstToneId + 6, { kFirstSwitchStateId }, kToneFadeIn, kToneFadeOut },
              { loopSoundId, { kFirstSwitchStateId }, kLoopFadeIn, kLoopFadeOut },
              { loopSoundId, { kThirdSwitchStateId }, { 20.0, "Linear" }, { 20.0, "Linear" } } });
        ok = WriteIfChanged(containers / "fidelity_entry_fades.json", entryFadesContainer) && ok;

        const std::string sharedSoundContainer = SwitchContainerJson(
            kSharedSoundSwitchContainerId, kSharedSoundSwitchContainerName,
            { { loopSoundId, { kFirstSwitchStateId } },
              { loopSoundId, { kSecondSwitchStateId, kThirdSwitchStateId }, {}, {}, true },
              { firstToneId + 6, { kThirdSwitchStateId } },
              { firstToneId + 6, { kThirdSwitchStateId } } });
        ok = WriteIfChanged(containers / "fidelity_shared_sound.json", sharedSoundContainer) && ok;

        const std::string onPlayContainer = SwitchContainerJson(
            kOnPlaySwitchContainerId, kOnPlaySwitchContainerName, { { loopSoundId }, { otherLoopId, { kSecondSwitchStateId } } },
            "UpdateOnPlay");
        ok = WriteIfChanged(containers / "fidelity_on_play.json", onPlayContainer) && ok;

        const std::string attenuatedSound = PositionalSineJson(streamedToneId + 3, kAttenuatedSoundName, false, 2, kAttenuationId);
        const std::string streamedAttenuatedSound =
            PositionalSineJson(streamedToneId + 4, kStreamedAttenuatedSoundName, true, 1, kAttenuationId);
        const std::string attenuatedCollection = CollectionJson(
            kAttenuatedCollectionId, kAttenuatedCollectionName, { loopSoundId, otherLoopId }, 1.0, 1.0, "PlayOne", "Random",
            "{\"avoid_repeat\":true,\"repeat_count\":1}", true);
        const std::string attenuatedContainer = SwitchContainerJson(
            kAttenuatedSwitchContainerId, kAttenuatedSwitchContainerName, { { loopSoundId }, { otherLoopId } }, "UpdateOnChange", true);
        ok = WriteIfChanged(attenuators / "fidelity.json", AttenuationJson()) && ok;
        ok = WriteIfChanged(sounds / "attenuated.json", attenuatedSound) && ok;
        ok = WriteIfChanged(sounds / "attenuated_stream.json", streamedAttenuatedSound) && ok;
        ok = WriteIfChanged(collections / "fidelity_attenuated.json", attenuatedCollection) && ok;
        ok = WriteIfChanged(containers / "fidelity_attenuated.json", attenuatedContainer) && ok;
        bank << ",\"fidelity/attenuated.amsound\",\"fidelity/attenuated_stream.amsound\"";

        bank << ",\"fidelity/glide.amsound\",\"fidelity/positional_sine.amsound\",\"fidelity/spread_sweep.amsound\","
             << "\"fidelity/hrtf_noise.amsound\"]}\n";
        ok = WriteIfChanged(banks / "fidelity.json", bank.str()) && ok;
        return ok;
    }
} // namespace SparkyStudios::Audio::Amplitude::Fidelity
