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

#include <Core/Engine.h>
#include <Core/EngineInternalState.h>
#include <Core/Playback/ChannelInternalState.h>

#include "EngineTestCase.h"
#include "TestRegistry.h"

using namespace SparkyStudios::Audio::Amplitude;

namespace SparkyStudios::Audio::Amplitude::Tests
{
    // The speed of sound of the test project is 343 units per second, and these sounds loop forever.
    AM_TEST_CASE(EngineTestCase, core_engine, doppler_follows_moving_entities)
    {
    public:
        void Run() override
        {
            const Entity entity = amEngine->AddEntity(100);
            entity.SetLocation({ 0.0f, 100.0f, 0.0f });

            const Channel channel = amEngine->Play(amEngine->GetSoundHandle("test_sound_09"), entity);
            AM_EXPECT(WaitUntil(
                [&]()
                {
                    return channel.Playing();
                }));

            const AmReal32 still = GetPitch(channel);
            AM_EXPECT(std::abs(GetFactor(channel) - 1.0f) < 1e-4f);

            // Towards the listener, at a tenth of the speed of sound.
            Move(entity, -34.3f, 60);
            AM_EXPECT(std::abs(Length(entity.GetVelocity()) - 34.3f) < 0.1f);
            AM_EXPECT(std::abs(GetFactor(channel) - 1.0f / 0.9f) < 0.005f);
            AM_EXPECT(std::abs(GetPitch(channel) / still - 1.0f / 0.9f) < 0.005f);

            // And away from it.
            Move(entity, 34.3f, 60);
            AM_EXPECT(std::abs(GetFactor(channel) - 1.0f / 1.1f) < 0.005f);

            // Once it stops, so does the effect.
            Move(entity, 0.0f, 60);
            AM_EXPECT(std::abs(GetFactor(channel) - 1.0f) < 0.005f);

            // Faster than sound, there is nothing to hear, and what was heard before goes away.
            Move(entity, 100.0f, 60);
            AM_EXPECT(GetFactor(channel) < 0.8f);
            Move(entity, 400.0f, 60);
            AM_EXPECT(std::abs(GetFactor(channel) - 1.0f) < 0.005f);
            Move(entity, 0.0f, 60);

            // Moved while the engine is paused, it does not cross that distance in one frame.
            amEngine->Pause(true);
            Move(entity, 100.0f, 2);
            amEngine->Pause(false);
            for (int i = 0; i < 5; ++i)
            {
                amEngine->AdvanceFrame(kFrameDelta);
                AM_EXPECT(std::abs(GetFactor(channel) - 1.0f) < 0.005f);
            }

            // A listener running towards the sound hears it higher as well.
            const Listener listener = amEngine->GetDefaultListener();
            for (int i = 0; i < 60; ++i)
            {
                listener.SetLocation(Add(listener.GetLocation(), { 0.0f, static_cast<AmReal32>(17.15 * kFrameDelta / kAmSecond), 0.0f }));
                amEngine->AdvanceFrame(kFrameDelta);
            }
            AM_EXPECT(std::abs(GetFactor(channel) - 1.05f) < 0.005f);
        }

    private:
        static AmReal32 GetFactor(const Channel& channel)
        {
            return channel.GetState()->GetDopplerFactor(1);
        }

        static AmReal32 GetPitch(const Channel& channel)
        {
            return channel.GetState()->GetPitch();
        }

        static void Move(const Entity& entity, AmReal32 speed, int frames)
        {
            for (int i = 0; i < frames; ++i)
            {
                entity.SetLocation(Add(entity.GetLocation(), { 0.0f, static_cast<AmReal32>(speed * kFrameDelta / kAmSecond), 0.0f }));
                amEngine->AdvanceFrame(kFrameDelta);
            }
        }
    };

    AM_REGISTER_TEST(core_engine, doppler_follows_moving_entities);

    AM_TEST_CASE(EngineTestCase, core_engine, doppler_ignores_teleports_and_first_locations)
    {
    public:
        void Run() override
        {
            // The entity gets its first location after a few frames: it does not come from the origin.
            const Entity entity = amEngine->AddEntity(100);
            const Channel channel = amEngine->Play(amEngine->GetSoundHandle("test_sound_09"), entity);
            AdvanceFrames(3);
            entity.SetLocation({ 0.0f, 5.0f, 0.0f });
            CheckNothingMoves(channel);
            AM_EXPECT_EQ(Length(entity.GetVelocity()), 0.0f);

            entity.SetLocation({ 0.0f, 500.0f, 0.0f });
            CheckNothingMoves(channel);

            // The same for a sound placed in the world, which can move too.
            Channel placed = amEngine->Play(amEngine->GetSoundHandle("test_sound_07"), AmVector3{ 0.0f, 100.0f, 0.0f });
            CheckNothingMoves(placed);

            for (int i = 0; i < 60; ++i)
            {
                placed.SetLocation(Add(placed.GetLocation(), { 0.0f, static_cast<AmReal32>(-34.3 * kFrameDelta / kAmSecond), 0.0f }));
                amEngine->AdvanceFrame(kFrameDelta);
            }
            AM_EXPECT(std::abs(placed.GetState()->GetDopplerFactor(1) - 1.0f / 0.9f) < 0.005f);
        }

    private:
        void CheckNothingMoves(const Channel& channel)
        {
            for (int i = 0; i < 10; ++i)
            {
                amEngine->AdvanceFrame(kFrameDelta);
                AM_EXPECT(std::abs(channel.GetState()->GetDopplerFactor(1) - 1.0f) < 1e-4f);
            }
        }
    };

    AM_REGISTER_TEST(core_engine, doppler_ignores_teleports_and_first_locations);
} // namespace SparkyStudios::Audio::Amplitude::Tests
