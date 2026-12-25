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

#include <array>

#include <Core/Drivers/MiniAudio/Driver.h>
#include <Core/Engine.h>

#include <SparkyStudios/Audio/Amplitude/DSP/ChannelLayout.h>

#include <Mixer/Amplimix.h>
#include <Utils/ScopedDenormalFlush.h>

namespace SparkyStudios::Audio::Amplitude
{
    static void* ma_malloc(size_t sz, void* pUserData)
    {
        AM_UNUSED(pUserData);
        return ampoolmalloc(eMemoryPoolKind_Amplimix, sz);
    }

    static void* ma_realloc(void* p, size_t sz, void* pUserData)
    {
        AM_UNUSED(pUserData);
        return ampoolrealloc(eMemoryPoolKind_Amplimix, p, sz);
    }

    static void ma_free(void* p, void* pUserData)
    {
        AM_UNUSED(pUserData);
        ampoolfree(eMemoryPoolKind_Amplimix, p);
    }

    static ma_channel ToMiniaudioChannel(eSpeaker speaker)
    {
        switch (speaker)
        {
        case eSpeaker_FrontLeft:
            return MA_CHANNEL_FRONT_LEFT;
        case eSpeaker_FrontRight:
            return MA_CHANNEL_FRONT_RIGHT;
        case eSpeaker_FrontCenter:
            return MA_CHANNEL_FRONT_CENTER;
        case eSpeaker_LowFrequency:
            return MA_CHANNEL_LFE;
        case eSpeaker_BackLeft:
            return MA_CHANNEL_BACK_LEFT;
        case eSpeaker_BackRight:
            return MA_CHANNEL_BACK_RIGHT;
        case eSpeaker_SideLeft:
            return MA_CHANNEL_SIDE_LEFT;
        case eSpeaker_SideRight:
            return MA_CHANNEL_SIDE_RIGHT;
        }

        return MA_CHANNEL_NONE;
    }

    static void miniaudio_log(void* pUserData, ma_uint32 level, const char* pMessage)
    {
        AM_UNUSED(pUserData);
        AM_UNUSED(level);

        switch (level)
        {
        case MA_LOG_LEVEL_DEBUG:
            amLogDebug("%s", pMessage);
            break;
        case MA_LOG_LEVEL_INFO:
            amLogInfo("%s", pMessage);
            break;
        case MA_LOG_LEVEL_WARNING:
            amLogWarning("%s", pMessage);
            break;
        case MA_LOG_LEVEL_ERROR:
            amLogError("%s", pMessage);
            break;
        default:
            amLogCritical("%s", pMessage);
            break;
        }
    }

    static void miniaudio_mixer(ma_device* pDevice, AmVoidPtr pOutput, AmConstVoidPtr pInput, ma_uint32 frameCount)
    {
        AM_UNUSED(pInput);

        ScopedDenormalFlush denormalFlush;

        const auto* driver = static_cast<MiniAudioDriver*>(pDevice->pUserData);

        auto* mixer = driver->GetMixer();
        if (mixer == nullptr)
            return;

        mixer->MixInterleaved(pOutput, frameCount);
    }

    void miniaudio_device_notification(const ma_device_notification* pNotification)
    {
        auto* driver = static_cast<MiniAudioDriver*>(pNotification->pDevice->pUserData);

        DeviceDescription description;

        {
            const std::lock_guard lock(driver->m_deviceDescriptionMutex);

            DeviceDescription& device = driver->m_deviceDescription;
            device.mDeviceID = 0; // TODO: Compute a proper device ID
            device.mDeviceName = AmString(pNotification->pDevice->playback.name);
            device.mDeviceOutputSampleRate = pNotification->pDevice->playback.internalSampleRate;
            device.mDeviceOutputChannels = static_cast<PlaybackOutputChannels>(pNotification->pDevice->playback.internalChannels);
            device.mDeviceOutputFormat = static_cast<PlaybackOutputFormat>(pNotification->pDevice->playback.internalFormat);

            if (pNotification->type == ma_device_notification_type_started)
                device.mDeviceState = eDeviceState_Started;
            else if (pNotification->type == ma_device_notification_type_stopped)
                device.mDeviceState = eDeviceState_Stopped;

            description = device;
        }

        if (auto* mixer = driver->_mixer; mixer != nullptr)
            mixer->UpdateDevice(
                description.mDeviceID, description.mDeviceName, description.mDeviceOutputSampleRate, description.mDeviceOutputChannels,
                description.mDeviceOutputFormat);

        switch (pNotification->type)
        {
        case ma_device_notification_type_started:
            CallDeviceNotificationCallback(eDeviceNotification_Started, description, driver);
            break;
        case ma_device_notification_type_stopped:
            CallDeviceNotificationCallback(eDeviceNotification_Stopped, description, driver);
            break;
        case ma_device_notification_type_rerouted:
            CallDeviceNotificationCallback(eDeviceNotification_Rerouted, description, driver);
            break;
        case ma_device_notification_type_interruption_began:
            amLogDebug("Device interruption began");
            break;
        case ma_device_notification_type_interruption_ended:
            amLogDebug("Device interruption ended");
            driver->RestartAfterInterruption();
            break;
        case ma_device_notification_type_unlocked:
            amLogDebug("Device unlocked");
            break;
        }
    }

    /// The native format with the most channels. Its fields are 0 when the device accepts anything, or did not say.
    static auto GetWidestNativeFormat(const ma_device_info& info)
    {
        auto widest = info.nativeDataFormats[0];
        for (ma_uint32 i = 1; i < info.nativeDataFormatCount; ++i)
            if (info.nativeDataFormats[i].channels > widest.channels)
                widest = info.nativeDataFormats[i];

        return widest;
    }

    static ma_allocation_callbacks gAllocationCallbacks = { nullptr, ma_malloc, ma_realloc, ma_free };

    MiniAudioDriver::MiniAudioDriver()
        : Driver("miniaudio")
        , _initialized(false)
        , _canRestart(false)
        , _mixer(nullptr)
        , _device()
        , _logCallback()
        , _log()
        , _context()
    {}

    MiniAudioDriver::~MiniAudioDriver()
    {
        if (_initialized)
            Close();
    }

    bool MiniAudioDriver::Open(const DeviceDescription& device)
    {
        if (!_initialized)
        {
            _logCallback = ma_log_callback_init(miniaudio_log, nullptr);
            if (ma_log_init(nullptr, &_log) != MA_SUCCESS)
            {
                amLogCritical("Failed to initialize miniaudio log.");
                return false;
            }

            ma_log_register_callback(&_log, _logCallback);

            ma_context_config config = ma_context_config_init();
            config.pLog = &_log;
            config.pUserData = this;
            config.threadPriority = ma_thread_priority_realtime;

            // Without the null backend of miniaudio: when there is no audio system, the engine moves on to its own null driver.
            std::array<ma_backend, ma_backend_custom> backends;
            for (std::size_t i = 0; i < backends.size(); ++i)
                backends[i] = static_cast<ma_backend>(i);

            if (ma_context_init(backends.data(), static_cast<ma_uint32>(backends.size()), &config, &_context) != MA_SUCCESS)
            {
                amLogCritical("Failed to initialize miniaudio context");
                ma_log_uninit(&_log);
                return false;
            }

            // Default: the largest named layout the device's native format holds.
            auto channels = static_cast<AmUInt16>(device.mRequestedOutputChannels);
            if (channels == 0)
            {
                ma_uint32 native = 0;
                ma_device_info info;
                if (ma_context_get_device_info(&_context, ma_device_type_playback, nullptr, &info) == MA_SUCCESS)
                    native = GetWidestNativeFormat(info).channels;

                channels = ChannelLayout::LargestFitting(static_cast<AmUInt16>(native)).GetChannelCount();
            }

            const ChannelLayout& layout = ChannelLayout::LargestFitting(channels);
            const auto channelsCount = static_cast<AmInt16>(layout.GetChannelCount());

            ma_device_config deviceConfig = ma_device_config_init(ma_device_type_playback);
            deviceConfig.noClip = true;
            deviceConfig.noPreSilencedOutputBuffer = false;
            deviceConfig.periodSizeInFrames = device.mOutputBufferSize / channelsCount;
            // The mixer renders this format, and miniaudio converts it when the device needs another one. Default is unknown
            // to miniaudio, which then takes the native format of the device.
            deviceConfig.playback.format = ma_format_from_amplitude(device.mRequestedOutputFormat);
            deviceConfig.playback.channels = channelsCount;
            deviceConfig.playback.pChannelMap =
                static_cast<ma_channel*>(ampoolmalloc(eMemoryPoolKind_Engine, channelsCount * sizeof(ma_channel)));
            deviceConfig.playback.channelMixMode = ma_channel_mix_mode_rectangular;
            deviceConfig.sampleRate = device.mRequestedOutputSampleRate;
            deviceConfig.dataCallback = miniaudio_mixer;
            deviceConfig.notificationCallback = miniaudio_device_notification;
            deviceConfig.pUserData = static_cast<void*>(this);
            deviceConfig.resampling.algorithm = ma_resample_algorithm_linear;

            // The mixer renders WAV / SMPTE order; tell the device explicitly which speaker each channel feeds.
            for (AmUInt16 c = 0; c < layout.GetChannelCount(); ++c)
                deviceConfig.playback.pChannelMap[c] =
                    layout.GetChannelCount() == 1 ? MA_CHANNEL_MONO : ToMiniaudioChannel(layout.GetSpeaker(c));

            _initialized = ma_device_init(&_context, &deviceConfig, &_device) == MA_SUCCESS;
            if (!_initialized)
            {
                amLogCritical("The miniaudio driver was not initialized successfully.");

                ampoolfree(eMemoryPoolKind_Engine, deviceConfig.playback.pChannelMap);
                ma_context_uninit(&_context);
                ma_log_uninit(&_log);
                return false;
            }

            DeviceDescription description = device;
            description.mRequestedOutputChannels = static_cast<PlaybackOutputChannels>(channelsCount);
            description.mRequestedOutputFormat = static_cast<PlaybackOutputFormat>(_device.playback.format);
            description.mDeviceID = 0; // TODO: Compute a proper device ID
            description.mDeviceName = AmString(_device.playback.name);
            description.mDeviceOutputSampleRate = _device.playback.internalSampleRate;
            description.mDeviceOutputChannels = static_cast<PlaybackOutputChannels>(_device.playback.internalChannels);
            description.mDeviceOutputFormat = static_cast<PlaybackOutputFormat>(_device.playback.internalFormat);
            description.mDeviceState = eDeviceState_Opened;

            {
                const std::lock_guard lock(m_deviceDescriptionMutex);
                m_deviceDescription = description;
            }

            _mixer = amEngine->GetMixer();

            CallDeviceNotificationCallback(eDeviceNotification_Opened, description, this);

            _mixer->UpdateDevice(
                description.mDeviceID, description.mDeviceName, description.mDeviceOutputSampleRate,
                static_cast<PlaybackOutputChannels>(channelsCount), description.mDeviceOutputFormat);

            ampoolfree(eMemoryPoolKind_Engine, deviceConfig.playback.pChannelMap);
        }

        // Set before the device starts: from then on, its notifications update the state from another thread.
        {
            const std::lock_guard lock(m_deviceDescriptionMutex);
            m_deviceDescription.mDeviceState = eDeviceState_Started;
        }

        if (ma_device_is_started(&_device) == MA_FALSE && ma_device_start(&_device) != MA_SUCCESS)
        {
            amLogCritical("Unable to open the audio device.");

            // The engine moves on to another driver and never closes this one.
            Close();
            return false;
        }

        const std::lock_guard lock(_restartMutex);
        _canRestart = true;

        return true;
    }

    void MiniAudioDriver::RestartAfterInterruption()
    {
        const std::lock_guard lock(_restartMutex);
        if (!_canRestart)
            return;

        if (const ma_result result = ma_device_resume_after_interruption(&_device); result != MA_SUCCESS)
            amLogError("Unable to restart the audio device after an interruption: %s.", ma_result_description(result));
    }

    bool MiniAudioDriver::Close()
    {
        if (!_initialized)
        {
            amLogCritical("Cannot close an uninitialized audio device.");
            return false;
        }

        {
            const std::lock_guard lock(_restartMutex);
            _canRestart = false;
        }

        // The device is released even so: it must not call the mixer once the engine destroys it.
        if (ma_device_is_started(&_device) == MA_TRUE && ma_device_stop(&_device) != MA_SUCCESS)
            amLogError("Unable to stop the audio device before closing it.");

        ma_device_uninit(&_device);

        // After the thread of the device is gone: it may still have been notifying the stop.
        _mixer = nullptr;

        {
            const std::lock_guard lock(m_deviceDescriptionMutex);
            m_deviceDescription.mDeviceState = eDeviceState_Closed;
        }

        // The context can still log while it closes.
        ma_context_uninit(&_context);

        ma_log_unregister_callback(&_log, _logCallback);
        ma_log_uninit(&_log);

        _initialized = false;

        return true;
    }

    bool MiniAudioDriver::EnumerateDevices(std::vector<DeviceDescription>& devices)
    {
        ma_device_info* pPlaybackInfos = nullptr;
        ma_uint32 playbackCount = 0;

        if (!_initialized || ma_context_get_devices(&_context, &pPlaybackInfos, &playbackCount, nullptr, nullptr) != MA_SUCCESS)
        {
            amLogError("Unable to enumerate the audio devices.");
            return false;
        }

        devices.clear();
        devices.reserve(playbackCount);

        for (ma_uint32 i = 0; i < playbackCount; ++i)
        {
            // The list only identifies the devices: their formats have to be asked for one by one.
            ma_device_info info;
            if (ma_context_get_device_info(&_context, ma_device_type_playback, &pPlaybackInfos[i].id, &info) != MA_SUCCESS)
            {
                amLogWarning("Unable to get the details of the audio device '%s'.", pPlaybackInfos[i].name);
                info = pPlaybackInfos[i];
            }

            const auto format = GetWidestNativeFormat(info);

            DeviceDescription& device = devices.emplace_back();
            device.mDeviceID = i;
            device.mDeviceName = AmString(pPlaybackInfos[i].name);
            device.mDeviceOutputSampleRate = format.sampleRate;
            device.mDeviceOutputChannels = static_cast<PlaybackOutputChannels>(format.channels);
            device.mDeviceOutputFormat = static_cast<PlaybackOutputFormat>(format.format);
            device.mDeviceState = eDeviceState_Closed;
        }

        return true;
    }
} // namespace SparkyStudios::Audio::Amplitude
