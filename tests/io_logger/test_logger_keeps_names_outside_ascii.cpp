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

#include <string>

#include <SparkyStudios/Audio/Amplitude/Amplitude.h>

#include "CaptureLogger.h"
#include "PureUnitTestCase.h"
#include "TestRegistry.h"

using namespace SparkyStudios::Audio::Amplitude;

namespace SparkyStudios::Audio::Amplitude::Tests
{
    // The name of a file reaches the logger in UTF-8, whatever its characters are. A message about it must never get lost.
    AM_TEST_CASE(PureUnitTestCase, io_logger, logger_keeps_names_outside_ascii)
    {
    public:
        void Run() override
        {
            CaptureLogger capture;
            ScopedGlobalLogger scope(&capture);

            const std::string stored = "js\xC3\xB6n \xC5\x93uvre \xE6\x97\xA5\xE6\x9C\xAC \xF0\x9F\x94\x8A.txt";
            const AmOsString name = AM_STRING_TO_OS_STRING(stored);
            const AmOsString path = AM_STRING_TO_OS_STRING("sounds/step.wav");
            const AmOsString tooLong(5000, AM_OS_STRING('a'));

            amLogError("Cannot open '" AM_OS_CHAR_FMT "': %s.", name.c_str(), "not found");
            amLogError("%d%% of '" AM_OS_CHAR_FMT "' and %3u%%ls of '" AM_OS_CHAR_FMT "', %.1f", 5, path.c_str(), 7u, name.c_str(), 0.5f);
            amLogError("'" AM_OS_CHAR_FMT "'", tooLong.c_str());

            const auto entries = capture.Entries();
            AM_EXPECT_EQ(3u, entries.size());
            if (entries.size() == 3)
            {
                AM_EXPECT(entries[0].second == "Cannot open '" + stored + "': not found.");
                AM_EXPECT(entries[1].second == "5% of 'sounds/step.wav' and   7%ls of '" + stored + "', 0.5");
                AM_EXPECT(entries[2].second == "'" + std::string(4094, 'a'));
            }
        }
    };

    AM_REGISTER_TEST(io_logger, logger_keeps_names_outside_ascii);
} // namespace SparkyStudios::Audio::Amplitude::Tests
