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

#include <cstring>

#include <SparkyStudios/Audio/Amplitude/Core/Common.h>
#include <SparkyStudios/Audio/Amplitude/Core/Memory.h>

namespace SparkyStudios::Audio::Amplitude
{
    AmAlignedReal32Buffer::AmAlignedReal32Buffer()
    {
        m_data = nullptr;
        m_floats = 0;
    }

    AmResult AmAlignedReal32Buffer::Init(AmUInt32 size, bool clear)
    {
        if (m_data != nullptr)
            Release();

        if (size == 0)
            return eErrorCode_Success;

        m_data = nullptr;
        m_floats = size;

#ifndef AM_SIMD_INTRINSICS
        m_data = static_cast<AmReal32*>(ammalloc(size * sizeof(AmReal32)));
#else
        m_data = static_cast<AmReal32*>(ammalign(size * sizeof(AmReal32), AM_SIMD_ALIGNMENT));
#endif

        if (m_data == nullptr)
            return eErrorCode_OutOfMemory;

        if (clear)
            Clear();

        return eErrorCode_Success;
    }

    void AmAlignedReal32Buffer::Clear() const
    {
        if (m_data == nullptr)
            return;

        std::memset(m_data, 0, sizeof(AmReal32) * m_floats);
    }

    void AmAlignedReal32Buffer::Release()
    {
        if (m_data != nullptr)
            amfree(m_data);

        m_floats = 0;
        m_data = nullptr;
    }

    void AmAlignedReal32Buffer::CopyFrom(const AmAlignedReal32Buffer& other) const
    {
        AMPLITUDE_ASSERT(m_floats == other.m_floats);

        if (this != &other)
            std::memcpy(m_data, other.m_data, m_floats * sizeof(AmReal32));
    }

    void AmAlignedReal32Buffer::Resize(AmUInt32 size, bool clear)
    {
        if (m_data == nullptr)
        {
            Init(size, clear);
            return;
        }

        if (size != m_floats)
        {
            AmReal32* newData = nullptr;

#ifndef AM_SIMD_INTRINSICS
            newData = static_cast<AmReal32*>(amrealloc(m_data, size * sizeof(AmReal32)));
#else
            newData = static_cast<AmReal32*>(amrealign(m_data, size * sizeof(AmReal32), AM_SIMD_ALIGNMENT));
#endif

            if (newData == nullptr && size > 0)
            {
                // Allocation failed - keep original data and size
                return;
            }

            m_data = newData;
        }

        m_floats = size;

        if (clear)
            Clear();
    }

    void AmAlignedReal32Buffer::Swap(AmAlignedReal32Buffer& a, AmAlignedReal32Buffer& b)
    {
        std::swap(a.m_floats, b.m_floats);
        std::swap(a.m_data, b.m_data);
    }

    AmAlignedReal32Buffer::~AmAlignedReal32Buffer()
    {
        Release();
    }

    void SoundFormat::SetAll(
        AmUInt32 sampleRate,
        AmUInt16 numChannels,
        AmUInt32 bitsPerSample,
        AmUInt64 framesCount,
        AmUInt32 frameSize,
        eAudioSampleFormat sampleType)
    {
        _sampleRate = sampleRate;
        _numChannels = numChannels;
        _bitsPerSample = bitsPerSample;
        _framesCount = framesCount;
        _frameSize = frameSize;
        _sampleType = sampleType;
    }
} // namespace SparkyStudios::Audio::Amplitude
