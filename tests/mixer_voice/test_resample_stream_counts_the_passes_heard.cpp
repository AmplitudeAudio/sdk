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

#include <Mixer/Voice/ResampleStream.h>
#include <Mixer/Voice/Voice.h>

#include "DSPTestCase.h"
#include "TestRegistry.h"
#include "VoiceTestUtils.h"

using namespace SparkyStudios::Audio::Amplitude;

namespace SparkyStudios::Audio::Amplitude::Tests
{
    // The reader crosses a loop seam before the source position does: both have to be told apart around it. The second loop is
    // shorter than what the stream reads ahead.
    AM_TEST_CASE(DSPTestCase, mixer_voice, resample_stream_counts_the_passes_heard)
    {
    public:
        void Run() override
        {
            for (const AmUInt64 length : { 1000ULL, 7ULL })
            {
                AudioBuffer buffer(length, 1);
                SourceReader reader;
                reader.Initialize(MemorySource(buffer, 44100), 0, 0, true, 0);

                ResampleStream stream;
                AM_EXPECT(stream.Initialize("default", 44100, 48000, 1, 256));

                const AmUInt64 start = length / 2;
                stream.Seek(reader, start);
                AM_EXPECT_EQ(0ULL, stream.GetPassesDone(reader));

                AmUInt64 mismatches = 0;
                AudioBuffer out(256, 1);
                for (AmUInt32 i = 0; i < 3000; ++i)
                {
                    AM_UNUSED(stream.Pull(reader, out, 0, 1));
                    const AmUInt64 played = stream.GetPassesDone(reader) * length + stream.GetSourcePosition(reader) - start;
                    mismatches += played != stream.GetInputConsumed() ? 1 : 0;
                }

                AM_EXPECT_EQ(0ULL, mismatches);
                AM_EXPECT(stream.GetPassesDone(reader) >= 2);

                stream.Seek(reader, start);
                AM_EXPECT_EQ(0ULL, stream.GetPassesDone(reader));
            }
        }
    };

    AM_REGISTER_TEST(mixer_voice, resample_stream_counts_the_passes_heard);

    AM_TEST_CASE(DSPTestCase, mixer_voice, instance_place_keeps_both_values)
    {
    public:
        void Run() override
        {
            InstancePlace place;
            AM_EXPECT_NOT(place.Load().has_value());

            place.Store(123456789012ULL, 42);
            AM_EXPECT(place.Load().has_value());
            AM_EXPECT_EQ(123456789012ULL, place.Load()->position);
            AM_EXPECT_EQ(42U, place.Load()->passesDone);

            // The highest values never read as a stream that was not rendered.
            place.Store(~0ULL, ~0ULL);
            AM_EXPECT(place.Load().has_value());
            AM_EXPECT_EQ(InstancePlace::kMaxPasses, static_cast<AmUInt64>(place.Load()->passesDone));
        }
    };

    AM_REGISTER_TEST(mixer_voice, instance_place_keeps_both_values);
} // namespace SparkyStudios::Audio::Amplitude::Tests
