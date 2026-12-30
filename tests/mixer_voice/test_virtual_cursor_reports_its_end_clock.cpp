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

#include <Mixer/Voice/VirtualCursor.h>

#include "ComponentTestCase.h"
#include "TestRegistry.h"

using namespace SparkyStudios::Audio::Amplitude;

namespace SparkyStudios::Audio::Amplitude::Tests
{
    AM_TEST_CASE(ComponentTestCase, mixer_voice, virtual_cursor_reports_its_end_clock)
    {
    public:
        void Run() override
        {
            VirtualCursor c;
            AM_EXPECT_EQ(VirtualCursor::kUnbounded, c.EndClock()); // not anchored: never ends

            c.Anchor(100, 1000, 2.0, 0, 1100, false);
            AM_EXPECT_EQ(1500u, c.EndClock());
            AM_EXPECT(c.HasEnded(1500));
            AM_EXPECT_NOT(c.HasEnded(1499));

            c.Anchor(0, 1000, 0.3, 0, 100, false); // not a whole number of output frames
            AM_EXPECT(c.HasEnded(c.EndClock()));
            AM_EXPECT_NOT(c.HasEnded(c.EndClock() - 1));

            c.Anchor(0, 1000, 1.0, 0, 100, true, 3);
            AM_EXPECT_EQ(1300u, c.EndClock());

            c.Anchor(0, 1000, 1.0, 0, 100, true, 0);
            AM_EXPECT_EQ(VirtualCursor::kUnbounded, c.EndClock());

            // Already at the end of its region: ended on any clock, even before the anchor.
            c.Anchor(100, 1000, 1.0, 0, 100, false);
            AM_EXPECT_EQ(0u, c.EndClock());
            AM_EXPECT(c.HasEnded(0));

            // Must agree with HasEnded for rates whose products are inexact in floating point.
            const AmReal64 rates[] = { 0.1, 0.3, 0.7, 44100.0 / 48000.0, 48000.0 / 44100.0, 1.0 / 3.0, 3.7 };
            for (const AmReal64 rate : rates)
            {
                for (AmUInt64 length = 1; length <= 2000; ++length)
                {
                    c.Anchor(0, 1000, rate, 0, length, false);
                    const AmUInt64 end = c.EndClock();
                    AM_EXPECT(c.HasEnded(end));
                    AM_EXPECT_NOT(c.HasEnded(end - 1));
                }
            }
        }
    };

    AM_REGISTER_TEST(mixer_voice, virtual_cursor_reports_its_end_clock);
} // namespace SparkyStudios::Audio::Amplitude::Tests
