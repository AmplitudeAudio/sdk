// Copyright (c) 2021-present Sparky Studios. All rights reserved.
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

#include "ComponentTestCase.h"
#include "TestRegistry.h"

#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>

using namespace SparkyStudios::Audio::Amplitude;

namespace SparkyStudios::Audio::Amplitude::Tests
{
    // Banks and packages store their file names in UTF-8. The operating system must find the same files.
    AM_TEST_CASE(ComponentTestCase, fs_disk_file_system, finds_names_outside_ascii)
    {
    public:
        void Run() override
        {
            const std::string stored = "js\xC3\xB6n \xE6\x97\xA5\xE6\x9C\xAC \xF0\x9F\x94\x8A.txt";
            const std::filesystem::path name(std::u8string(u8"js\u00F6n \u65E5\u672C \U0001F50A.txt"));

            const std::filesystem::path directory = std::filesystem::temp_directory_path() / "amplitude_names_outside_ascii";
            std::filesystem::remove_all(directory);
            std::filesystem::create_directories(directory);
            std::ofstream(directory / name) << "found";

            {
                DiskFileSystem fileSystem;
                fileSystem.SetBasePath(directory.native());

                AM_EXPECT(fileSystem.Exists(AM_STRING_TO_OS_STRING(stored)));
                AM_EXPECT(fileSystem.OpenFile(AM_STRING_TO_OS_STRING(stored), eFileOpenMode_Read) != nullptr);
            }

            AM_EXPECT(stored == AM_OS_STRING_TO_STRING(name.native()));

#if defined(AM_WCHAR_SUPPORTED)
            // Text in the code page of the system, like a command line argument, keeps its characters.
            AM_EXPECT(am_string_widen("js\xF6n") == L"js\u00F6n");
            AM_EXPECT(am_string_widen("").empty());
            AM_EXPECT(am_wstring_narrow(L"").empty());

            // The result has the length of the text, whatever the characters need: one, two, three and four bytes.
            const std::wstring wide = L"js\u00F6n \u65E5\u672C \U0001F50A.txt";
            AM_EXPECT(am_string_widen(stored) == wide);
            AM_EXPECT(am_wstring_narrow(wide) == stored);
            AM_EXPECT(am_string_widen("sounds/step.wav") == L"sounds/step.wav");
            AM_EXPECT(am_wstring_narrow(L"sounds/step.wav") == "sounds/step.wav");
            AM_EXPECT(am_wstring_narrow(std::wstring(300, L'\u65E5')).size() == 900);

            // A part of a text is enough, without a zero at its end.
            AM_EXPECT(am_string_widen(std::string_view(stored).substr(0, 5)) == L"js\u00F6n");
            AM_EXPECT(am_wstring_narrow(std::wstring_view(wide).substr(0, 4)) == "js\xC3\xB6n");

            // Half of a surrogate pair is no character.
            AM_EXPECT(am_wstring_narrow(L"a\xD83D") == "a\xEF\xBF\xBD");
#endif

            std::filesystem::remove_all(directory);
        }
    };

    AM_REGISTER_TEST_DESKTOP_ONLY(fs_disk_file_system, finds_names_outside_ascii);
} // namespace SparkyStudios::Audio::Amplitude::Tests
