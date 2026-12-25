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
#include <limits>

#include <SparkyStudios/Audio/Amplitude/Amplitude.h>

#include <Core/Codecs/WAV/Codec.h>

#include "ComponentTestCase.h"
#include "TestRegistry.h"

using namespace SparkyStudios::Audio::Amplitude;

namespace SparkyStudios::Audio::Amplitude::Tests
{
    // Broadcast WAV files and many DAW exports put other chunks before "fmt ".
    AM_TEST_CASE(ComponentTestCase, core_codec_wav, can_identify_wav_with_leading_chunks)
    {
    public:
        void Run() override
        {
            WAVCodec codec;
            constexpr AmUInt8 kPcm = 0x01;
            constexpr AmUInt8 kImaAdpcm = 0x11;

            // The second chunk has an odd size: it is followed by a padding byte.
            AM_EXPECT(codec.CanHandleFile(MakeFile({ { "bext", 602 }, { "JUNK", 27 } }, kPcm)));
            AM_EXPECT_NOT(codec.CanHandleFile(MakeFile({ { "bext", 602 } }, kImaAdpcm)));

            // A chunk that claims to go past the end of the file.
            AM_EXPECT_NOT(codec.CanHandleFile(MakeFile({ { "bext", 602 } }, kPcm, 0x7FFFFFFF)));

            // Files cut in the header, or before their format.
            for (const AmSize size : { AmSize{ 3 }, AmSize{ 11 }, AmSize{ 12 }, AmSize{ 15 }, AmSize{ 12 + 8 + 602 } })
                AM_EXPECT_NOT(codec.CanHandleFile(MakeFile({ { "bext", 602 } }, kPcm, 0, size)));

            // And the whole file decodes.
            const auto decoder = codec.CreateDecoder();
            AM_EXPECT(decoder->Open(MakeFile({ { "bext", 602 }, { "JUNK", 27 } }, kPcm)));
            AM_EXPECT_EQ(static_cast<AmUInt64>(kFrames), decoder->GetFormat().GetFramesCount());

            AudioBuffer output(kFrames, 1);
            AM_EXPECT_EQ(static_cast<AmUInt64>(kFrames), decoder->Load(&output));
            for (AmSize i = 0; i < kFrames; ++i)
                AM_EXPECT(std::abs(output[0][i] - 0.5f) < 1e-3f);
            AM_EXPECT(decoder->Close());
        }

    private:
        static constexpr AmUInt32 kFrames = 32;

        struct Chunk
        {
            const char* tag;
            AmUInt32 size;
        };

        static void Append(std::vector<AmUInt8>& bytes, AmUInt32 value, int size)
        {
            for (int i = 0; i < size; ++i)
                bytes.push_back(static_cast<AmUInt8>(value >> (8 * i)));
        }

        static void AppendTag(std::vector<AmUInt8>& bytes, const char* tag)
        {
            bytes.insert(bytes.end(), tag, tag + 4);
        }

        /// A 16-bit mono file holding 0.5. @p claimedSize replaces the size written for the first chunk, when not 0, and
        /// only the first @p length bytes are kept.
        static std::shared_ptr<File> MakeFile(const std::vector<Chunk>& leading, AmUInt8 formatTag, AmUInt32 claimedSize = 0,
            AmSize length = std::numeric_limits<AmSize>::max())
        {
            std::vector<AmUInt8> body;
            AppendTag(body, "WAVE");
            for (AmSize i = 0; i < leading.size(); ++i)
            {
                AppendTag(body, leading[i].tag);
                Append(body, i == 0 && claimedSize != 0 ? claimedSize : leading[i].size, 4);
                body.resize(body.size() + leading[i].size + (leading[i].size & 1U));
            }

            AppendTag(body, "fmt ");
            Append(body, 16, 4);
            Append(body, formatTag, 2);
            Append(body, 1, 2);
            Append(body, 48000, 4);
            Append(body, 48000 * 2, 4);
            Append(body, 2, 2);
            Append(body, 16, 2);

            AppendTag(body, "data");
            Append(body, kFrames * 2, 4);
            for (AmUInt32 i = 0; i < kFrames; ++i)
                Append(body, 16384, 2);

            std::vector<AmUInt8> bytes;
            AppendTag(bytes, "RIFF");
            Append(bytes, static_cast<AmUInt32>(body.size()), 4);
            bytes.insert(bytes.end(), body.begin(), body.end());

            bytes.resize(std::min(bytes.size(), length));

            auto file = std::make_shared<MemoryFile>();
            file->Open(bytes.size());
            file->Write(bytes.data(), bytes.size());
            file->Seek(0, eFileSeekOrigin_Start);
            return file;
        }
    };

    AM_REGISTER_TEST(core_codec_wav, can_identify_wav_with_leading_chunks);
} // namespace SparkyStudios::Audio::Amplitude::Tests
