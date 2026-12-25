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

#include <algorithm>
#include <random>

#include <SparkyStudios/Audio/Amplitude/Amplitude.h>
#include <SparkyStudios/Audio/Amplitude/DSP/Reverb.h>
#include "EngineTestCase.h"
#include "TestRegistry.h"

namespace SparkyStudios::Audio::Amplitude::Tests
{
    // Checks how fast each reverb fades out against the Norris-Eyring formula: 0.04028 * size / -ln(1 - absorption).
    AM_TEST_CASE(EngineTestCase, dsp_reverbs, reverb_time_follows_the_room)
    {
    public:
        void Run() override
        {
            for (const char* algorithm : { "Freeverb", "RoomReverb", "Dattorro" })
            {
                // A cube of 6 m, the same one with softer walls, and a cube of 24 m.
                Check(algorithm, 4.0f, 0.1f, 1.53);
                Check(algorithm, 4.0f, 0.2f, 0.72);
                Check(algorithm, 16.0f, 0.2f, 2.89);

                // Never longer than 10 seconds, even when almost nothing is absorbed.
                Check(algorithm, 16.0f, 0.05f, 10.0);
                Check(algorithm, 16.0f, 1e-9f, 10.0);
            }
        }

    private:
        void Check(const char* algorithm, AmReal32 roomSize, AmReal32 absorption, AmReal64 expected)
        {
            constexpr AmUInt32 kSampleRate = 48000;
            constexpr AmUInt64 kFrames = kSampleRate / 2;

            const auto instance = Reverb::Find(algorithm)->CreateInstance();
            instance->Initialize(kSampleRate);
            instance->Configure(kFrames);
            instance->SetRoomParameters(roomSize, absorption);

            // Noise, since pure tones beat against each other in the delays. Below 300 Hz, where the damping of the walls
            // changes nothing.
            std::minstd_rand random(1);
            AmReal32 once = 0.0f, twice = 0.0f;
            AudioBuffer in(kFrames, 2);
            for (AmUInt64 i = 0; i < kFrames; ++i)
            {
                const AmReal32 noise = static_cast<AmReal32>(random()) / static_cast<AmReal32>(std::minstd_rand::max()) - 0.5f;
                once += 0.04f * (noise - once);
                twice += 0.04f * (once - twice);
                in[0][i] = in[1][i] = twice;
            }

            AudioBuffer out(kFrames, 2);
            instance->Process(in, out, kFrames, kSampleRate);
            in.Clear();

            // Half a second for the sound to cross the longest delays, then the level until 24 dB are lost.
            instance->Process(in, out, kFrames, kSampleRate);
            instance->Process(in, out, kFrames, kSampleRate);
            const AmReal64 first = Energy(out);

            const AmUInt32 blocks = std::max(1, static_cast<AmInt32>(0.8 * expected));
            for (AmUInt32 i = 0; i < blocks; ++i)
                instance->Process(in, out, kFrames, kSampleRate);

            const AmReal64 lost = 10.0 * std::log10(first / Energy(out));
            const AmReal64 time = 60.0 * 0.5 * blocks / lost;
            amLogInfo("%s, %.0f m, absorption %.1f: %.2f s, expected %.2f s", algorithm, roomSize, absorption, time, expected);
            AM_EXPECT(std::abs(time - expected) < 0.15 * expected);
        }

        static AmReal64 Energy(const AudioBuffer& buffer)
        {
            AmReal64 energy = 0.0;
            for (AmUInt64 i = 0; i < buffer.GetFrameCount(); ++i)
                energy += static_cast<AmReal64>(buffer[0][i]) * buffer[0][i];

            return energy;
        }
    };

    AM_REGISTER_TEST(dsp_reverbs, reverb_time_follows_the_room);
} // namespace SparkyStudios::Audio::Amplitude::Tests
