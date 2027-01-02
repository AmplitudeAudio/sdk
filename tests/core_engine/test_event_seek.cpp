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

#include <cmath>
#include <limits>
#include <vector>

#include <SparkyStudios/Audio/Amplitude/Amplitude.h>

#include <Core/EntityInternalState.h>
#include <Core/Event.h>

#include "EngineTestCase.h"
#include "TestRegistry.h"

#include "event_definition_generated.h"

using namespace SparkyStudios::Audio::Amplitude;

namespace SparkyStudios::Audio::Amplitude::Tests
{
    namespace
    {
        constexpr AmEntityID kEntityA = 501;
        constexpr AmEntityID kEntityB = 502;

        /// Length of test_sound_01, in milliseconds.
        constexpr AmTime kOneShotDuration = 1397.0;

        /// An event which moves a sound to a position, after a delay in milliseconds.
        class SeekEvent
        {
        public:
            SeekEvent(Scope scope, AmObjectID target, AmReal32 position, AmReal32 delay = 0.0f)
            {
                const auto time = _builder.CreateVector(std::vector{ delay });
                const auto wait = CreateEventActionDefinition(_builder, EventActionType_Wait, true, 0, scope, time);

                const auto targets = _builder.CreateVector(std::vector<uint64_t>{ target });
                const auto parameters = _builder.CreateVector(std::vector{ position });
                const auto seek = CreateEventActionDefinition(_builder, EventActionType_Seek, true, targets, scope, parameters);

                const auto name = _builder.CreateString("seek_event");
                const auto list = _builder.CreateVector(std::vector{ wait, seek });
                _builder.Finish(CreateEventDefinition(_builder, 1, name, EventActionRunningMode_Sequential, list));
                _event.LoadDefinition(GetEventDefinition(_builder.GetBufferPointer()), nullptr);
            }

            void Trigger(const Entity& entity)
            {
                AM_UNUSED(amEngine->Trigger(&_event, entity));
            }

        private:
            flatbuffers::FlatBufferBuilder _builder;
            EventImpl _event;
        };
    } // namespace

    AM_TEST_CASE(EngineTestCase, core_engine, event_seek_moves_the_playback_position)
    {
    public:
        void Run() override
        {
            const Entity entityA = amEngine->AddEntity(kEntityA);
            const Entity entityB = amEngine->AddEntity(kEntityB);

            // Only a sound with the entity scope belongs to the entity that plays it.
            const SoundHandle sound = amEngine->GetSoundHandle("test_sound_09");
            const SoundHandle streamed = amEngine->GetSoundHandle("test_sound_02");

            // Paused channels keep the position a seek gives them.
            const Channel a = PlayPaused(sound, entityA);
            const Channel b = PlayPaused(sound, entityB);
            const Channel other = PlayPaused(streamed, entityA);

            const AmTime otherPosition = other.GetPlaybackPosition();
            const AmTime positionB = b.GetPlaybackPosition();

            // Entity scope: only the target sound of the entity moves.
            SeekEvent onEntity(Scope_Entity, sound->GetId(), 1000.0f);
            onEntity.Trigger(entityA);
            AM_EXPECT(WaitForPosition(a, 1000.0));
            AdvanceFrames(5);
            AM_EXPECT(IsAt(b, positionB));
            AM_EXPECT(IsAt(other, otherPosition));

            // World scope: the target sound moves on every entity, and without one.
            SeekEvent onWorld(Scope_World, sound->GetId(), 700.0f);
            onWorld.Trigger(Entity(nullptr));
            AM_EXPECT(WaitForPosition(a, 700.0));
            AM_EXPECT(WaitForPosition(b, 700.0));
            AM_EXPECT(IsAt(other, otherPosition));

            // A position before the beginning is the beginning.
            SeekEvent before(Scope_Entity, sound->GetId(), -100.0f);
            before.Trigger(entityA);
            AM_EXPECT(WaitForPosition(a, 0.0));

            AM_EXPECT(WaitForPosition(b, 700.0));

            // One that is not a number too.
            SeekEvent notANumber(Scope_World, sound->GetId(), std::numeric_limits<AmReal32>::quiet_NaN());
            notANumber.Trigger(entityA);
            AM_EXPECT(WaitForPosition(b, 0.0));

            // The seek waits for the time of the action before it.
            SeekEvent delayed(Scope_World, sound->GetId(), 700.0f, 500.0f);
            delayed.Trigger(entityA);
            AdvanceFrames(20);
            AM_EXPECT(IsAt(a, 0.0));
            AM_EXPECT(WaitForPosition(a, 700.0));

            // Without the entity its scope needs, the action does nothing.
            onEntity.Trigger(Entity(nullptr));
            AdvanceFrames(10);
            AM_EXPECT(IsAt(a, 700.0));
            AM_EXPECT(IsAt(b, 700.0));

            // A streamed sound.
            SeekEvent onStream(Scope_World, streamed->GetId(), 500.0f);
            onStream.Trigger(entityA);
            AM_EXPECT(WaitForPosition(other, 500.0));

            a.Stop(0);
            b.Stop(0);
            other.Stop(0);
            AdvanceFrames(5);

            // Past its end, a sound that does not loop is on its last sample, and finishes when it resumes.
            const SoundHandle oneShot = amEngine->GetSoundHandle("test_sound_01");
            const Channel ending = PlayPaused(oneShot, entityA);
            SeekEvent rewind(Scope_World, oneShot->GetId(), 0.0f);
            SeekEvent pastEnd(Scope_World, oneShot->GetId(), 1000000.0f);
            SeekEvent infinitelyFar(Scope_World, oneShot->GetId(), std::numeric_limits<AmReal32>::infinity());
            for (SeekEvent* event : { &pastEnd, &infinitelyFar })
            {
                rewind.Trigger(entityA);
                AM_EXPECT(WaitForPosition(ending, 0.0));
                event->Trigger(entityA);
                AM_EXPECT(WaitForPosition(ending, kOneShotDuration));
            }

            ending.Resume(0);
            AM_EXPECT(WaitUntil([&]() { return !ending.Playing() && ending.GetPlaybackState() != eChannelPlaybackState_Paused; }));

            AdvanceFrames(5);
            amEngine->RemoveEntity(kEntityA);
            amEngine->RemoveEntity(kEntityB);
        }

    private:
        Channel PlayPaused(SoundHandle sound, const Entity& entity)
        {
            const Channel channel = amEngine->Play(sound, entity);
            AM_EXPECT(WaitUntil([&]() { return channel.Playing() && channel.GetPlaybackPosition() > 0.0; }));

            channel.Pause(0);

            // The voice stops moving once its short fade is over.
            AmTime last = -1.0;
            AM_EXPECT(WaitUntil(
                [&]()
                {
                    const AmTime position = channel.GetPlaybackPosition();
                    const bool stopped = channel.GetPlaybackState() == eChannelPlaybackState_Paused && position == last;
                    last = position;
                    return stopped;
                }));
            AdvanceFrames(5);

            return channel;
        }

        static bool IsAt(const Channel& channel, AmTime position)
        {
            return std::abs(channel.GetPlaybackPosition() - position) <= 5.0;
        }

        bool WaitForPosition(const Channel& channel, AmTime position)
        {
            return WaitUntil([&]() { return IsAt(channel, position); });
        }
    };

    AM_REGISTER_TEST(core_engine, event_seek_moves_the_playback_position);
} // namespace SparkyStudios::Audio::Amplitude::Tests
