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

#include <SparkyStudios/Audio/Amplitude/Core/Version.h>
#include <SparkyStudios/Audio/Amplitude/IO/Log.h>
#include <SparkyStudios/Audio/Amplitude/Sound/Fader.h>

#include <Core/DefinitionVerifier.h>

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

namespace SparkyStudios::Audio::Amplitude
{
    static_assert(AM_DATA_FORMAT_VERSION == DataFormatVersion_Current, "AM_DATA_FORMAT_VERSION does not match schemas/common.fbs.");
    static_assert(
        AM_DATA_FORMAT_MIN_VERSION == DataFormatMinVersion_MinSupported,
        "AM_DATA_FORMAT_MIN_VERSION does not match schemas/common.fbs.");

    namespace
    {
        template<typename Definition>
        const char* GetIdentifier();

#define AM_DEFINITION_IDENTIFIER(Definition)                                                                                               \
    template<>                                                                                                                             \
    const char* GetIdentifier<Definition>()                                                                                                \
    {                                                                                                                                      \
        return Definition##Identifier();                                                                                                   \
    }

        AM_DEFINITION_IDENTIFIER(AttenuationDefinition)
        AM_DEFINITION_IDENTIFIER(BusDefinitionList)
        AM_DEFINITION_IDENTIFIER(CollectionDefinition)
        AM_DEFINITION_IDENTIFIER(EffectDefinition)
        AM_DEFINITION_IDENTIFIER(EngineConfigDefinition)
        AM_DEFINITION_IDENTIFIER(EventDefinition)
        AM_DEFINITION_IDENTIFIER(PipelineDefinition)
        AM_DEFINITION_IDENTIFIER(RtpcDefinition)
        AM_DEFINITION_IDENTIFIER(SoundBankDefinition)
        AM_DEFINITION_IDENTIFIER(SoundDefinition)
        AM_DEFINITION_IDENTIFIER(SwitchContainerDefinition)
        AM_DEFINITION_IDENTIFIER(SwitchDefinition)

#undef AM_DEFINITION_IDENTIFIER

        bool IsSupportedVersion(const DataHeader* header, const char* name)
        {
            const AmUInt32 version = header != nullptr ? header->format_version() : DataFormatVersion_Unversioned;
            if (version == DataFormatVersion_Unversioned)
            {
                amLogError("The asset '%s' does not tell the version of its format. Compile it with the tools of this SDK.", name);
                return false;
            }

            if (version >= DataFormatMinVersion_MinSupported && version <= DataFormatVersion_Current)
                return true;

            amLogError(
                "The version of the format of the asset '%s' is %u, but this engine supports the versions from %u to %u. Clean "
                "the project, then compile it again with the tools of this SDK.",
                name, version, AM_DATA_FORMAT_MIN_VERSION, AM_DATA_FORMAT_VERSION);

            return false;
        }

        // Each FindMissing() overload returns what the engine reads from a definition without it being there, or nullptr.

        bool IsKnownFader(const flatbuffers::String* name)
        {
            return name != nullptr && Fader::Find(name->str()) != nullptr;
        }

        template<typename T, typename Function>
        const char* FindMissingInEach(const flatbuffers::Vector<flatbuffers::Offset<T>>* items, Function&& findMissing)
        {
            for (flatbuffers::uoffset_t i = 0, l = items != nullptr ? items->size() : 0; i < l; ++i)
                if (const char* missing = findMissing(items->Get(i)); missing != nullptr)
                    return missing;

            return nullptr;
        }

        const char* FindMissing(const CurveDefinition* curve)
        {
            if (curve == nullptr)
                return nullptr;

            return FindMissingInEach(
                curve->parts(),
                [](const CurvePartDefinition* part) -> const char*
                {
                    if (part->start() == nullptr || part->end() == nullptr)
                        return "both ends of a curve part";

                    return IsKnownFader(part->fader()) ? nullptr : "a known fader in a curve part";
                });
        }

        const char* FindMissing(const RtpcCompatibleValue* value)
        {
            if (value == nullptr || value->kind() != ValueKind_RTPC)
                return nullptr;

            return value->rtpc() == nullptr ? "the RTPC of a value" : FindMissing(value->rtpc()->curve());
        }

        template<typename Zone>
        bool IsCompleteZone(const Zone* zone)
        {
            return zone != nullptr && zone->inner() != nullptr && zone->outer() != nullptr;
        }

        const char* FindMissing(const AttenuationShapeDefinition* shape)
        {
            if (shape != nullptr &&
                (IsCompleteZone(shape->zone_as_Cone()) || IsCompleteZone(shape->zone_as_Sphere()) ||
                 IsCompleteZone(shape->zone_as_Box()) || IsCompleteZone(shape->zone_as_Capsule())))
                return nullptr;

            return "a known zone with an inner and an outer shape";
        }

        template<typename... Values>
        const char* FindMissingInValues(const Values*... values)
        {
            const char* missing = nullptr;
            ((missing = missing != nullptr ? missing : FindMissing(values)), ...);
            return missing;
        }

        bool IsKnownTransition(const FadeTransitionSettings* transition)
        {
            return transition != nullptr && IsKnownFader(transition->fader());
        }

        bool HasFaderName(const FadeTransitionSettings* transition)
        {
            return transition != nullptr && transition->fader() != nullptr;
        }

        const char* FindMissing(const AttenuationDefinition* definition)
        {
            if (const auto* air = definition->air_absorption();
                air != nullptr && air->enabled() && (air->coefficients() == nullptr || air->coefficients()->size() < 3))
                return "three air absorption coefficients";

            return FindMissingInValues(definition->shape(), definition->gain_curve(), definition->spread_curve());
        }

        const char* FindMissing(const SoundDefinition* definition)
        {
            if (definition->path() == nullptr)
                return "a path";

            if (definition->fader() == nullptr)
                return "a fader";

            return FindMissingInValues(
                definition->gain(), definition->near_field_gain(), definition->pitch(), definition->priority(), definition->spread());
        }

        const char* FindMissing(const CollectionDefinition* definition)
        {
            if (definition->fader() == nullptr)
                return "a fader";

            // The data of an entry of any other type was not verified.
            const auto* types = definition->sounds_type();
            for (flatbuffers::uoffset_t i = 0, l = types != nullptr ? types->size() : 0; i < l; ++i)
            {
                const char* missing = nullptr;

                switch (types->GetEnum<CollectionEntry>(i))
                {
                case CollectionEntry_Default:
                    {
                        const auto* entry = definition->sounds()->GetAs<DefaultCollectionEntry>(i);
                        missing = FindMissingInValues(entry->gain(), entry->pitch());
                        break;
                    }
                case CollectionEntry_Random:
                    {
                        const auto* entry = definition->sounds()->GetAs<RandomSchedulerCollectionEntry>(i);
                        missing = FindMissingInValues(entry->gain(), entry->pitch());
                        break;
                    }
                case CollectionEntry_Sequence:
                    {
                        const auto* entry = definition->sounds()->GetAs<SequenceSchedulerCollectionEntry>(i);
                        missing = FindMissingInValues(entry->gain(), entry->pitch());
                        break;
                    }
                default:
                    return "a known type for each of its sounds";
                }

                if (missing != nullptr)
                    return missing;
            }

            return FindMissingInValues(definition->priority(), definition->gain(), definition->pitch());
        }

        const char* FindMissing(const SwitchContainerDefinition* definition)
        {
            if (definition->fader() == nullptr)
                return "a fader";

            const char* missing = FindMissingInEach(
                definition->entries(),
                [](const SwitchContainerEntry* entry) -> const char*
                {
                    if (!IsKnownTransition(entry->fade_in()) || !IsKnownTransition(entry->fade_out()))
                        return "a fade in and a fade out with known faders in an entry";

                    if (entry->switch_states() == nullptr)
                        return "the switch states of an entry";

                    return FindMissingInValues(entry->gain(), entry->pitch());
                });

            return missing != nullptr ? missing
                                      : FindMissingInValues(definition->priority(), definition->gain(), definition->pitch());
        }

        const char* FindMissing(const EffectDefinition* definition)
        {
            if (definition->effect() == nullptr)
                return "an effect type";

            return FindMissingInEach(
                definition->parameters(),
                [](const RtpcCompatibleValue* value)
                {
                    return FindMissing(value);
                });
        }

        const char* FindMissing(const RtpcDefinition* definition)
        {
            const auto* fade = definition->fade_settings();
            if (fade == nullptr || !fade->enabled() || (HasFaderName(fade->fade_attack()) && HasFaderName(fade->fade_release())))
                return nullptr;

            return "the faders of its fade settings";
        }

        const char* FindMissing(const SwitchDefinition* definition)
        {
            return FindMissingInEach(
                definition->states(),
                [](const SwitchStateDefinition* state)
                {
                    return state->name() != nullptr ? nullptr : "a name for each state";
                });
        }

        const char* FindMissing(const EventDefinition* definition)
        {
            const auto* actions = definition->actions();
            if (definition->run_mode() == EventActionRunningMode_Sequential && (actions == nullptr || actions->size() == 0))
                return "actions to run one after the other";

            return FindMissingInEach(
                actions,
                [](const EventActionDefinition* action) -> const char*
                {
                    if (action->parameters() != nullptr && action->parameters()->size() > 0)
                        return nullptr;

                    switch (action->type())
                    {
                    case EventActionType_Seek:
                        return "the position of a seek, which is its first parameter";
                    case EventActionType_Wait:
                        return "the time of a wait, which is its first parameter";
                    default:
                        return nullptr;
                    }
                });
        }

        const char* FindMissing(const PipelineDefinition* definition)
        {
            if (definition->nodes() == nullptr)
                return "nodes";

            return FindMissingInEach(
                definition->nodes(),
                [](const PipelineNodeDefinition* node)
                {
                    return node->name() != nullptr ? nullptr : "a name for each node";
                });
        }

        const char* FindMissing(const SoundBankDefinition* definition)
        {
            if (definition->switch_containers() == nullptr || definition->collections() == nullptr || definition->sounds() == nullptr ||
                definition->events() == nullptr || definition->attenuators() == nullptr || definition->switches() == nullptr ||
                definition->rtpc() == nullptr || definition->effects() == nullptr)
                return "one of its lists of assets";

            return nullptr;
        }

        const char* FindMissing(const BusDefinitionList* definition)
        {
            if (definition->buses() == nullptr)
                return "buses";

            return FindMissingInEach(
                definition->buses(),
                [](const BusDefinition* bus) -> const char*
                {
                    if (bus->name() == nullptr)
                        return "a name for each bus";

                    if (bus->fader() == nullptr)
                        return "a fader for each bus";

                    return FindMissingInEach(
                        bus->duck_buses(),
                        [](const DuckBusDefinition* duck)
                        {
                            return HasFaderName(duck->fade_in()) && HasFaderName(duck->fade_out())
                                ? nullptr
                                : "a fade in and a fade out for each duck bus";
                        });
                });
        }

        const char* FindMissing(const EngineConfigDefinition* definition)
        {
            for (const auto* config : { definition->game()->obstruction(), definition->game()->occlusion() })
                if (config != nullptr)
                    if (const char* missing = FindMissingInValues(config->lpf_curve(), config->gain_curve()); missing != nullptr)
                        return missing;

            return nullptr;
        }
    } // namespace

    template<typename Definition>
    bool VerifyDefinition(AmConstVoidPtr data, AmSize size)
    {
        const char* identifier = GetIdentifier<Definition>();

        constexpr AmSize kMinSize = sizeof(flatbuffers::uoffset_t) + flatbuffers::kFileIdentifierLength;
        if (data == nullptr || size < kMinSize || size >= FLATBUFFERS_MAX_BUFFER_SIZE)
        {
            amLogError("The asset is empty, truncated or too large.");
            return false;
        }

        if (flatbuffers::Verifier verifier(static_cast<const uint8_t*>(data), size); !verifier.VerifyBuffer<Definition>(identifier))
        {
            amLogError("The asset is corrupted, or it is not of the expected type.");
            return false;
        }

        const auto* definition = flatbuffers::GetRoot<Definition>(data);

        // Only the buses and the configuration of the engine have no name.
        const char* name = identifier;
        if constexpr (requires { definition->id(); })
            name = definition->name() != nullptr ? definition->name()->c_str() : nullptr;

        if (!IsSupportedVersion(definition->header(), name != nullptr ? name : identifier))
            return false;

        if (name == nullptr)
        {
            amLogError("An asset of type %s has no name.", identifier);
            return false;
        }

        if (const char* missing = FindMissing(definition); missing != nullptr)
        {
            amLogError("The asset '%s' does not have %s.", name, missing);
            return false;
        }

        return true;
    }

    template bool VerifyDefinition<AttenuationDefinition>(AmConstVoidPtr, AmSize);
    template bool VerifyDefinition<BusDefinitionList>(AmConstVoidPtr, AmSize);
    template bool VerifyDefinition<CollectionDefinition>(AmConstVoidPtr, AmSize);
    template bool VerifyDefinition<EffectDefinition>(AmConstVoidPtr, AmSize);
    template bool VerifyDefinition<EngineConfigDefinition>(AmConstVoidPtr, AmSize);
    template bool VerifyDefinition<EventDefinition>(AmConstVoidPtr, AmSize);
    template bool VerifyDefinition<PipelineDefinition>(AmConstVoidPtr, AmSize);
    template bool VerifyDefinition<RtpcDefinition>(AmConstVoidPtr, AmSize);
    template bool VerifyDefinition<SoundBankDefinition>(AmConstVoidPtr, AmSize);
    template bool VerifyDefinition<SoundDefinition>(AmConstVoidPtr, AmSize);
    template bool VerifyDefinition<SwitchContainerDefinition>(AmConstVoidPtr, AmSize);
    template bool VerifyDefinition<SwitchDefinition>(AmConstVoidPtr, AmSize);
} // namespace SparkyStudios::Audio::Amplitude
