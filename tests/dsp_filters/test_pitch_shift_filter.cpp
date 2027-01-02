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

#include <DSP/Filters/PitchShiftFilter.h>

#include "DSPTestCase.h"
#include "TestRegistry.h"

using namespace SparkyStudios::Audio::Amplitude;

namespace
{
    /// How late the output is, dry part included.
    constexpr AmUInt64 kLatency = 1024;

    // Estimates the dominant frequency of a mono buffer segment with an FFT
    // peak search over the [minFrequency, maxFrequency] band.
    AmReal32 EstimateDominantFrequencyInBand(
        const AudioBuffer& buffer, AmUInt64 start, AmUInt64 windowSize, AmUInt32 sampleRate, AmReal32 minFrequency, AmReal32 maxFrequency)
    {
        FFT fft;
        fft.Initialize(windowSize);

        AudioBuffer window(windowSize, 1);
        for (AmUInt64 i = 0; i < windowSize; ++i)
        {
            const AmReal32 hann = 0.5f - 0.5f * std::cos(2.0f * AM_PI32 * static_cast<AmReal32>(i) / static_cast<AmReal32>(windowSize));
            window[0][i] = buffer[0][start + i] * hann;
        }

        SplitComplex spectrum;
        fft.Forward(window[0].begin(), spectrum);

        const AmReal32 binWidth = static_cast<AmReal32>(sampleRate) / static_cast<AmReal32>(windowSize);
        const AmSize firstBin = std::max<AmSize>(1, static_cast<AmSize>(minFrequency / binWidth));
        const AmSize lastBin = std::min<AmSize>(spectrum.GetSize() - 1, static_cast<AmSize>(maxFrequency / binWidth));

        AmSize peakBin = firstBin;
        AmReal32 peakMag = 0.0f;
        for (AmSize s = firstBin; s <= lastBin; ++s)
        {
            const AmReal32 mag = std::sqrt(spectrum.re()[s] * spectrum.re()[s] + spectrum.im()[s] * spectrum.im()[s]);
            if (mag > peakMag)
            {
                peakMag = mag;
                peakBin = s;
            }
        }

        return static_cast<AmReal32>(peakBin) * binWidth;
    }
} // namespace

namespace SparkyStudios::Audio::Amplitude::Tests
{
    AM_TEST_CASE(DSPTestCase, dsp_filters, pitch_shift_filter_shifts_sine_by_semitones)
    {
    public:
        void Run() override
        {
            constexpr AmUInt64 kFrames = 16384;
            constexpr AmUInt64 kSettled = 4096;
            constexpr AmUInt64 kWindow = 8192;
            constexpr AmUInt32 kSampleRate = 48000;
            constexpr AmReal32 kInputFrequency = 440.0f;
            constexpr AmReal32 shiftSemitones = 7.0f;

            auto filter = amshared(PitchShiftFilter);

            // Out-of-range shifts are rejected.
            AM_EXPECT(filter->Initialize(-24.5f) == eErrorCode_InvalidParameter);
            AM_EXPECT(filter->Initialize(24.5f) == eErrorCode_InvalidParameter);
            AM_EXPECT(filter->Initialize(shiftSemitones) == eErrorCode_Success);

            // Parameter metadata.
            AM_EXPECT(filter->GetParameterCount() == PitchShiftFilter::ATTRIBUTE_LAST);
            AM_EXPECT(filter->GetParameterCount() == 2);

            AM_EXPECT(filter->GetParameterName(PitchShiftFilter::ATTRIBUTE_WET) == "Wet");
            AM_EXPECT(filter->GetParameterName(PitchShiftFilter::ATTRIBUTE_SHIFT) == "Pitch Shift");

            AM_EXPECT(filter->GetParameterType(PitchShiftFilter::ATTRIBUTE_WET) == eParameterType_Float);
            AM_EXPECT(filter->GetParameterType(PitchShiftFilter::ATTRIBUTE_SHIFT) == eParameterType_Float);

            AM_EXPECT(filter->GetParameterMin(PitchShiftFilter::ATTRIBUTE_WET) == 0.0f);
            AM_EXPECT(filter->GetParameterMax(PitchShiftFilter::ATTRIBUTE_WET) == 1.0f);
            AM_EXPECT(filter->GetParameterMin(PitchShiftFilter::ATTRIBUTE_SHIFT) == -24.0f);
            AM_EXPECT(filter->GetParameterMax(PitchShiftFilter::ATTRIBUTE_SHIFT) == 24.0f);

            auto instance = filter->CreateInstance();
            AM_EXPECT_NOT(instance == nullptr);

            // Parameter plumbing: the instance must start from the shift given
            // to the parent filter.
            AM_EXPECT(instance->GetParameter(PitchShiftFilter::ATTRIBUTE_SHIFT) == shiftSemitones);

            // The loudest partial is the sine at its new frequency, as loud as before.
            for (const AmReal32 semitones : { -24.0f, -12.0f, -5.0f, -1.0f, 1.0f, 7.0f, 12.0f, 24.0f })
            {
                AM_EXPECT(filter->Initialize(semitones) == eErrorCode_Success);
                const auto shifter = filter->CreateInstance();

                AudioBuffer input(kFrames, 1);
                AudioBuffer output(kFrames, 1);
                GenerateSineWaveAtFrequency(input, kSampleRate, kInputFrequency, 0.5f);
                shifter->Process(input, output, kFrames, kSampleRate);

                const AmReal32 expected = kInputFrequency * std::pow(2.0f, semitones / 12.0f);
                const AmReal32 peak = EstimateDominantFrequencyInBand(output, kSettled, kWindow, kSampleRate, 0.0f, 24000.0f);
                AM_EXPECT(std::abs(peak - expected) <= static_cast<AmReal32>(kSampleRate) / static_cast<AmReal32>(kWindow));

                AmReal32 energy = 0.0f;
                for (AmUInt64 i = kSettled; i < kFrames; ++i)
                    energy += output[0][i] * output[0][i];

                const AmReal32 rms = std::sqrt(energy / static_cast<AmReal32>(kFrames - kSettled));
                AM_EXPECT(std::abs(rms / (0.5f * std::sqrt(0.5f)) - 1.0f) < 0.1f);
            }
        }
    };

    AM_REGISTER_TEST(dsp_filters, pitch_shift_filter_shifts_sine_by_semitones);

    AM_TEST_CASE(DSPTestCase, dsp_filters, pitch_shift_filter_with_zero_shift_is_identity)
    {
    public:
        void Run() override
        {
            constexpr AmUInt64 frameCount = 4096;
            constexpr AmUInt16 channelCount = 1;
            constexpr AmUInt32 sampleRate = 48000;

            auto filter = amshared(PitchShiftFilter);
            AM_EXPECT(filter->Initialize(0.0f) == eErrorCode_Success);

            auto instance = filter->CreateInstance();
            AM_EXPECT_NOT(instance == nullptr);

            AudioBuffer input(frameCount, channelCount);
            AudioBuffer output(frameCount, channelCount);

            // Off-bin-center frequencies stress the true-frequency estimation.
            GenerateMultiTone(input, sampleRate, { 100.0f, 1000.0f, 4400.0f, 12000.0f }, 0.2f);

            instance->Process(input, output, frameCount, sampleRate);

            // Nothing moves: only the latency remains.
            for (AmUInt64 i = kLatency; i < frameCount; ++i)
                AM_EXPECT(std::abs(output[0][i] - input[0][i - kLatency]) < 1e-3f);
        }
    };

    AM_REGISTER_TEST(dsp_filters, pitch_shift_filter_with_zero_shift_is_identity);

    AM_TEST_CASE(DSPTestCase, dsp_filters, pitch_shift_filter_does_not_depend_on_the_layout)
    {
    public:
        void Run() override
        {
            constexpr AmUInt64 kFrames = 8192;
            constexpr AmUInt32 kSampleRate = 48000;

            const auto filter = amshared(PitchShiftFilter);
            AM_EXPECT(filter->Initialize(4.0f) == eErrorCode_Success);

            AudioBuffer input(kFrames, 2);
            GenerateMultiTone(input, kSampleRate, { 220.0f, 1330.0f }, 0.3f);
            for (AmUInt64 i = 0; i < kFrames; ++i)
                input[1][i] = 0.4f * std::sin(2.0f * AM_PI32 * 700.0f * static_cast<AmReal32>(i) / static_cast<AmReal32>(kSampleRate));

            AudioBuffer stereo(kFrames, 2);
            filter->CreateInstance()->Process(input, stereo, kFrames, kSampleRate);

            for (AmUInt16 c = 0; c < 2; ++c)
            {
                // Each channel on its own, in place, in blocks unrelated to the windows of the filter.
                constexpr AmUInt64 kBlock = 100;
                const auto instance = filter->CreateInstance();
                AudioBuffer block(kBlock, 1);
                for (AmUInt64 start = 0; start + kBlock <= kFrames; start += kBlock)
                {
                    std::copy_n(input[c].begin() + start, kBlock, block[0].begin());
                    instance->Process(block, block, kBlock, kSampleRate);
                    for (AmUInt64 i = 0; i < kBlock; ++i)
                        AM_EXPECT_EQ(block[0][i], stereo[c][start + i]);
                }
            }
        }
    };

    AM_REGISTER_TEST(dsp_filters, pitch_shift_filter_does_not_depend_on_the_layout);

    AM_TEST_CASE(DSPTestCase, dsp_filters, pitch_shift_filter_keeps_its_dry_part_in_time)
    {
    public:
        void Run() override
        {
            constexpr AmUInt64 kFrames = 4096;

            const auto filter = amshared(PitchShiftFilter);
            AM_EXPECT(filter->Initialize(12.0f) == eErrorCode_Success);
            const auto instance = filter->CreateInstance();
            instance->SetParameter(PitchShiftFilter::ATTRIBUTE_WET, 0.0f);

            AudioBuffer input(kFrames, 1);
            AudioBuffer output(kFrames, 1);
            GenerateImpulse(input, 1.0f, 10);
            instance->Process(input, output, kFrames, 48000);

            for (AmUInt64 i = 0; i < kFrames; ++i)
                AM_EXPECT_EQ(output[0][i], i == 10 + kLatency ? 1.0f : 0.0f);
        }
    };

    AM_REGISTER_TEST(dsp_filters, pitch_shift_filter_keeps_its_dry_part_in_time);

    AM_TEST_CASE(DSPTestCase, dsp_filters, pitch_shift_filter_recovers_from_an_invalid_input)
    {
    public:
        void Run() override
        {
            constexpr AmUInt64 kFrames = 16384;

            const auto filter = amshared(PitchShiftFilter);
            AM_EXPECT(filter->Initialize(12.0f) == eErrorCode_Success);
            const auto instance = filter->CreateInstance();

            AudioBuffer input(kFrames, 1);
            AudioBuffer output(kFrames, 1);
            GenerateSineWaveAtFrequency(input, 48000, 440.0f);
            input[0][100] = std::numeric_limits<AmReal32>::quiet_NaN();
            instance->Process(input, output, kFrames, 48000);

            AmReal32 peak = 0.0f;
            bool valid = true;
            for (AmUInt64 i = kFrames / 2; i < kFrames; ++i)
            {
                valid = valid && std::isfinite(output[0][i]);
                peak = std::max(peak, std::abs(output[0][i]));
            }
            AM_EXPECT(valid);
            AM_EXPECT(peak > 0.5f);
        }
    };

    AM_REGISTER_TEST(dsp_filters, pitch_shift_filter_recovers_from_an_invalid_input);
} // namespace SparkyStudios::Audio::Amplitude::Tests
