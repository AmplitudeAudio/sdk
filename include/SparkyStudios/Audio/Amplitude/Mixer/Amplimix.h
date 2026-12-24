// Copyright (c) 2024-present Sparky Studios. All rights reserved.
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

#ifndef _AM_MIXER_AMPLIMIX_H
#define _AM_MIXER_AMPLIMIX_H

#include <span>

#include <SparkyStudios/Audio/Amplitude/Core/AudioBuffer.h>
#include <SparkyStudios/Audio/Amplitude/Core/Common.h>
#include <SparkyStudios/Audio/Amplitude/Core/Device.h>
#include <SparkyStudios/Audio/Amplitude/Core/Entity.h>
#include <SparkyStudios/Audio/Amplitude/Core/Listener.h>
#include <SparkyStudios/Audio/Amplitude/Core/Playback/Bus.h>
#include <SparkyStudios/Audio/Amplitude/Core/Playback/Channel.h>
#include <SparkyStudios/Audio/Amplitude/Core/Playback/ChannelInstance.h>
#include <SparkyStudios/Audio/Amplitude/Core/Room.h>
#include <SparkyStudios/Audio/Amplitude/Core/Tag.h>
#include <SparkyStudios/Audio/Amplitude/Sound/Attenuation.h>

namespace SparkyStudios::Audio::Amplitude
{
    class Amplimix;
    class EffectInstance;
    class Event;
    class Sound;

    /**
     * @brief Called just after the mixer processes audio data.
     *
     * @param[in] mixer The Amplimix instance.
     * @param[in] buffer The audio buffer that has been mixed.
     * @param[in] frames The number of audio frames that have been mixed.
     *
     * @ingroup mixer
     */
    AM_CALLBACK(void, AfterMixCallback)(const Amplimix* mixer, const AudioBuffer* buffer, AmUInt32 frames);

    /**
     * @brief A single layer in the mixer.
     *
     * A mixer layer is a container for audio data and associated properties. Each layer is linked
     * to a single @c SoundInstance and manages its life cycle inside @c Amplimix.
     *
     * @see Amplimix
     *
     * @ingroup mixer
     */
    class AM_API_PUBLIC AmplimixLayer
    {
    public:
        /**
         * @brief Default destructor.
         */
        virtual ~AmplimixLayer() = default;

        /**
         * @brief Gets the unique identifier of the layer.
         *
         * @return The unique identifier of the layer.
         */
        virtual AmUInt32 GetId() const = 0;

        /**
         * @brief Gets the start position of the audio data in the layer.
         *
         * This position is in samples, not bytes. It represents the offset from the start of the
         * linked sound data, where the mixer should start playing audio.
         *
         * @return The start position of the audio data in the layer.
         */
        virtual AmUInt64 GetStartPosition() const = 0;

        /**
         * @brief Gets the end position of the audio data in the layer.
         *
         * This position is in samples, not bytes. It represents the offset from the start of the
         * linked sound data, where the mixer should stop playing audio.
         *
         * @return The end position of the audio data in the layer.
         */
        virtual AmUInt64 GetEndPosition() const = 0;

        /**
         * @brief Gets the current position of the audio data in the layer.
         *
         * This position is in samples, not bytes. It represents the current offset from the start of the
         * linked sound data, where the mixer is currently playing audio.
         *
         * @return The current playback position of the audio data in the layer.
         */
        virtual AmUInt64 GetCurrentPosition() const = 0;

        /**
         * @brief Gets the final gain of the audio data in the layer.
         *
         * @return The final gain of the audio data in the layer.
         */
        virtual AmReal32 GetGain() const = 0;

        /**
         * @brief Gets the pitch of the audio data in the layer.
         *
         * This value is affected by the Doppler effect. A value of 1.0 will play the audio data at its original pitch,
         * while any value greater than 1.0 will increase the pitch, and any value less than 1.0 will decrease the pitch.
         *
         * @return The pitch of the audio data in the layer.
         */
        virtual AmReal32 GetPitch() const = 0;

        /**
         * @brief Gets the obstruction amount of the audio data in the layer.
         *
         * This value is useful only when the layer is associated with a sound instance that has spatialization enabled. You
         * can update this value using the @c SetObstruction method from the @c Entity this layer is associated with.
         *
         * On a multi-position channel, instances can have an obstruction of their own. While a separate-mode instance
         * is processed, this is its obstruction. For a blended channel, it is the average of the instances' obstructions,
         * weighted by what each contributes to what the listener hears. Instances without one count with the entity's.
         *
         * @return The obstruction amount of the audio data in the layer.
         *
         * @see Entity::SetObstruction, Entity::GetObstruction, ChannelInstance::SetObstruction
         */
        virtual AmReal32 GetObstruction() const = 0;

        /**
         * @brief Gets the occlusion amount of the audio data in the layer.
         *
         * This value is useful only when the layer is associated with a sound instance that has spatialization enabled. You
         * can update this value using the @c SetOcclusion method from the @c Entity this layer is associated with.
         *
         * On a multi-position channel, instances can have an occlusion of their own, which is applied the same way as
         * the obstruction: the instance's while a separate-mode instance is processed, the weighted average of the
         * instances' for a blended channel.
         *
         * @return The occlusion amount of the audio data in the layer.
         *
         * @see Entity::SetOcclusion, Entity::GetOcclusion, ChannelInstance::SetOcclusion
         */
        virtual AmReal32 GetOcclusion() const = 0;

        /**
         * @brief Gets the play speed of the audio data in the layer.
         *
         * This value affects the final @ref GetPitch pitch.
         *
         * @return The play speed of the audio data in the layer.
         */
        virtual AmReal32 GetPlaySpeed() const = 0;

        /**
         * @brief Gets the location of the audio data in the layer.
         *
         * The location is expressed as a 3D vector in the global space. For sound instances linked
         * to an @c Entity, the location of that entity is returned instead.
         *
         * @return The location of the audio data in the layer.
         *
         * @see Entity::SetLocation, Entity::GetLocation
         */
        virtual AmVector3 GetLocation() const = 0;

        /**
         * @brief Gets the orientation of the audio data in the layer.
         *
         * For a separate-mode instance that has an explicit orientation, this is the instance's orientation.
         * Otherwise it is the orientation of the @c Entity this layer is associated with, or a zero orientation
         * when the layer has no entity.
         *
         * @return The orientation of the audio data in the layer.
         *
         * @see ChannelInstance::SetOrientation, Entity::SetOrientation
         */
        [[nodiscard]] virtual const Orientation& GetOrientation() const = 0;

        /**
         * @brief Gets the entity associated with the audio data in the layer.
         *
         * Like the listener and the rooms of the layer, this is a copy the game thread publishes once per frame. Nodes
         * can read it on the audio thread, until they return: they must not modify it, nor keep it.
         *
         * @return The entity associated with the audio data in the layer. If the layer is not associated with
         * an @c Entity, an invalid entity is returned.
         *
         * @see Entity
         */
        virtual Entity GetEntity() const = 0;

        /**
         * @brief Gets the listener currently rendering the audio data in the layer.
         *
         * @return The listener currently rendering the audio data in the layer. If the layer is not associated with
         * a @c Listener, an invalid listener is returned.
         *
         * @see Listener
         */
        virtual Listener GetListener() const = 0;

        /**
         * @brief Gets the room in which the audio data in the layer is currently located.
         *
         * @return The room in which the audio data in the layer is currently located. If the layer is not located
         * in a @c Room, an invalid room is returned.
         *
         * @see Room
         */
        virtual Room GetRoom() const = 0;

        /**
         * @brief Gets how much of the audio data in the layer is heard in the room it is located in.
         *
         * @return The gain of the room returned by @c GetRoom(), in the range [0, 1]. Zero when the layer is not located in a
         * @c Room.
         */
        virtual AmReal32 GetRoomGain() const = 0;

        /**
         * @brief Gets the channel managing the audio data in the layer.
         *
         * Multiple layers can be linked to the same @c Channel.
         *
         * @warning The channel belongs to the game thread, and changes while the layer is rendered. Nodes must not read
         * it: use the getters of the layer instead.
         *
         * @return The channel managing the audio data in the layer.
         *
         * @see Channel
         */
        virtual Channel GetChannel() const = 0;

        /**
         * @brief Gets the bus on which the audio data in the layer is playing.
         *
         * @return The bus on which the audio data in the layer is playing.
         *
         * @see Bus
         */
        virtual Bus GetBus() const = 0;

        /**
         * @brief Gets the sound format of the audio data in the layer.
         *
         * The sound format specifies the number of channels, sample rate, and other audio properties. It is
         * filled by the @c Codec that handled the decoding of the audio data.
         *
         * @return The sound format of the audio data in the layer.
         *
         * @see SoundFormat, Codec
         */
        virtual SoundFormat GetSoundFormat() const = 0;

        /**
         * @brief Gets the spatialization mode of the audio data in the layer.
         *
         * The spatialization mode determines how the audio data in the layer is processed to produce a stereoscopic
         * sound. This value must be set in the asset file of the sound object.
         *
         * @return The spatialization mode of the audio data in the layer.
         *
         * @see eSpatialization
         */
        virtual eSpatialization GetSpatialization() const = 0;

        /**
         * @brief Checks if the audio data in the layer is looping.
         *
         * @return @c true if the audio data in the layer is looping, @c false otherwise.
         */
        virtual bool IsLoopEnabled() const = 0;

        /**
         * @brief Checks if the audio data in the layer is streaming from the file system.
         *
         * @return @c true if the audio data in the layer is streaming from the file system, @c false otherwise.
         */
        virtual bool IsStreamEnabled() const = 0;

        /**
         * @brief Gets the sound associated with the audio data in the layer.
         *
         * @return The sound associated with the audio data in the layer.
         *
         * @see Sound
         */
        virtual const Sound* GetSound() const = 0;

        /**
         * @brief Gets the effect associated with the audio data in the layer.
         *
         * @return The effect associated with the audio data in the layer.
         *
         * @see EffectInstance, Effect
         */
        virtual const std::shared_ptr<EffectInstance> GetEffect() const = 0;

        /**
         * @brief Gets the attenuation associated with the audio data in the layer.
         *
         * @return The attenuation associated with the audio data in the layer.
         *
         * @see Attenuation
         */
        virtual const Attenuation* GetAttenuation() const = 0;

        /**
         * @brief Gets the sample rate of the audio data the layer gives to the pipeline.
         *
         * The sound is resampled before it enters the pipeline: this is the output sample rate, whatever the sample
         * rate stored in the sound format, the pitch or the playback speed.
         *
         * @return The sample rate of the audio data processed by the pipeline.
         */
        virtual AmUInt32 GetSampleRate() const = 0;

        /**
         * @brief Checks if this layer is processing a multi-position channel.
         *
         * @return @c true if the channel has multiple position instances, @c false otherwise.
         */
        [[nodiscard]] virtual bool IsMultiPosition() const = 0;

        /**
         * @brief Gets the instancing mode for multi-position channels.
         *
         * @return The instancing mode.
         *
         * @see eChannelInstanceMode
         */
        [[nodiscard]] virtual eChannelInstanceMode GetInstancingMode() const = 0;

        /**
         * @brief Gets the number of active position instances.
         *
         * @return The number of instances. Returns 0 if instancing is not enabled.
         */
        [[nodiscard]] virtual AmSize GetInstanceCount() const = 0;

        /**
         * @brief Gets the location of a specific instance.
         *
         * @param[in] index The instance index.
         *
         * @return The world-space location of the instance.
         */
        [[nodiscard]] virtual AmVector3 GetInstanceLocation(AmSize index) const = 0;

        /**
         * @brief Tells whether a specific instance has an explicit orientation.
         *
         * Instances without one follow the orientation of the layer's entity, which orientation-based
         * processing must not apply to instances placed at arbitrary world positions.
         *
         * @param[in] index The instance index.
         *
         * @return @c true if the instance has an explicit orientation, @c false otherwise.
         */
        [[nodiscard]] virtual bool HasInstanceOrientation(AmSize index) const
        {
            AM_UNUSED(index);

            return false;
        }

        /**
         * @brief Gets the orientation of a specific instance.
         *
         * @param[in] index The instance index.
         *
         * @return The explicit orientation of the instance if it has one, otherwise the entity's orientation,
         * or a zero orientation when the layer has no entity.
         */
        [[nodiscard]] virtual const Orientation& GetInstanceOrientation(AmSize index) const
        {
            AM_UNUSED(index);

            return GetOrientation();
        }

        /**
         * @brief Gets the room associated with a specific instance.
         *
         * @param[in] index The instance index.
         *
         * @return The room associated with the instance.
         */
        [[nodiscard]] virtual Room GetInstanceRoom(AmSize index) const = 0;

        /**
         * @brief Gets the weight of a specific instance (for Blended mode).
         *
         * @param[in] index The instance index.
         *
         * @return The weight value for the instance.
         */
        [[nodiscard]] virtual AmReal32 GetInstanceWeight(AmSize index) const = 0;

        /**
         * @brief Gets the computed attenuation gain for a specific instance.
         *
         * This value is pre-computed during the frame update based on the instance's
         * position relative to the listener.
         *
         * @param[in] index The instance index.
         *
         * @return The computed gain value for the instance.
         */
        [[nodiscard]] virtual AmReal32 GetInstanceGain(AmSize index) const = 0;

        /**
         * @brief Gets the attenuation gain of a specific instance, from its position relative to the listener.
         *
         * Computed once per block for the layer, so the nodes weighting or mixing the instances agree on it without
         * evaluating the attenuation again. Is 1 when the layer has no attenuation or no listener.
         *
         * @param[in] index The instance index.
         *
         * @return The attenuation gain of the instance.
         */
        [[nodiscard]] virtual AmReal32 GetInstanceAttenuationGain(AmSize index) const = 0;

        /**
         * @brief Tells whether the layer is currently rendering one of several separate-mode instances
         * through a pipeline shared by those instances.
         *
         * Stateful nodes should not carry per-block state (such as gain ramps) from one instance to the
         * next in that case.
         *
         * @return @c true while a shared pipeline processes a separate-mode instance, @c false otherwise.
         */
        [[nodiscard]] virtual bool IsSharingPipelineAcrossInstances() const
        {
            return false;
        }

        /**
         * @brief Gets the effective tags of the sound playing in the layer.
         *
         * These are the tags of the sound, plus those of the collection or switch container it plays from, sorted
         * ascending. The span is valid while the layer plays.
         *
         * @return The effective tags, or an empty span when the layer has no sound.
         *
         * @see CreateTagId
         */
        [[nodiscard]] virtual std::span<const AmTagID> GetTags() const
        {
            return {};
        }

        /**
         * @brief Checks whether the sound playing in the layer carries a tag.
         *
         * @param[in] tag The tag ID, as returned by @c CreateTagId.
         *
         * @return @c true if the effective tags of the layer include @p tag, @c false otherwise or when the layer has no sound.
         */
        [[nodiscard]] virtual bool HasTag(AmTagID tag) const
        {
            AM_UNUSED(tag);
            return false;
        }
    };

    /**
     * @brief Amplitude Audio Mixer.
     *
     * This class handles the processing of audio data by mixing multiple audio sources.
     * The @c Driver next handles the resulting audio stream for playback or recording.
     *
     * @see Driver
     *
     * @ingroup mixer
     */
    class AM_API_PUBLIC Amplimix
    {
    public:
        /**
         * @brief Default Destructor.
         */
        virtual ~Amplimix() = default;

        /**
         * @brief Saves the information about the rendering audio device. It can be called from the thread of the device.
         *
         * @param[in] deviceID The ID of the audio device.
         * @param[in] deviceName The name of the audio device.
         * @param[in] deviceOutputSampleRate The sample rate of the audio device's output.
         * @param[in] deviceOutputChannels The number of audio channels for the audio device's output.
         * @param[in] deviceOutputFormat The format of the audio device's output.
         */
        virtual void UpdateDevice(
            AmObjectID deviceID,
            AmString deviceName,
            AmUInt32 deviceOutputSampleRate,
            PlaybackOutputChannels deviceOutputChannels,
            PlaybackOutputFormat deviceOutputFormat) = 0;

        /**
         * @brief Checks if the mixer is initialized.
         *
         * @return @c true if the mixer is initialized, @c false otherwise.
         */
        [[nodiscard]] virtual bool IsInitialized() const = 0;

        /**
         * @brief Sets the callback function to be called after the audio data is mixed.
         *
         * @param[in] callback The callback function.
         */
        virtual void SetAfterMixCallback(AfterMixCallback callback) = 0;

        /**
         * @brief Processes the audio data by mixing multiple audio sources for the specified number of frames.
         *
         * The mix is always rendered in 32-bit floats, one buffer per channel. Drivers should prefer @ref MixInterleaved
         * `MixInterleaved()`, which gives it in the requested output format.
         *
         * @param[out] outBuffer The buffer to store the mixed audio data.
         * @param[in] frameCount The number of frames to mix.
         *
         * @return The number of processed frames.
         */
        virtual AmUInt64 Mix(AudioBuffer** outBuffer, AmUInt64 frameCount) = 0;

        /**
         * @brief Gets the description of the rendering audio device.
         *
         * The device can change at any time, from a thread of its own: this is a copy.
         *
         * @warning Do not call this on the audio thread, since it locks and copies: keep what the mix needs when the device opens.
         *
         * @return The description of the rendering audio device.
         */
        [[nodiscard]] virtual DeviceDescription GetDeviceDescription() const = 0;

        /**
         * @brief Mixes the specified number of frames, and writes them in the format a driver asked for.
         *
         * The samples are interleaved, in the @c mRequestedOutputFormat and @c mRequestedOutputChannels of
         * @ref GetDeviceDescription `GetDeviceDescription()`. The driver only has to convert them if the physical device
         * expects something else. The 24-bit samples are packed in 3 bytes.
         *
         * @param[out] output The buffer to fill, with room for @p frameCount frames. It is filled with silence when
         * nothing is playing.
         * @param[in] frameCount The number of frames to mix.
         *
         * @return The number of processed frames, @c 0 when nothing is playing.
         */
        virtual AmUInt64 MixInterleaved(AmVoidPtr output, AmUInt64 frameCount) = 0;
    };
} // namespace SparkyStudios::Audio::Amplitude

#endif // _AM_MIXER_AMPLIMIX_H
