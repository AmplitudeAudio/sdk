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

#include <functional>
#include <vector>

#include <Core/DefinitionVerifier.h>
#include <Core/Engine.h>
#include <Core/EngineInternalState.h>

#include "attenuation_definition_generated.h"
#include "buses_definition_generated.h"
#include "collection_definition_generated.h"
#include "effect_definition_generated.h"
#include "engine_config_definition_generated.h"
#include "event_definition_generated.h"
#include "pipeline_definition_generated.h"
#include "rtpc_definition_generated.h"
#include "sound_bank_definition_generated.h"
#include "sound_definition_generated.h"
#include "switch_container_definition_generated.h"
#include "switch_definition_generated.h"

#include "EngineTestCase.h"
#include "NodeTestCase.h"
#include "TestRegistry.h"

using namespace SparkyStudios::Audio::Amplitude;

namespace SparkyStudios::Audio::Amplitude::Tests
{
    AM_TEST_CASE(EngineTestCase, core_engine, truncated_and_corrupted_assets_are_refused)
    {
    public:
        void Run() override
        {
            Check<AttenuationDefinition>(AM_OS_STRING("attenuators/impact.amattenuation"));
            Check<BusDefinitionList>(AM_OS_STRING("pc.buses.ambus"));
            Check<CollectionDefinition>(AM_OS_STRING("collections/throw_collection_1.amcollection"));
            Check<EffectDefinition>(AM_OS_STRING("effects/equalizer.amfx"));
            Check<EngineConfigDefinition>(AM_OS_STRING("tests.config.amconfig"));
            Check<EventDefinition>(AM_OS_STRING("events/play_throw.amevent"));
            Check<PipelineDefinition>(AM_OS_STRING("pipelines/stereo.ampipeline"));
            Check<RtpcDefinition>(AM_OS_STRING("rtpc/rtpc_player_height.amrtpc"));
            Check<SoundBankDefinition>(AM_OS_STRING("soundbanks/tests.init.ambank"));
            Check<SoundDefinition>(AM_OS_STRING("sounds/tests/test_sound_01.amsound"));
            Check<SwitchContainerDefinition>(AM_OS_STRING("switch_containers/footsteps.amswitchcontainer"));
            Check<SwitchDefinition>(AM_OS_STRING("switches/surface_type.amswitch"));
        }

    private:
        template<typename Definition>
        void Check(const AmOsString& path)
        {
            AmString source;
            AM_EXPECT(LoadFile(_fileSystem->OpenFile(path), &source));
            AM_EXPECT(VerifyDefinition<Definition>(source));
            if (source.empty())
                return;

            const std::vector<AmUInt8> asset(source.begin(), source.end() - 1);

            // Each copy has its own allocation, for the sanitizers to see what is read past its end.
            for (const AmSize size : { asset.size() * 3 / 4, asset.size() / 2, asset.size() / 4, AmSize{ 3 } })
            {
                const std::vector<AmUInt8> truncated(asset.begin(), asset.begin() + static_cast<std::ptrdiff_t>(size));
                AM_EXPECT_NOT(VerifyDefinition<Definition>(truncated.data(), truncated.size()));
            }

            AM_EXPECT_NOT(VerifyDefinition<Definition>(asset.data(), 0));
            AM_EXPECT_NOT(VerifyDefinition<Definition>(nullptr, asset.size()));
            AM_EXPECT_NOT(VerifyDefinition<Definition>(AmString()));

            // Some of these changes only give another valid value: what counts is that nothing crashes.
            AmUInt32 refused = 0;
            for (AmSize i = 0; i < asset.size(); i += 1 + asset.size() / 200)
            {
                std::vector<AmUInt8> corrupted = asset;
                corrupted[i] ^= 0xFF;
                refused += VerifyDefinition<Definition>(corrupted.data(), corrupted.size()) ? 0 : 1;
            }
            AM_EXPECT(refused > 0);
        }
    };

    AM_REGISTER_TEST(core_engine, truncated_and_corrupted_assets_are_refused);

    AM_TEST_CASE(NodeTestCase, core_engine, assets_without_what_the_engine_needs_are_refused)
    {
    public:
        void Run() override
        {
            using Builder = flatbuffers::FlatBufferBuilder;

            // Sounds.
            const auto sound = [](bool path, bool fader, ValueKind gain)
            {
                return [=](Builder& b, Header header)
                {
                    const auto name = b.CreateString("sound");
                    const auto gainValue = CreateRtpcCompatibleValue(b, gain, 1.0f);

                    SoundDefinitionBuilder definition(b);
                    definition.add_header(header);
                    definition.add_id(1);
                    definition.add_name(name);
                    definition.add_gain(gainValue);
                    if (path)
                        definition.add_path(name);
                    if (fader)
                        definition.add_fader(name);
                    return definition.Finish();
                };
            };
            AM_EXPECT(Verify<SoundDefinition>(SoundDefinitionIdentifier(), sound(true, true, ValueKind_Static)));
            AM_EXPECT_NOT(Verify<SoundDefinition>(SoundDefinitionIdentifier(), sound(false, true, ValueKind_Static)));
            AM_EXPECT_NOT(Verify<SoundDefinition>(SoundDefinitionIdentifier(), sound(true, false, ValueKind_Static)));
            AM_EXPECT_NOT(Verify<SoundDefinition>(SoundDefinitionIdentifier(), sound(true, true, ValueKind_RTPC)));

            // The version of the format, and the type.
            const auto valid = sound(true, true, ValueKind_Static);
            const char* identifier = SoundDefinitionIdentifier();
            AM_EXPECT(Verify<SoundDefinition>(identifier, valid, AM_DATA_FORMAT_MIN_VERSION));
            AM_EXPECT_NOT(Verify<SoundDefinition>(identifier, valid, 0));
            AM_EXPECT_NOT(Verify<SoundDefinition>(identifier, valid, AM_DATA_FORMAT_VERSION + 1));
            AM_EXPECT_NOT(Verify<SoundDefinition>(
                identifier,
                [&](Builder& b, Header)
                {
                    return valid(b, 0);
                }));
            AM_EXPECT_NOT(Verify<SoundDefinition>(EventDefinitionIdentifier(), valid));
            AM_EXPECT_NOT(Verify<SoundDefinition>(nullptr, valid));

            // An asset needs a name.
            AM_EXPECT_NOT(Verify<EventDefinition>(EventDefinitionIdentifier(),
                [](Builder& b, Header header)
                {
                    EventDefinitionBuilder definition(b);
                    definition.add_header(header);
                    definition.add_id(1);
                    return definition.Finish();
                }));

            // Collections.
            const auto collection = [](CollectionEntry type)
            {
                return [=](Builder& b, Header header)
                {
                    const auto name = b.CreateString("collection");
                    const auto types = b.CreateVector(std::vector<uint8_t>{ static_cast<uint8_t>(type) });
                    const auto sounds = b.CreateVector(std::vector{ CreateRandomSchedulerCollectionEntry(b, 1).Union() });

                    CollectionDefinitionBuilder definition(b);
                    definition.add_header(header);
                    definition.add_id(1);
                    definition.add_name(name);
                    definition.add_fader(name);
                    definition.add_sounds_type(types);
                    definition.add_sounds(sounds);
                    return definition.Finish();
                };
            };
            AM_EXPECT(Verify<CollectionDefinition>(CollectionDefinitionIdentifier(), collection(CollectionEntry_Random)));
            AM_EXPECT_NOT(Verify<CollectionDefinition>(CollectionDefinitionIdentifier(), collection(CollectionEntry_NONE)));
            AM_EXPECT_NOT(Verify<CollectionDefinition>(CollectionDefinitionIdentifier(), collection(static_cast<CollectionEntry>(42))));

            // Switch containers.
            const auto switchContainer = [](const char* fader)
            {
                return [=](Builder& b, Header header)
                {
                    const auto name = b.CreateString("switch_container");
                    const auto states = b.CreateVector(std::vector<uint64_t>{ 1 });
                    const auto fade = CreateFadeTransitionSettings(b, 0.1, b.CreateString(fader));

                    SwitchContainerEntryBuilder entry(b);
                    entry.add_fade_in(fade);
                    entry.add_fade_out(fade);
                    entry.add_switch_states(states);
                    const auto entries = b.CreateVector(std::vector{ entry.Finish() });

                    SwitchContainerDefinitionBuilder definition(b);
                    definition.add_header(header);
                    definition.add_id(1);
                    definition.add_name(name);
                    definition.add_fader(name);
                    definition.add_entries(entries);
                    return definition.Finish();
                };
            };
            AM_EXPECT(Verify<SwitchContainerDefinition>(SwitchContainerDefinitionIdentifier(), switchContainer("Linear")));
            AM_EXPECT_NOT(Verify<SwitchContainerDefinition>(SwitchContainerDefinitionIdentifier(), switchContainer("no such fader")));

            // The builder asserts on a missing required field in debug builds, so the states are removed from a valid asset.
            Builder container;
            const Header header = CreateDataHeader(container, static_cast<DataFormatVersion>(AM_DATA_FORMAT_VERSION));
            container.Finish(switchContainer("Linear")(container, header), SwitchContainerDefinitionIdentifier());
            const auto* entry = GetSwitchContainerDefinition(container.GetBufferPointer())->entries()->Get(0);
            const auto* vtable = reinterpret_cast<const flatbuffers::Table*>(entry)->GetVTable();
            flatbuffers::WriteScalar<flatbuffers::voffset_t>(
                const_cast<AmUInt8*>(vtable) + SwitchContainerEntry::VT_SWITCH_STATES, 0);
            AM_EXPECT_NOT(VerifyDefinition<SwitchContainerDefinition>(container.GetBufferPointer(), container.GetSize()));

            // Events.
            const auto event = [](EventActionRunningMode mode, std::vector<EventActionType> types, bool hasTargets,
                                  std::vector<float> values = {})
            {
                return [=](Builder& b, Header header)
                {
                    const auto name = b.CreateString("event");
                    const auto targets = b.CreateVector(hasTargets ? std::vector<uint64_t>{ 1000 } : std::vector<uint64_t>{});
                    const auto parameters = b.CreateVector(values);

                    std::vector<flatbuffers::Offset<EventActionDefinition>> actions;
                    for (const EventActionType type : types)
                        actions.push_back(CreateEventActionDefinition(b, type, true, targets, Scope_Entity, parameters));
                    const auto list = b.CreateVector(actions);

                    EventDefinitionBuilder definition(b);
                    definition.add_header(header);
                    definition.add_id(1);
                    definition.add_name(name);
                    definition.add_run_mode(mode);
                    definition.add_actions(list);
                    return definition.Finish();
                };
            };
            AM_EXPECT(Verify<EventDefinition>(
                EventDefinitionIdentifier(), event(EventActionRunningMode_Sequential, { EventActionType_Wait }, false, { 1000.0f })));
            AM_EXPECT(Verify<EventDefinition>(EventDefinitionIdentifier(), event(EventActionRunningMode_Parallel, {}, true)));
            AM_EXPECT_NOT(Verify<EventDefinition>(
                EventDefinitionIdentifier(), event(EventActionRunningMode_Sequential, { EventActionType_Wait }, true)));
            AM_EXPECT_NOT(Verify<EventDefinition>(
                EventDefinitionIdentifier(), event(EventActionRunningMode_Sequential, {}, true)));
            AM_EXPECT(Verify<EventDefinition>(
                EventDefinitionIdentifier(), event(EventActionRunningMode_Parallel, { EventActionType_Seek }, true, { 500.0f })));
            AM_EXPECT_NOT(Verify<EventDefinition>(
                EventDefinitionIdentifier(), event(EventActionRunningMode_Parallel, { EventActionType_Seek }, true)));

            // Effects.
            AM_EXPECT_NOT(Verify<EffectDefinition>(EffectDefinitionIdentifier(),
                [](Builder& b, Header header)
                {
                    const auto name = b.CreateString("effect");
                    EffectDefinitionBuilder definition(b);
                    definition.add_header(header);
                    definition.add_id(1);
                    definition.add_name(name);
                    return definition.Finish();
                }));

            // Attenuations.
            const auto attenuation = [](const char* fader, bool completeCurve, bool completeShape, bool completeAir, bool hasShape = true)
            {
                return [=](Builder& b, Header header)
                {
                    const auto name = b.CreateString("attenuation");
                    const auto faderName = b.CreateString(fader);

                    const CurvePointDefinition start(0.0, 1.0f);
                    const CurvePointDefinition end(1.0, 0.0f);
                    CurvePartDefinitionBuilder part(b);
                    part.add_start(&start);
                    if (completeCurve)
                        part.add_end(&end);
                    part.add_fader(faderName);
                    const auto curve = CreateCurveDefinition(b, b.CreateVector(std::vector{ part.Finish() }));

                    const SphereShapeDefinition inner(1.0f);
                    const SphereShapeDefinition outer(2.0f);
                    const auto zone = CreateSphereZoneSettings(b, &inner, completeShape ? &outer : nullptr);
                    AttenuationShapeDefinitionBuilder shapeBuilder(b);
                    shapeBuilder.add_zone_type(ZoneDefinition_Sphere);
                    shapeBuilder.add_zone(zone.Union());
                    const auto shape = shapeBuilder.Finish();

                    const auto coefficients = b.CreateVector(std::vector<float>(completeAir ? 3 : 2, 0.1f));
                    AttenuationAirAbsorptionDefinitionBuilder air(b);
                    air.add_enabled(true);
                    air.add_coefficients(coefficients);
                    const auto airAbsorption = air.Finish();

                    AttenuationDefinitionBuilder definition(b);
                    definition.add_header(header);
                    definition.add_id(1);
                    definition.add_name(name);
                    definition.add_gain_curve(curve);
                    if (hasShape)
                        definition.add_shape(shape);
                    definition.add_air_absorption(airAbsorption);
                    return definition.Finish();
                };
            };
            AM_EXPECT(Verify<AttenuationDefinition>(AttenuationDefinitionIdentifier(), attenuation("Linear", true, true, true)));
            AM_EXPECT_NOT(Verify<AttenuationDefinition>(AttenuationDefinitionIdentifier(), attenuation("no such fader", true, true, true)));
            AM_EXPECT_NOT(Verify<AttenuationDefinition>(AttenuationDefinitionIdentifier(), attenuation("Linear", false, true, true)));
            AM_EXPECT_NOT(Verify<AttenuationDefinition>(AttenuationDefinitionIdentifier(), attenuation("Linear", true, false, true)));
            AM_EXPECT_NOT(Verify<AttenuationDefinition>(AttenuationDefinitionIdentifier(), attenuation("Linear", true, true, false)));
            AM_EXPECT_NOT(Verify<AttenuationDefinition>(AttenuationDefinitionIdentifier(), attenuation("Linear", true, true, true, false)));

            // RTPC.
            const auto rtpc = [](bool enabled)
            {
                return [=](Builder& b, Header header)
                {
                    const auto name = b.CreateString("rtpc");
                    const auto fade = CreateRtpcFadingSettings(b, enabled);
                    RtpcDefinitionBuilder definition(b);
                    definition.add_header(header);
                    definition.add_id(1);
                    definition.add_name(name);
                    definition.add_fade_settings(fade);
                    return definition.Finish();
                };
            };
            AM_EXPECT(Verify<RtpcDefinition>(RtpcDefinitionIdentifier(), rtpc(false)));
            AM_EXPECT_NOT(Verify<RtpcDefinition>(RtpcDefinitionIdentifier(), rtpc(true)));

            // Switches.
            AM_EXPECT_NOT(Verify<SwitchDefinition>(SwitchDefinitionIdentifier(),
                [](Builder& b, Header header)
                {
                    const auto name = b.CreateString("switch");
                    const auto states = b.CreateVector(std::vector{ CreateSwitchStateDefinition(b, 1) });
                    SwitchDefinitionBuilder definition(b);
                    definition.add_header(header);
                    definition.add_id(1);
                    definition.add_name(name);
                    definition.add_states(states);
                    return definition.Finish();
                }));

            // Pipelines.
            const auto pipeline = [](bool nodes)
            {
                return [=](Builder& b, Header header)
                {
                    const auto name = b.CreateString("pipeline");
                    const auto list = b.CreateVector(std::vector{ PipelineNodeDefinitionBuilder(b).Finish() });
                    PipelineDefinitionBuilder definition(b);
                    definition.add_header(header);
                    definition.add_id(1);
                    definition.add_name(name);
                    if (nodes)
                        definition.add_nodes(list);
                    return definition.Finish();
                };
            };
            AM_EXPECT_NOT(Verify<PipelineDefinition>(PipelineDefinitionIdentifier(), pipeline(false)));
            AM_EXPECT_NOT(Verify<PipelineDefinition>(PipelineDefinitionIdentifier(), pipeline(true)));

            // Sound banks and buses.
            AM_EXPECT_NOT(Verify<SoundBankDefinition>(SoundBankDefinitionIdentifier(),
                [](Builder& b, Header header)
                {
                    const auto name = b.CreateString("bank");
                    SoundBankDefinitionBuilder definition(b);
                    definition.add_header(header);
                    definition.add_id(1);
                    definition.add_name(name);
                    return definition.Finish();
                }));

            const auto buses = [](bool list, bool name, bool fader)
            {
                return [=](Builder& b, Header header)
                {
                    const auto text = b.CreateString("Linear");
                    BusDefinitionBuilder bus(b);
                    if (name)
                        bus.add_name(text);
                    if (fader)
                        bus.add_fader(text);
                    const auto items = b.CreateVector(std::vector{ bus.Finish() });

                    BusDefinitionListBuilder definition(b);
                    definition.add_header(header);
                    if (list)
                        definition.add_buses(items);
                    return definition.Finish();
                };
            };
            AM_EXPECT(Verify<BusDefinitionList>(BusDefinitionListIdentifier(), buses(true, true, true)));
            AM_EXPECT_NOT(Verify<BusDefinitionList>(BusDefinitionListIdentifier(), buses(false, true, true)));
            AM_EXPECT_NOT(Verify<BusDefinitionList>(BusDefinitionListIdentifier(), buses(true, false, true)));
            AM_EXPECT_NOT(Verify<BusDefinitionList>(BusDefinitionListIdentifier(), buses(true, true, false)));
        }

    private:
        using Header = flatbuffers::Offset<DataHeader>;

        template<typename Definition, typename Build>
        static bool Verify(const char* identifier, Build&& build, AmUInt32 version = AM_DATA_FORMAT_VERSION)
        {
            flatbuffers::FlatBufferBuilder builder;
            const Header header = CreateDataHeader(builder, static_cast<DataFormatVersion>(version));
            builder.Finish(build(builder, header), identifier);
            return VerifyDefinition<Definition>(builder.GetBufferPointer(), builder.GetSize());
        }
    };

    AM_REGISTER_TEST(core_engine, assets_without_what_the_engine_needs_are_refused);

    AM_TEST_CASE(EngineTestCase, core_engine, broken_sound_banks_leave_nothing_behind)
    {
    public:
        void Run() override
        {
            const auto state = static_cast<EngineImpl*>(amEngine)->GetState();
            amEngine->UnloadSoundBank(AM_OS_STRING("tests.init.ambank"));
            AM_EXPECT(state->effect_map.empty());
            AM_EXPECT(state->rtpc_map.empty());

            // The effect comes before the sound that is not there.
            flatbuffers::FlatBufferBuilder builder;
            const auto empty = builder.CreateVector(std::vector<flatbuffers::Offset<flatbuffers::String>>());
            const auto effects = builder.CreateVector(std::vector{ builder.CreateString("lpf.amfx") });
            const auto sounds =
                builder.CreateVector(std::vector{ builder.CreateString("throw_01.wav.amsound"), builder.CreateString("nothing.amsound") });
            const auto rtpc = builder.CreateVector(std::vector{ builder.CreateString("rtpc_player_height.amrtpc") });
            const auto attenuators = builder.CreateVector(std::vector{ builder.CreateString("impact.amattenuation") });
            const auto name = builder.CreateString("broken");
            const auto header = CreateDataHeader(builder, DataFormatVersion_Current);
            SoundBankDefinitionBuilder bank(builder);
            bank.add_id(987);
            bank.add_name(name);
            bank.add_header(header);
            bank.add_switch_containers(empty);
            bank.add_collections(empty);
            bank.add_events(empty);
            bank.add_switches(empty);
            bank.add_rtpc(rtpc);
            bank.add_effects(effects);
            bank.add_attenuators(attenuators);
            bank.add_sounds(sounds);
            builder.Finish(bank.Finish(), SoundBankDefinitionIdentifier());

            AmBankID id = kAmInvalidObjectId;
            AM_EXPECT_NOT(amEngine->LoadSoundBankFromMemoryView(builder.GetBufferPointer(), builder.GetSize(), id));
            AM_EXPECT_EQ(id, kAmInvalidObjectId);
            AM_EXPECT(state->effect_map.empty());
            AM_EXPECT(state->sound_map.empty());
            AM_EXPECT(state->rtpc_map.empty());
            AM_EXPECT(state->attenuation_map.empty());

            // What is loaded next does not wait for the files of the broken bank.
            amEngine->StartLoadSoundFiles();
            AM_EXPECT(amEngine->TryFinalizeLoadSoundFiles());

            // A bank in memory is checked as well.
            AmString source;
            AM_EXPECT(LoadFile(_fileSystem->OpenFile(AM_OS_STRING("soundbanks/tests.init.ambank")), &source));
            const std::vector<AmUInt8> asset(source.begin(), source.end() - 1);
            const std::vector<AmUInt8> half(asset.begin(), asset.begin() + static_cast<std::ptrdiff_t>(asset.size() / 2));
            AM_EXPECT_NOT(amEngine->LoadSoundBankFromMemoryView(half.data(), half.size(), id));
            AM_EXPECT_NOT(amEngine->LoadSoundBankFromMemoryView(nullptr, asset.size(), id));
            AM_EXPECT_NOT(amEngine->LoadSoundBankFromMemoryView(asset.data(), 0, id));
            AM_EXPECT_NOT(amEngine->HasLoadedSoundBanks());

            // Loaded twice, it has to be unloaded twice.
            AM_EXPECT(amEngine->LoadSoundBankFromMemoryView(asset.data(), asset.size(), id));
            AM_EXPECT_EQ(id, static_cast<AmBankID>(10));
            AmBankID again = kAmInvalidObjectId;
            AM_EXPECT(amEngine->LoadSoundBankFromMemoryView(asset.data(), asset.size(), again));
            AM_EXPECT_EQ(again, id);
            amEngine->UnloadSoundBank(id);
            AM_EXPECT(amEngine->HasLoadedSoundBank(id));
            amEngine->UnloadSoundBank(id);
            AM_EXPECT_NOT(amEngine->HasLoadedSoundBank(id));
        }
    };

    AM_REGISTER_TEST(core_engine, broken_sound_banks_leave_nothing_behind);
} // namespace SparkyStudios::Audio::Amplitude::Tests
