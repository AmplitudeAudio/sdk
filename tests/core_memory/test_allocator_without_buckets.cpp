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

#include <cstring>

#include <SparkyStudios/Audio/Amplitude/Amplitude.h>

#include "PureUnitTestCase.h"
#include "TestRegistry.h"

using namespace SparkyStudios::Audio::Amplitude;

namespace SparkyStudios::Audio::Amplitude::Tests
{
    // Without buckets, as in sanitizer builds, every block comes from the system allocator.
    AM_TEST_CASE(PureUnitTestCase, core_memory, allocator_without_buckets)
    {
    public:
        void Run() override
        {
            DefaultMemoryAllocator allocator(0, 0);

            AmVoidPtr block = allocator.Malloc(eMemoryPoolKind_Engine, 16);
            AM_EXPECT(block != nullptr);
            AM_EXPECT_EQ(16ULL, static_cast<AmUInt64>(allocator.SizeOf(eMemoryPoolKind_Engine, block)));
            std::memset(block, 7, 16);

            block = allocator.Realloc(eMemoryPoolKind_Engine, block, 4096);
            AM_EXPECT(block != nullptr);
            AM_EXPECT_EQ(7, static_cast<int>(static_cast<AmUInt8*>(block)[15]));

            allocator.Free(eMemoryPoolKind_Engine, block);
        }
    };

    AM_REGISTER_TEST(core_memory, allocator_without_buckets);
} // namespace SparkyStudios::Audio::Amplitude::Tests
