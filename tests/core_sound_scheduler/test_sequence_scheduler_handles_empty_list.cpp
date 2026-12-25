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

#include <Sound/Schedulers/SequenceScheduler.h>

#include "collection_definition_generated.h"
#include "EngineTestCase.h"
#include "TestRegistry.h"

using namespace SparkyStudios::Audio::Amplitude;

namespace SparkyStudios::Audio::Amplitude::Tests
{
    AM_TEST_CASE(EngineTestCase, core_sound_scheduler, sequence_scheduler_handles_empty_list)
    {
    public:
        void Run() override
        {
            flatbuffers::FlatBufferBuilder builder;
            const auto name = builder.CreateString("empty_sequence_test");
            CollectionDefinitionBuilder collection(builder);
            collection.add_id(424243);
            collection.add_name(name);
            builder.Finish(collection.Finish());

            SequenceScheduler scheduler(nullptr);
            scheduler.Init(flatbuffers::GetRoot<CollectionDefinition>(builder.GetBufferPointer()));

            for (int i = 0; i < 3; ++i)
                AM_EXPECT_EQ(scheduler.Select({}), nullptr);
        }
    };

    AM_REGISTER_TEST(core_sound_scheduler, sequence_scheduler_handles_empty_list);

    AM_TEST_CASE(EngineTestCase, core_sound_scheduler, sequence_scheduler_skips_what_it_is_told_to)
    {
    public:
        void Run() override
        {
            flatbuffers::FlatBufferBuilder builder;
            const auto entries = builder.CreateVector(std::vector{ CreateSequenceSchedulerCollectionEntry(builder, 9991).Union(),
                                                                   CreateSequenceSchedulerCollectionEntry(builder, 9992).Union(),
                                                                   CreateSequenceSchedulerCollectionEntry(builder, 9993).Union() });
            const auto types = builder.CreateVector(std::vector<uint8_t>(3, CollectionEntry_Sequence));
            const auto name = builder.CreateString("sequence");
            CollectionDefinitionBuilder collection(builder);
            collection.add_id(424245);
            collection.add_name(name);
            collection.add_sounds_type(types);
            collection.add_sounds(entries);
            builder.Finish(collection.Finish());
            const auto* definition = flatbuffers::GetRoot<CollectionDefinition>(builder.GetBufferPointer());

            SequenceScheduler restart(nullptr);
            restart.Init(definition);
            AM_EXPECT(restart.Select({ 9991, 9992, 9993 }) == nullptr);
            for (const AmSoundID expected : { 9991, 9993, 9991, 9993 })
                AM_EXPECT_EQ(SelectId(restart, { 9992 }), expected);

            flatbuffers::FlatBufferBuilder configBuilder;
            configBuilder.Finish(CreateSequenceSoundSchedulerConfig(configBuilder, SequenceSoundSchedulerEndBehavior_Reverse));

            SequenceScheduler reverse(flatbuffers::GetRoot<SequenceSoundSchedulerConfig>(configBuilder.GetBufferPointer()));
            reverse.Init(definition);
            for (const AmSoundID expected : { 9991, 9992, 9993, 9993, 9992, 9991, 9991, 9992 })
                AM_EXPECT_EQ(SelectId(reverse, {}), expected);
            AM_EXPECT(reverse.Select({ 9991, 9992, 9993 }) == nullptr);
        }

    private:
        static AmSoundID SelectId(SequenceScheduler& scheduler, const std::unordered_set<AmSoundID>& toSkip)
        {
            const Sound* sound = scheduler.Select(toSkip);
            return sound != nullptr ? sound->GetId() : kAmInvalidObjectId;
        }
    };

    AM_REGISTER_TEST(core_sound_scheduler, sequence_scheduler_skips_what_it_is_told_to);
} // namespace SparkyStudios::Audio::Amplitude::Tests
