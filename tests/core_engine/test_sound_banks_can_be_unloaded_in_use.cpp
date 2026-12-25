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

#include <chrono>
#include <vector>

#include <Core/Engine.h>
#include <Core/EngineInternalState.h>
#include <Core/EnvironmentInternalState.h>
#include <Core/Playback/ChannelInternalState.h>
#include <Sound/Sound.h>

#include "sound_bank_definition_generated.h"

#include "EngineTestCase.h"
#include "TestRegistry.h"

using namespace SparkyStudios::Audio::Amplitude;

namespace SparkyStudios::Audio::Amplitude::Tests
{
    AM_TEST_CASE(EngineTestCase, core_engine, sound_bank_can_be_unloaded_while_its_files_load)
    {
    public:
        void Run() override
        {
            for (int i = 0; i < 20; ++i)
            {
                AM_EXPECT(amEngine->LoadSoundBank(AM_OS_STRING("sample_01.ambank")));
                amEngine->StartLoadSoundFiles();
                amEngine->UnloadSoundBank(AM_OS_STRING("sample_01.ambank"));

                AM_EXPECT_NOT(amEngine->HasLoadedSoundBank(AM_OS_STRING("sample_01.ambank")));
                AM_EXPECT(amEngine->TryFinalizeLoadSoundFiles());
            }

            // Another bank can be loaded while the files of the first one are.
            AM_EXPECT(amEngine->LoadSoundBank(AM_OS_STRING("sample_01.ambank")));
            amEngine->StartLoadSoundFiles();
            AM_EXPECT(amEngine->LoadSoundBank(AM_OS_STRING("sample_02.ambank")));
            amEngine->StartLoadSoundFiles();

            // So can the engine be shut down.
            AM_EXPECT(Deinitialize());
        }
    };

    AM_REGISTER_TEST(core_engine, sound_bank_can_be_unloaded_while_its_files_load);

    AM_TEST_CASE(EngineTestCase, core_engine, shared_sounds_load_when_their_first_bank_is_gone)
    {
    public:
        void Run() override
        {
            amEngine->UnloadSoundBank(AM_OS_STRING("tests.init.ambank"));

            // Both banks have the sounds of this collection.
            AM_EXPECT(amEngine->LoadSoundBank(AM_OS_STRING("sample_02.ambank")));
            AM_EXPECT(amEngine->LoadSoundBank(AM_OS_STRING("tests.init.ambank")));
            amEngine->UnloadSoundBank(AM_OS_STRING("sample_02.ambank"));

            amEngine->StartLoadSoundFiles();
            while (!amEngine->TryFinalizeLoadSoundFiles())
                Thread::Sleep(1);

            const Channel channel = amEngine->Play(amEngine->GetCollectionHandle("throw_collection_1"));
            AM_EXPECT(WaitUntil(
                [&]()
                {
                    return channel.Playing();
                }));
        }
    };

    AM_REGISTER_TEST(core_engine, shared_sounds_load_when_their_first_bank_is_gone);

    AM_TEST_CASE(EngineTestCase, core_engine, unloading_a_bank_stops_its_collections_without_waiting)
    {
    public:
        void Run() override
        {
            int stops = 0;
            Channel channel = amEngine->Play(amEngine->GetCollectionHandle("throw_collection_1"));
            channel.On(
                eChannelEvent_Stop,
                [this, &stops](ChannelEventInfo info)
                {
                    ++stops;
                    AM_EXPECT(info.m_source == nullptr);
                });

            AM_EXPECT(WaitUntil(
                [&]()
                {
                    return channel.Playing();
                }));

            // A paused engine does not finish its voices: nothing may wait for them.
            amEngine->Pause(true);
            Thread::Sleep(100);

            const auto start = std::chrono::steady_clock::now();
            amEngine->UnloadSoundBank(AM_OS_STRING("tests.init.ambank"));
            AM_EXPECT(std::chrono::steady_clock::now() - start < std::chrono::seconds(1));
            AM_EXPECT_NOT(channel.Playing());
            AM_EXPECT(channel.GetState()->GetChannelStateId() != channel.GetId());

            amEngine->Pause(false);

            // The last voice releases the sound and the attenuation the bank left to it.
            const auto state = static_cast<EngineImpl*>(amEngine)->GetState();
            AM_EXPECT(WaitUntil(
                [&]()
                {
                    return state->sound_map.empty() && state->attenuation_map.empty();
                }));

            AM_EXPECT_EQ(stops, 1);
        }
    };

    AM_REGISTER_TEST(core_engine, unloading_a_bank_stops_its_collections_without_waiting);

    AM_TEST_CASE(EngineTestCase, core_engine, rtpc_outlives_its_bank_while_a_value_follows_it)
    {
    public:
        void Run() override
        {
            const RtpcHandle rtpc = amEngine->GetRtpcHandle("rtpc_player_height");
            AM_EXPECT(rtpc != nullptr);
            if (rtpc == nullptr)
                return;

            CurvePart part;
            part.SetStart({ 0.0, 0.0f });
            part.SetEnd({ 1.0, 1.0f });
            part.SetFader("Linear");

            const auto curve = std::make_shared<Curve>();
            curve->Initialize(std::vector<CurvePart>{ part });

            {
                RtpcValue value;
                value.Init(rtpc, curve);

                amEngine->UnloadSoundBank(AM_OS_STRING("tests.init.ambank"));

                // The game still controls it.
                AM_EXPECT(amEngine->GetRtpcHandle("rtpc_player_height") == rtpc);

                amEngine->SetRtpcValue("rtpc_player_height", rtpc->GetMaxValue());
                AM_EXPECT(std::abs(value.GetValue() - 1.0f) < 1e-3f);

                amEngine->SetRtpcValue("rtpc_player_height", rtpc->GetMinValue());
                AM_EXPECT(std::abs(value.GetValue()) < 1e-3f);
            }

            // Nothing follows it anymore: it goes with the next bank unloaded.
            AM_EXPECT(amEngine->LoadSoundBank(AM_OS_STRING("sample_02.ambank")));
            amEngine->UnloadSoundBank(AM_OS_STRING("sample_02.ambank"));
            AM_EXPECT(amEngine->GetRtpcHandle("rtpc_player_height") == nullptr);
        }
    };

    AM_REGISTER_TEST(core_engine, rtpc_outlives_its_bank_while_a_value_follows_it);

    AM_TEST_CASE(EngineTestCase, core_engine, environment_forgets_the_effect_of_an_unloaded_bank)
    {
    public:
        void Run() override
        {
            const Environment environment = amEngine->AddEnvironment(1234);
            environment.SetZone(amshared(SphereZone, amshared(SphereShape, 10), amshared(SphereShape, 20)));
            environment.SetEffect("lpf");
            AM_EXPECT(environment.GetEffect() != nullptr);

            const Entity entity = amEngine->AddEntity(100);
            const Channel channel = amEngine->Play(amEngine->GetSoundHandle("test_sound_06"), entity);
            AdvanceFrames(5);
            AM_EXPECT(channel.Playing());

            amEngine->UnloadSoundBank(AM_OS_STRING("tests.init.ambank"));
            AM_EXPECT(environment.GetEffect() == nullptr);

            // The voice of the sound still goes through the environment.
            AdvanceFrames(5);

            // The effect of the bank loaded again is another one, even at the same address.
            const AmUInt64 version = environment.GetState()->GetEffectVersion();
            AM_EXPECT(amEngine->LoadSoundBank(AM_OS_STRING("tests.init.ambank")));
            environment.SetEffect("lpf");
            AM_EXPECT(environment.GetEffect() != nullptr);
            AM_EXPECT(environment.GetState()->GetEffectVersion() > version);
            AdvanceFrames(5);
        }
    };

    AM_REGISTER_TEST(core_engine, environment_forgets_the_effect_of_an_unloaded_bank);

    // The last voice of a sound releases it, which stops the virtual channel that still plays it.
    AM_TEST_CASE(EngineTestCase, core_engine, last_voice_of_an_unloaded_sound_stops_its_virtual_channels)
    {
    public:
        void Run() override
        {
            const auto state = static_cast<EngineImpl*>(amEngine)->GetState();
            const SoundHandle sound = amEngine->GetSoundHandle("test_sound_07");

            Channel real = amEngine->Play(sound);
            AM_EXPECT(WaitUntil(
                [&]()
                {
                    return real.Playing();
                }));

            std::vector<ChannelInternalState*> realChannels;
            while (!state->real_channel_free_list.empty())
            {
                realChannels.push_back(&state->real_channel_free_list.front());
                state->real_channel_free_list.pop_front();
            }

            // This one takes the real channel once it is free, so that the other one stays virtual. Its sound stays loaded,
            // as if another bank had it.
            const SoundHandle nextSound = amEngine->GetSoundHandle("test_sound_06");
            const AmSoundID nextSoundId = nextSound->GetId();
            static_cast<SoundImpl*>(nextSound)->GetRefCounter()->Increment();
            Channel next = amEngine->Play(nextSound, kVector3Zero, 0.5f);
            const Channel virtualChannel = amEngine->Play(sound, kVector3Zero, 0.1f);
            AdvanceFrames(2);
            AM_EXPECT_NOT(next.GetState()->IsReal());
            AM_EXPECT(virtualChannel.Playing());
            AM_EXPECT_NOT(virtualChannel.GetState()->IsReal());

            amEngine->UnloadSoundBank(AM_OS_STRING("tests.init.ambank"));
            real.Stop(0.0);

            AM_EXPECT(WaitUntil(
                [&]()
                {
                    return amEngine->GetSoundHandle("test_sound_07") == nullptr;
                }));
            AM_EXPECT_NOT(virtualChannel.Playing());
            AM_EXPECT(next.GetState()->IsReal());
            next.Stop(0.0);
            DereferenceSound(state, nextSoundId);

            for (ChannelInternalState* channel : realChannels)
                state->real_channel_free_list.push_back(*channel);
        }
    };

    AM_REGISTER_TEST(core_engine, last_voice_of_an_unloaded_sound_stops_its_virtual_channels);

    AM_TEST_CASE(EngineTestCase, core_engine, sound_bank_from_memory_with_a_missing_asset_fails_cleanly)
    {
    public:
        void Run() override
        {
            flatbuffers::FlatBufferBuilder builder;
            const std::vector<flatbuffers::Offset<flatbuffers::String>> none;
            const auto empty = builder.CreateVector(none);
            const auto rtpc = builder.CreateVector(std::vector{ builder.CreateString("does_not_exist.amrtpc") });
            const auto name = builder.CreateString("broken");
            const auto header = CreateDataHeader(builder, DataFormatVersion_Current);
            builder.Finish(
                CreateSoundBankDefinition(builder, 987, name, empty, empty, empty, empty, empty, empty, rtpc, empty, header),
                SoundBankDefinitionIdentifier());

            AmBankID id = kAmInvalidObjectId;
            AM_EXPECT_NOT(amEngine->LoadSoundBankFromMemoryView(builder.GetBufferPointer(), builder.GetSize(), id));
            AM_EXPECT_EQ(id, kAmInvalidObjectId);
            AM_EXPECT_NOT(amEngine->HasLoadedSoundBank(987));

            // The banks loaded before still are, and loading one again gives its id.
            AM_EXPECT(amEngine->LoadSoundBank(AM_OS_STRING("tests.init.ambank"), id));
            AM_EXPECT_EQ(id, static_cast<AmBankID>(10));
            amEngine->UnloadSoundBank(id);
        }
    };

    AM_REGISTER_TEST(core_engine, sound_bank_from_memory_with_a_missing_asset_fails_cleanly);
} // namespace SparkyStudios::Audio::Amplitude::Tests
