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
#include <Core/Engine.h>
#include <Core/EngineInternalState.h>
#include <Sound/Sound.h>
#include "EngineTestCase.h"
#include "TestRegistry.h"

namespace SparkyStudios::Audio::Amplitude::Tests
{
    /// Remembers the files another file system opened, without holding them.
    class RecordingFileSystem final : public FileSystem
    {
    public:
        /// With @p truncate, only the first half of each file is there.
        explicit RecordingFileSystem(std::shared_ptr<FileSystem> fileSystem, bool truncate = false)
            : _fileSystem(std::move(fileSystem))
            , _truncate(truncate)
        {}

        [[nodiscard]] std::shared_ptr<File> OpenFile(const AmOsString& path, eFileOpenMode mode) const override
        {
            auto file = _fileSystem->OpenFile(path, mode);
            if (_truncate)
            {
                std::vector<AmUInt8> bytes(file->Length() / 2);
                file->Read(bytes.data(), bytes.size());

                const auto half = std::make_shared<MemoryFile>();
                half->OpenMem(bytes.data(), bytes.size(), true);
                file = half;
            }

            opened.push_back(file);
            return file;
        }

        void SetBasePath(const AmOsString& basePath) override
        {
            _fileSystem->SetBasePath(basePath);
        }

        [[nodiscard]] const AmOsString& GetBasePath() const override
        {
            return _fileSystem->GetBasePath();
        }

        [[nodiscard]] AmOsString ResolvePath(const AmOsString& path) const override
        {
            return _fileSystem->ResolvePath(path);
        }

        [[nodiscard]] bool Exists(const AmOsString& path) const override
        {
            return _fileSystem->Exists(path);
        }

        [[nodiscard]] bool IsDirectory(const AmOsString& path) const override
        {
            return _fileSystem->IsDirectory(path);
        }

        [[nodiscard]] AmOsString Join(const std::vector<AmOsString>& parts) const override
        {
            return _fileSystem->Join(parts);
        }

        void StartOpenFileSystem() override
        {}

        bool TryFinalizeOpenFileSystem() override
        {
            return true;
        }

        void StartCloseFileSystem() override
        {}

        bool TryFinalizeCloseFileSystem() override
        {
            return true;
        }

        mutable std::vector<std::weak_ptr<File>> opened;

    private:
        std::shared_ptr<FileSystem> _fileSystem;
        bool _truncate;
    };

    AM_TEST_CASE(EngineTestCase, core_engine, loaded_sounds_keep_no_file_open)
    {
    public:
        void Run() override
        {
            for (const char* name : { "test_sound_01", "test_sound_02" })
            {
                const auto* loaded = static_cast<SoundImpl*>(amEngine->GetSoundHandle(name));

                const auto fileSystem = std::make_shared<RecordingFileSystem>(_fileSystem);

                SoundImpl sound;
                AM_EXPECT(sound.LoadDefinition(loaded->GetDefinition(), static_cast<EngineImpl*>(amEngine)->GetState()));
                sound.Load(fileSystem);

                AM_EXPECT(sound.IsLoaded());
                AM_EXPECT_EQ(std::size_t{ 1 }, fileSystem->opened.size());
                for (const auto& file : fileSystem->opened)
                    AM_EXPECT(file.expired());
            }
        }
    };

    AM_REGISTER_TEST_DESKTOP_ONLY(core_engine, loaded_sounds_keep_no_file_open);

    AM_TEST_CASE(EngineTestCase, core_engine, truncated_sounds_are_not_loaded)
    {
    public:
        void Run() override
        {
            const auto* loaded = static_cast<SoundImpl*>(amEngine->GetSoundHandle("test_sound_01"));

            SoundImpl sound;
            AM_EXPECT(sound.LoadDefinition(loaded->GetDefinition(), static_cast<EngineImpl*>(amEngine)->GetState()));

            sound.Load(std::make_shared<RecordingFileSystem>(_fileSystem, true));
            AM_EXPECT(!sound.IsLoaded());

            sound.Load(_fileSystem);
            AM_EXPECT(sound.IsLoaded());
        }
    };

    AM_REGISTER_TEST_DESKTOP_ONLY(core_engine, truncated_sounds_are_not_loaded);
} // namespace SparkyStudios::Audio::Amplitude::Tests
