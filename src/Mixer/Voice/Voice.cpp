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
#include <cmath>

#include <SparkyStudios/Audio/Amplitude/Math/Utils.h>

#include <Mixer/Voice/VirtualCursor.h>
#include <Mixer/Voice/Voice.h>

namespace SparkyStudios::Audio::Amplitude
{
    namespace
    {
        constexpr AmReal64 kHalfPi = AM_PI / 2.0;

        void Silence(AudioBuffer& buffer, AmUInt64 begin, AmUInt64 end)
        {
            for (AmSize c = 0; c < buffer.GetChannelCount(); ++c)
                std::fill(buffer[c].begin() + begin, buffer[c].begin() + end, 0.0f);
        }
    } // namespace

    bool Voice::Initialize(const VoiceSettings& settings)
    {
        if (!settings.source.IsValid() || settings.outputRate == 0 || settings.maxBlockFrames == 0 ||
            ChannelLayout::FromChannelCount(settings.source.channels) == nullptr)
            return false;

        _settings = settings;
        _speed = settings.speed > 0.0 && std::isfinite(settings.speed) ? settings.speed : 1.0;
        _speedRampStart = _speedRampEnd = _speed;
        _settings.speed = _speed;

        // Slots bind the current stream: set it first so a re-initialized voice never reads the previous one.
        _current = settings.source.stream;

        for (auto& slot : _slots)
            if (!InitializeSlot(slot, settings.startPosition))
                return false;

        _primary = 0;
        _seekOnStart = settings.source.IsStreamed();
        _incoming = nullptr;
        _envelope.Initialize(settings.curve, settings.outputRate);
        _envelope.SetGain(settings.fadeIn > 0.0 ? 0.0f : 1.0f);
        _gains = AudioBuffer(settings.maxBlockFrames, 1);
        _scratch = AudioBuffer(settings.maxBlockFrames, settings.source.channels);

        _crossfadeFrames = AM_MAX(MillisecondsToFrames(kSeekCrossfade, settings.outputRate), 1ULL);
        _crossfadeRemaining = 0;
        _crossfadePosition = 0;
        _incomingReport = {};
        _commandCount = _segmentCount = _seekCount = 0;
        _mailbox.Clear();

        _state = eVoiceState::Scheduled;
        _started = false;
        _startFrame = settings.startFrame;
        _fading = _positionPending = _audible = _sourceDone = false;
        _fadeTarget = eVoiceFadeTarget::None;
        _lateCommands = 0;
        _evictedCommands = 0;

        _publishedState.store(_state, std::memory_order_release);
        _publishedPlace.Store(GetReportedPlace(_slots[0], kVoiceAsap));
        _publishedLate.store(0, std::memory_order_release);
        _publishedEvicted.store(0, std::memory_order_release);
        return true;
    }

    bool Voice::InitializeSlot(VoiceStreamSlot& slot, AmUInt64 position, StreamSource* stream) const
    {
        return InitializeSlot(slot, position, _settings.loopCount, stream);
    }

    bool Voice::InitializeSlot(VoiceStreamSlot& slot, AmUInt64 position, AmUInt32 loopCount, StreamSource* stream) const
    {
        // A streamed source always carries a bound stream: never the stand-in the voice was created over, and never a
        // stream the voice has swapped away from (settings are not updated by swaps): read the voice's current stream.
        VoiceSource source = _settings.source;
        if (source.IsStreamed())
        {
            // A slot with its own stream never looks at the voice's current one: the audio thread owns it and swaps it.
            if (stream != nullptr)
                source.stream = stream;
            else if (_current != nullptr)
                source.stream = _current;
        }

        AMPLITUDE_ASSERT(!source.IsStreamed() || source.stream != nullptr);

        slot.reader.Initialize(source, _settings.regionStart, _settings.regionEnd, _settings.loop, loopCount);
        if (!slot.stream.Initialize(
                _settings.resamplerName, _settings.source.sampleRate, _settings.outputRate, _settings.source.channels,
                _settings.maxBlockFrames))
            return false;

        // A streamed source cannot be primed here: its ring is still empty. StartPlaying() seeks to the start position.
        if (!_settings.source.IsStreamed())
            slot.stream.Seek(slot.reader, position);

        slot.stream.SetSpeed(_settings.speed);
        return true;
    }

    void Voice::BindStream(StreamSource* stream)
    {
        // The stand-in the voice was created over dies with its creator: settings must never keep pointing at it.
        _settings.source.stream = stream;
        _slots[0].reader.BindStream(stream);
        _slots[1].reader.BindStream(stream);
        _current = stream;
        _incoming = nullptr;
    }

    AmUInt64 Voice::SortKey(const VoiceCommand& command)
    {
        return command.frame == kVoiceAsap ? 0 : command.frame;
    }

    void Voice::Enqueue(const VoiceCommand& command)
    {
        const AmUInt64 key = SortKey(command);

        // Commands are never dropped: when full, evict the latest-stamped pending command to make room, then insert
        // the new one in sorted position (stable).
        AmSize count = _commandCount;
        if (count == kMaxPendingCommands)
        {
            --count;
            ++_evictedCommands;

            // An evicted stream seek will never be adopted: retire its stream (unless it is the one being read).
            if (_commands[count].kind == eVoiceCommandKind::Seek)
            {
                RetireStream(_commands[count].stream);
                FlushRetired(_blockClock);
            }
        }

        AmSize index = count;
        while (index > 0 && SortKey(_commands[index - 1]) > key)
        {
            _commands[index] = _commands[index - 1];
            --index;
        }

        _commands[index] = command;
        _commandCount = count + 1;
    }

    void Voice::SetSpeed(AmReal64 speed)
    {
        SetSpeedRamp(speed, speed, 0);
    }

    void Voice::SetSpeedRamp(AmReal64 startSpeed, AmReal64 endSpeed, AmUInt64 outputFrames)
    {
        if (!std::isfinite(startSpeed) || startSpeed <= 0.0)
            startSpeed = 1.0;
        if (!std::isfinite(endSpeed) || endSpeed <= 0.0)
            endSpeed = 1.0;

        // The published ramp is the whole of ApplySpeedTo()'s state, so a call that only shortens or lengthens it
        // still republishes: dropping it would leave a stream that joins mid-ramp replaying a stale span.
        if (startSpeed == _speedRampStart && endSpeed == _speedRampEnd && outputFrames == _speedRampFrames)
            return;

        _speedRampStart = startSpeed;
        _speedRampEnd = endSpeed;
        _speedRampFrames = outputFrames;
        _speed = 0.5 * (startSpeed + endSpeed);

        for (auto& slot : _slots)
            slot.stream.SetSpeedRamp(startSpeed, endSpeed, outputFrames);
    }

    void Voice::ApplySpeedTo(ResampleStream& stream) const
    {
        stream.SetSpeedRamp(_speedRampStart, _speedRampEnd, _speedRampFrames);
    }

    AmUInt64 Voice::EffectiveFrame(const VoiceCommand& command) const
    {
        return command.frame == kVoiceAsap ? _blockClock : AM_MAX(command.frame, _blockClock);
    }

    AmUInt64 Voice::NextCommandFrame() const
    {
        return _commandCount > 0 ? EffectiveFrame(_commands[0]) : kVoiceAsap;
    }

    AmUInt64 Voice::NextTransitionFrame() const
    {
        AmUInt64 next = kVoiceAsap;

        if (_state == eVoiceState::Scheduled && _startFrame != kVoiceAsap)
            next = AM_MAX(_startFrame, _blockClock);

        if (_fading)
            next = AM_MIN(next, _fadeEnd);

        return next;
    }

    bool Voice::IsSounding() const
    {
        return _state == eVoiceState::Playing || _state == eVoiceState::FadingOut || _state == eVoiceState::Ending;
    }

    void Voice::BeginBlock(AmUInt64 blockClock, AmUInt64 frames)
    {
        AMPLITUDE_ASSERT(frames <= _gains.GetFrameCount());

        // A seek left over from a block that never rendered the primary stream is dropped, not leaked.
        for (AmSize i = 0; i < _seekCount; ++i)
            RetireStream(_seeks[i].stream);

        FlushRetired(_blockClock);

        _blockClock = blockClock;
        _blockFrames = frames;
        _segmentCount = 0;
        _seekCount = 0;
        _audible = false;

        if (_state == eVoiceState::Scheduled)
        {
            if (_startFrame == kVoiceAsap)
            {
                _startFrame = blockClock;
            }
            else if (_startFrame < blockClock)
            {
                ++_lateCommands;
                _startFrame = blockClock;
            }
        }

        const AmUInt64 blockEnd = blockClock + frames;
        AmUInt64 at = blockClock;

        while (true)
        {
            const AmUInt64 next = AM_MAX(AM_MIN(AM_MIN(NextCommandFrame(), NextTransitionFrame()), blockEnd), at);
            EmitSegment(at - blockClock, next - blockClock);
            at = next;

            if (at >= blockEnd)
                break;

            HandleTransitions(at);
            ApplyCommandsAt(at);
        }
    }

    void Voice::EmitSegment(AmUInt64 begin, AmUInt64 end)
    {
        if (end <= begin)
            return;

        _envelope.Render(_gains[0], begin, end - begin);

        const bool play = IsSounding();
        _audible |= play;

        if (_segmentCount > 0 && _segments[_segmentCount - 1].play == play && _segments[_segmentCount - 1].end == begin)
        {
            _segments[_segmentCount - 1].end = end;
            return;
        }

        if (_segmentCount < kMaxSegments)
            _segments[_segmentCount++] = { begin, end, play };
        else
            _segments[_segmentCount - 1].end = end;
    }

    void Voice::HandleTransitions(AmUInt64 frame)
    {
        if (_state == eVoiceState::Scheduled && _startFrame != kVoiceAsap && _startFrame <= frame)
            StartPlaying(frame);

        if (_fading && _fadeEnd <= frame)
            FinishFade(frame);
    }

    void Voice::ApplyCommandsAt(AmUInt64 frame)
    {
        AmSize applied = 0;
        while (applied < _commandCount && EffectiveFrame(_commands[applied]) <= frame)
        {
            const VoiceCommand& command = _commands[applied];
            if (command.frame != kVoiceAsap && command.frame < _blockClock)
                ++_lateCommands;

            Apply(command, frame);
            ++applied;
        }

        std::move(_commands.begin() + applied, _commands.begin() + _commandCount, _commands.begin());
        _commandCount -= applied;
    }

    void Voice::Apply(const VoiceCommand& command, AmUInt64 frame)
    {
        switch (command.kind)
        {
        case eVoiceCommandKind::Stop:
        case eVoiceCommandKind::Release:
            {
                const bool release = command.kind == eVoiceCommandKind::Release;
                if (_state == eVoiceState::Finished || _state == eVoiceState::Idle)
                    break;

                if (_state == eVoiceState::Scheduled || _state == eVoiceState::Paused)
                {
                    if (release)
                    {
                        Post(eVoiceEventKind::FadedOut, frame, eVoiceFadeTarget::Released);
                        _positionPending = true;
                    }

                    Finish(frame);
                    break;
                }

                const AmTime duration = release && command.duration <= 0.0 ? kStealFade : command.duration;
                BeginFade(0.0f, duration, frame, release ? eVoiceFadeTarget::Released : eVoiceFadeTarget::Stopped, command.curve);
                _state = eVoiceState::FadingOut;
                break;
            }

        case eVoiceCommandKind::Pause:
            if (_state == eVoiceState::Playing || _state == eVoiceState::Ending)
            {
                BeginFade(0.0f, command.duration, frame, eVoiceFadeTarget::Paused);
                _state = eVoiceState::FadingOut;
            }
            else if (_state == eVoiceState::Scheduled)
            {
                _state = eVoiceState::Paused;
                _envelope.SetGain(0.0f);
                Post(eVoiceEventKind::FadedOut, frame, eVoiceFadeTarget::Paused);
                _positionPending = true;
            }
            break;

        case eVoiceCommandKind::Resume:
            if (_state == eVoiceState::Paused || (_state == eVoiceState::FadingOut && _fadeTarget == eVoiceFadeTarget::Paused))
            {
                // A voice paused before it ever started begins now, exactly as a scheduled start would.
                if (!_started)
                    StartPlaying(frame);

                _state = eVoiceState::Playing;
                BeginFade(1.0f, command.duration, frame, eVoiceFadeTarget::None);
            }
            break;

        case eVoiceCommandKind::Seek:
            // A streamed voice reads one ring at a time: a seek must hand it the stream to read next.
            AMPLITUDE_ASSERT(command.stream != nullptr || !_settings.source.IsStreamed());

            if (IsSounding())
            {
                if (_seekCount < _seeks.size())
                    _seeks[_seekCount++] = { frame - _blockClock, command.position, command.stream };
                else
                {
                    RetireStream(command.stream);
                    FlushRetired(frame);
                }

                if (_state == eVoiceState::Ending)
                    _state = eVoiceState::Playing;
            }
            else if (_state == eVoiceState::Paused || _state == eVoiceState::Scheduled)
            {
                // Cancel any crossfade left over from a seek that armed before the voice stopped sounding.
                CancelCrossfade(frame);
                BindDirect(command.stream, command.position, frame);
                FlushRetired(frame);
                _primePending = true;
                _seekOnStart = false;

                // The explicit position wins over a virtual cursor this voice was resuming from.
                _settings.startPositionClock = kVoiceAsap;
            }
            else
            {
                // Idle or Finished: the voice cannot seek, so the stream it carried is never adopted.
                RetireStream(command.stream);
                FlushRetired(frame);
            }
            break;
        }
    }

    void Voice::CancelCrossfade(AmUInt64 frame)
    {
        if (_crossfadeRemaining == 0)
            return;

        // Promote the incoming stream first if it had already become dominant (at or past the midpoint, as in ArmSeek).
        if (_crossfadePosition >= _crossfadeFrames / 2)
        {
            _primary = 1 - _primary;

            // The outgoing stream is no longer read; the incoming one is current now.
            if (_incoming != nullptr)
            {
                RetireStream(_current);
                _current = _incoming;
                PostStreamSwapped(frame);
            }
        }
        else
        {
            // The incoming stream lost: it is never read (the caller flushes, it may be re-bound right after).
            RetireStream(_incoming);
        }

        _incoming = nullptr;
        _crossfadeRemaining = 0;
    }

    void Voice::BindDirect(StreamSource* stream, AmUInt64 position, AmUInt64 frame)
    {
        VoiceStreamSlot& slot = _slots[_primary];
        if (stream != nullptr && stream != _current)
        {
            slot.reader.BindStream(stream);
            RetireStream(_current);
            _current = stream;
            PostStreamSwapped(frame);
        }

        slot.stream.Seek(slot.reader, position);
    }

    AmUInt32 Voice::GetTotalPasses() const
    {
        return _settings.loop ? _settings.loopCount : 0;
    }

    StreamPlace::Value Voice::GetStartPlaceAt(AmUInt64 frame) const
    {
        if (_settings.startPositionClock == kVoiceAsap || frame == kVoiceAsap || frame <= _settings.startPositionClock)
            return { _settings.startPosition, 0 };

        const VoiceStreamSlot& slot = _slots[_primary];
        const AmReal64 rate = static_cast<AmReal64>(_settings.source.sampleRate) * _speed / static_cast<AmReal64>(_settings.outputRate);

        VirtualCursor cursor;
        cursor.Anchor(
            _settings.startPosition, _settings.startPositionClock, rate, slot.reader.GetRegionStart(), slot.reader.GetRegionEnd(),
            slot.reader.IsLooping(), GetTotalPasses());

        return StreamPlace::At(cursor, frame, GetTotalPasses());
    }

    StreamPlace::Value Voice::GetReportedPlace(const VoiceStreamSlot& slot, AmUInt64 frame) const
    {
        // A streamed reader sits at its region start until StartPlaying() seeks it: report where it would start instead.
        if (_seekOnStart)
            return GetStartPlaceAt(frame);

        return { slot.stream.GetSourcePosition(slot.reader),
                 StreamPlace::GetPassesDone(GetTotalPasses(), slot.stream.GetPassesLeft(slot.reader)) };
    }

    void Voice::StartPlaying(AmUInt64 frame)
    {
        _state = eVoiceState::Playing;
        _started = true;

        // Resuming a virtual cursor: startPosition is the source frame that was heard at startPositionClock, so
        // advance the primary reader to where the cursor would be by this actual start frame, over the passes it went through.
        const bool resumesCursor = _settings.startPositionClock != kVoiceAsap && frame > _settings.startPositionClock;
        if (resumesCursor || _seekOnStart)
        {
            VoiceStreamSlot& slot = _slots[_primary];
            const StreamPlace::Value place = GetStartPlaceAt(frame);
            if (const AmUInt32 total = GetTotalPasses(); total != 0)
                slot.reader.SetLoopCount(total - place.passesDone);

            slot.stream.Seek(slot.reader, place.position);
            _seekOnStart = false;
        }

        _primePending = true;

        Post(eVoiceEventKind::Started, frame);

        if (_settings.fadeIn > 0.0)
            BeginFade(1.0f, _settings.fadeIn, frame, eVoiceFadeTarget::None, _settings.fadeInCurve.get());
    }

    void Voice::BeginFade(AmReal32 target, AmTime duration, AmUInt64 frame, eVoiceFadeTarget fadeTarget, FaderInstance* curve)
    {
        const AmUInt64 length = _envelope.FadeTo(target, duration, curve);
        _fading = true;
        _fadeEnd = frame + length;
        _fadeTarget = fadeTarget;
    }

    void Voice::FinishFade(AmUInt64 frame)
    {
        _fading = false;
        const eVoiceFadeTarget target = _fadeTarget;
        _fadeTarget = eVoiceFadeTarget::None;

        switch (target)
        {
        case eVoiceFadeTarget::None:
            break;
        case eVoiceFadeTarget::Paused:
            _state = eVoiceState::Paused;
            Post(eVoiceEventKind::FadedOut, frame, eVoiceFadeTarget::Paused);
            _positionPending = true;
            break;
        case eVoiceFadeTarget::Stopped:
            Post(eVoiceEventKind::FadedOut, frame, eVoiceFadeTarget::Stopped);
            Finish(frame);
            break;
        case eVoiceFadeTarget::Released:
            Post(eVoiceEventKind::FadedOut, frame, eVoiceFadeTarget::Released);
            _positionPending = true;
            Finish(frame);
            break;
        }
    }

    void Voice::Finish(AmUInt64 frame)
    {
        _state = eVoiceState::Finished;
        _fading = false;
        Post(eVoiceEventKind::Finished, frame);
    }

    void Voice::Post(eVoiceEventKind kind, AmUInt64 frame, eVoiceFadeTarget target, AmUInt32 count, const StreamSource* stream)
    {
        _mailbox.Post(VoiceEvent{ _settings.layer, _settings.id, kind, target, frame, 0, count, stream });
    }

    void Voice::PostStreamSwapped(AmUInt64 frame)
    {
        Post(eVoiceEventKind::StreamSwapped, frame, eVoiceFadeTarget::None, 1, _current);
    }

    void Voice::PostStreamDropped(const StreamSource* stream, AmUInt64 frame)
    {
        if (stream != nullptr)
            Post(eVoiceEventKind::StreamDropped, frame, eVoiceFadeTarget::None, 1, stream);
    }

    void Voice::RetireStream(const StreamSource* stream)
    {
        if (stream == nullptr)
            return;

        for (AmSize i = 0; i < _retiredCount; ++i)
            if (_retired[i] == stream)
                return;

        if (_retiredCount < _retired.size())
            _retired[_retiredCount++] = stream;
        else if (stream != _current && stream != _incoming)
            PostStreamDropped(stream, _blockClock); // Unreachable in practice; never loses a drop.
    }

    void Voice::FlushRetired(AmUInt64 frame)
    {
        // A stream is only reported once the operation is over, and never while the voice still reads or is adopting it.
        for (AmSize i = 0; i < _retiredCount; ++i)
            if (_retired[i] != _current && _retired[i] != _incoming)
                PostStreamDropped(_retired[i], frame);

        _retiredCount = 0;
    }

    void Voice::RenderPrimary(AudioBuffer& source)
    {
        AmSize seek = 0;

        for (AmSize s = 0; s < _segmentCount; ++s)
        {
            const Segment& segment = _segments[s];
            AmUInt64 a = segment.begin;

            while (a < segment.end)
            {
                if (!segment.play || _sourceDone)
                {
                    Silence(source, a, segment.end);
                    break;
                }

                AmUInt64 b = segment.end;
                if (seek < _seekCount)
                {
                    if (_seeks[seek].offset <= a)
                    {
                        ArmSeek(_seeks[seek].position, _seeks[seek].offset, _seeks[seek].stream);
                        ++seek;
                        continue;
                    }

                    b = AM_MIN(b, _seeks[seek].offset);
                }

                RenderPlayRange(source, a, b);
                a = b;
            }
        }

        // A seek that landed where nothing plays (the source already finished) repositions directly. Only the last
        // seek's position matters, and only the last stream seek's stream is adopted: earlier ones are retired.
        if (seek < _seekCount)
        {
            CancelCrossfade(_blockClock + _seeks[seek].offset);

            StreamSource* stream = nullptr;
            for (AmSize i = seek; i < _seekCount; ++i)
            {
                if (_seeks[i].stream == nullptr)
                    continue;

                RetireStream(stream);
                stream = _seeks[i].stream;
            }

            const SeekOp& last = _seeks[_seekCount - 1];
            BindDirect(stream, last.position, _blockClock + last.offset);
            FlushRetired(_blockClock + last.offset);
        }

        // Every seek is consumed: BeginBlock() only finds leftovers when a block never rendered the primary stream.
        _seekCount = 0;
    }

    void Voice::RenderPlayRange(AudioBuffer& source, AmUInt64 begin, AmUInt64 end)
    {
        AmUInt64 a = begin;

        if (_primePending && _crossfadeRemaining == 0 && !_sourceDone)
        {
            HandlePrimaryReport(Prime(_slots[_primary]), a);
            _primePending = false;
        }

        if (_crossfadeRemaining > 0)
        {
            const AmUInt64 n = AM_MIN(end - a, _crossfadeRemaining);
            VoiceStreamSlot& from = _slots[_primary];
            VoiceStreamSlot& to = _slots[1 - _primary];

            if (from.stream.Pull(from.reader, _scratch, a, n).underrun)
                Post(eVoiceEventKind::Underrun, _blockClock + a);

            MergeIncomingReport(to.stream.Pull(to.reader, source, a, n));

            const AmSize channels = source.GetChannelCount();
            for (AmUInt64 i = 0; i < n; ++i)
            {
                const AmReal64 t = (static_cast<AmReal64>(_crossfadePosition + i) + 0.5) / static_cast<AmReal64>(_crossfadeFrames);

                // The time is warped through a raised cosine, so the incoming gain starts and the outgoing gain ends with a
                // zero slope (no corner), and the power stays constant.
                const AmReal64 warped = 0.5 - 0.5 * std::cos(AM_PI * t);
                const AmReal64 angle = warped * kHalfPi;
                const AmReal64 fadeOut = std::cos(angle);
                const AmReal64 fadeIn = std::sin(angle);

                for (AmSize c = 0; c < channels; ++c)
                    source[c][a + i] = static_cast<AmReal32>(_scratch[c][a + i] * fadeOut + source[c][a + i] * fadeIn);
            }

            _crossfadePosition += n;
            _crossfadeRemaining -= n;
            if (_crossfadeRemaining == 0)
            {
                // The incoming stream is primary now: only here does what it reported (a seek that primed past the end, a
                // loop seam) concern the voice. Until then the outgoing stream keeps sounding.
                _primary = 1 - _primary;
                const auto report = _incomingReport;
                _incomingReport = {};
                HandlePrimaryReport(report, a + n);

                // The incoming stream is current now; the outgoing one is no longer read.
                if (_incoming != nullptr)
                {
                    RetireStream(_current);
                    _current = _incoming;
                    _incoming = nullptr;
                    PostStreamSwapped(_blockClock + a + n);
                    FlushRetired(_blockClock + a + n);
                }
            }

            a += n;
        }

        if (a < end && !_sourceDone)
        {
            VoiceStreamSlot& slot = _slots[_primary];
            HandlePrimaryReport(slot.stream.Pull(slot.reader, source, a, end - a), a);
        }
        else if (a < end)
        {
            Silence(source, a, end);
        }
    }

    void Voice::ArmSeek(AmUInt64 position, AmUInt64 offset, StreamSource* stream)
    {
        // A seek during a crossfade promotes the incoming stream to outgoing only once it dominates (at or past the
        // midpoint). Before that the outgoing stream is the louder one: keep it and re-target the incoming slot, which
        // avoids a cut.
        if (_crossfadeRemaining > 0 && _crossfadePosition >= _crossfadeFrames / 2)
        {
            _primary = 1 - _primary;

            // The promoted stream is primary: what it reported so far counts now.
            const auto promoted = _incomingReport;
            _incomingReport = {};
            HandlePrimaryReport(promoted, offset);

            // The promoted stream is current: the stream it replaced is no longer read.
            if (_incoming != nullptr)
            {
                RetireStream(_current);
                _current = _incoming;
                PostStreamSwapped(_blockClock + offset);
            }
        }
        else if (_crossfadeRemaining > 0)
        {
            // The incoming stream is replaced before it ever became primary: it is never read, unless the seek re-sends it.
            RetireStream(_incoming);
        }

        _incoming = nullptr;

        // The seek reopens the source: the outgoing stream plays on for the crossfade.
        _sourceDone = false;

        VoiceStreamSlot& to = _slots[1 - _primary];
        to.reader = _slots[_primary].reader;
        if (stream != nullptr)
        {
            to.reader.BindStream(stream);
            _incoming = stream != _current ? stream : nullptr;
        }

        to.stream.Seek(to.reader, position);
        ApplySpeedTo(to.stream);

        // Priming may run into loop seams or the end of the source. Those belong to the incoming stream: they are applied
        // once it becomes primary, never now, or a seek near the end would finish the voice and cut the outgoing stream.
        _incomingReport = {};
        MergeIncomingReport(Prime(to));

        // The incoming stream is primed here, so the start priming must not run a second time on top of it.
        _primePending = false;

        _crossfadeRemaining = _crossfadeFrames;
        _crossfadePosition = 0;

        FlushRetired(_blockClock + offset);
    }

    void Voice::MergeIncomingReport(const ResampleStream::PullReport& report)
    {
        // Frames are relative to the block that applies the report (the crossfade's end), so only the flags and counts are kept.
        _incomingReport.wraps += report.wraps;
        _incomingReport.ended |= report.ended;
        _incomingReport.finished |= report.finished;
        _incomingReport.error |= report.error;

        if (report.underrun)
            Post(eVoiceEventKind::Underrun, _blockClock);
    }

    ResampleStream::PullReport Voice::Prime(VoiceStreamSlot& slot)
    {
        // Discard the resampler's reported delay so source frame 0 lands on the start frame. The built-in resamplers
        // report none; a plugin with a delay is compensated here.
        // Rounded down: the kernel is not symmetric at every ratio, and rounding up would drop the impulse peak itself.
        const AmReal64 ratio = slot.stream.GetRatio();
        const auto frames = static_cast<AmUInt64>(std::floor(static_cast<AmReal64>(slot.stream.GetLatency()) / ratio));
        const auto chunk = static_cast<AmUInt64>(_scratch.GetFrameCount());

        // The discarded output still crossed loop seams and may have reached the end: keep those events, stamped at the
        // frame the priming stands in for.
        ResampleStream::PullReport total;

        for (AmUInt64 done = 0; done < frames && chunk > 0;)
        {
            const AmUInt64 n = AM_MIN(frames - done, chunk);
            const AmUInt64 before = slot.stream.GetInputConsumed();
            const auto report = slot.stream.Pull(slot.reader, _scratch, 0, n);
            slot.stream.AddPrimedInput(slot.stream.GetInputConsumed() - before);
            done += n;

            total.wraps += report.wraps;
            total.ended |= report.ended;
            total.finished |= report.finished;
            total.error |= report.error;
            total.underrun |= report.underrun;
        }

        return total;
    }

    void Voice::PrimeStream(VoiceStreamSlot& slot)
    {
        AM_UNUSED(Prime(slot));
    }

    void Voice::HandlePrimaryReport(const ResampleStream::PullReport& report, AmUInt64 offset)
    {
        const AmUInt64 base = _blockClock + offset;

        if (report.wraps > 0)
            Post(eVoiceEventKind::Looped, base + report.firstWrapFrame, eVoiceFadeTarget::None, report.wraps);

        if (report.ended)
        {
            Post(eVoiceEventKind::Ended, base + report.endFrame);
            if (_state == eVoiceState::Playing)
                _state = eVoiceState::Ending;
        }

        if (report.underrun)
            Post(eVoiceEventKind::Underrun, base);

        if (report.error)
            Post(eVoiceEventKind::Error, base);

        if ((report.finished || report.error) && !_sourceDone)
        {
            _sourceDone = true;

            if (_state != eVoiceState::Finished)
            {
                // The source ran out while a release fade was still running: a virtual cursor anchors on
                // FadedOut{Released}, so post it (position pending, amended in EndBlock) before Finished.
                if (_state == eVoiceState::FadingOut && _fadeTarget == eVoiceFadeTarget::Released)
                {
                    Post(eVoiceEventKind::FadedOut, base + report.finishedFrame, eVoiceFadeTarget::Released);
                    _positionPending = true;
                }

                Finish(base + report.finishedFrame);
            }
        }
    }

    ResampleStream::PullReport Voice::Render(VoiceStreamSlot& slot, AudioBuffer& source)
    {
        ResampleStream::PullReport total;

        for (AmSize s = 0; s < _segmentCount; ++s)
        {
            const Segment& segment = _segments[s];
            if (!segment.play || _sourceDone)
            {
                Silence(source, segment.begin, segment.end);
                continue;
            }

            const auto report = slot.stream.Pull(slot.reader, source, segment.begin, segment.end - segment.begin);
            total.produced += report.produced;
            total.error |= report.error;
            total.underrun |= report.underrun;

            if (report.ended && !total.ended)
            {
                total.ended = true;
                total.endFrame = segment.begin + report.endFrame;
            }

            if (report.finished && !total.finished)
            {
                total.finished = true;
                total.finishedFrame = segment.begin + report.finishedFrame;
            }
        }

        if (total.underrun)
            Post(eVoiceEventKind::Underrun, _blockClock);

        return total;
    }

    void Voice::ApplyGain(AudioBuffer& output) const
    {
        const auto& gains = _gains[0];
        for (AmSize c = 0; c < output.GetChannelCount(); ++c)
        {
            auto& channel = output[c];
            for (AmUInt64 i = 0; i < _blockFrames; ++i)
                channel[i] *= gains[i];
        }
    }

    void Voice::NotifySourcesFinished(AmUInt64 offset)
    {
        if (_state == eVoiceState::Finished)
            return;

        _sourceDone = true;
        Post(eVoiceEventKind::Ended, _blockClock + offset);
        Finish(_blockClock + offset);
    }

    void Voice::EndBlock()
    {
        // While a crossfade is active, the incoming stream is the position the voice is transitioning to; report it
        // instead of the outgoing (still primary) stream's.
        const VoiceStreamSlot& slot = _crossfadeRemaining > 0 ? _slots[1 - _primary] : _slots[_primary];
        const StreamPlace::Value place = GetReportedPlace(slot, _blockClock + _blockFrames);

        if (_positionPending)
        {
            _mailbox.Amend(eVoiceEventKind::FadedOut, place.position, place.passesDone);
            _positionPending = false;
        }

        _publishedPlace.Store(place);
        _publishedLate.store(_lateCommands, std::memory_order_release);
        _publishedEvicted.store(_evictedCommands, std::memory_order_release);
        _publishedState.store(_state, std::memory_order_release);
    }
} // namespace SparkyStudios::Audio::Amplitude
