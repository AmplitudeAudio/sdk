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

#pragma once

#include "PlatformTestCase.h"
#include "TestCase.h"

namespace SparkyStudios::Audio::Amplitude::Tests
{
    constexpr AmTime kMiniAudioFrameDelta = kAmSecond / 60.0;

    /**
     * @brief Test case base class for MiniAudio driver tests that require engine initialization.
     *
     * This test case initializes the engine with the MiniAudio driver instead of the null driver.
     * It sets up the full audio pipeline for testing real audio device operations.
     */
    class MiniAudioEngineTestCase : public TestCase
    {
    public:
        void SetUp() override
        {
            MemoryManager::Initialize();

            amLogDebug("MiniAudio Test run started");

            _fileSystem = CreatePlatformFileSystem();
            _fileSystem->SetBasePath(GetPlatformAssetsBasePath());

            amEngine->SetFileSystem(_fileSystem);

            amEngine->StartOpenFileSystem();
            while (!amEngine->TryFinalizeOpenFileSystem())
                Thread::Sleep(1);

            amLogDebug("File system loaded");

            Engine::RegisterDefaultExtensions();

            amLogDebug("Extensions registered");

            Driver::SetDefault("miniaudio");

            const bool initialized = amEngine->Initialize(AM_OS_STRING("tests.miniaudio.config.amconfig"));
            AM_EXPECT(initialized);
            if (!initialized)
                return;

            amEngine->EnsureSoundBankLoaded(AM_OS_STRING("tests.init.ambank"));

            amEngine->StartLoadSoundFiles();
            while (!amEngine->TryFinalizeLoadSoundFiles())
                Thread::Sleep(1);

            AM_EXPECT(amEngine->TryFinalizeLoadSoundFiles());

            AM_UNUSED(amEngine->AddListener(1));
            amEngine->SetDefaultListener(1);
        }

        void TearDown() override
        {
            Deinitialize();

            Engine::UnregisterDefaultExtensions();

            amEngine->DestroyInstance();

            amLogDebug("MiniAudio Test run ended");

            _fileSystem.reset();

            MemoryManager::Deinitialize();
        }

    protected:
        /// Runs @p count engine frames, at the pace of a game.
        static void AdvanceFrames(AmUInt64 count)
        {
            for (AmUInt64 frame = 0; frame < count; ++frame)
            {
                amEngine->AdvanceFrame(kMiniAudioFrameDelta);
                Thread::Sleep(static_cast<AmInt32>(kMiniAudioFrameDelta));
            }
        }

        bool Deinitialize()
        {
            bool success = true;
            if (amEngine->IsInitialized())
            {
                success = amEngine->Deinitialize();

                amEngine->StartCloseFileSystem();
                while (!amEngine->TryFinalizeCloseFileSystem())
                    Thread::Sleep(1);
            }

            return success;
        }

        std::shared_ptr<FileSystem> _fileSystem = nullptr;
    };
} // namespace SparkyStudios::Audio::Amplitude::Tests
