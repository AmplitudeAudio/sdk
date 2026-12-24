# Changelog

All notable changes to the Amplitude Audio SDK are recorded here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/). The build reports its own `AM_VERSION_*` values.

## [Unreleased]

### Changed

- **HRTF sounds are rendered once (re-level existing mixes).** The default and surround pipelines played them on the
  speaker panning path and on the ambisonic path at the same time. `SpeakerPanning` now skips HRTF sounds when the
  pipeline has an `AmbisonicPanning` node, and in both pipelines that node takes the obstructed sound with its
  environment effects. Projects with their own copy of these pipelines should connect `AmbisonicPanning` the same way.
- **The master gain is applied once (re-level existing mixes).** It was applied by the buses and again by the mixer, so
  `SetMasterGain(0.5)` played at 0.25. A mix that uses a master gain other than 0 or 1 is louder than before, or quieter
  when that gain is above 1. `Bus::GetFinalGain()` no longer includes it.
- When several buses duck the same bus, the lowest target gain applies. The last bus in the list used to replace the
  others. If some of them raise the gain instead, the highest of those gains also applies.
- The final mix stays within full scale: above it, all channels share a gain that drops at once, then recovers smoothly
  with a 100 ms time constant. A mix that never goes above full scale is not modified. The after-mix callback still sees
  the unlimited mix.
- **`AmplimixLayer::GetRoomGain()` (new pure virtual; source-breaking for implementers).** The entity, listener and room of
  an `AmplimixLayer` are now copies made once per frame for the audio thread. A node must read them, and the room gain,
  from its layer: `GetChannel()` belongs to the game thread.
- `EffectInstance::ApplyParameters()` (new virtual) hands the parameters an RTPC changed over to the filter. A node that
  runs the filter of an effect instance itself calls it before processing.
- Unloading a sound bank no longer waits for the sounds it stops: they fade out on their own.
- An environment loses its effect when the bank of that effect is unloaded. An RTPC stays until nothing uses it anymore.
- `AmplimixLayer::GetSampleRate()` returns the output sample rate, which is the rate of the audio nodes process.
- The default memory manager commits about 7 MiB up front instead of about 449 MiB, and uses the system allocator past
  it.
- The vendored `lebedev-quadrature` library is replaced with the SDK's own sphere quadrature rules.

- **New plugin entry point (an ABI break for every plugin).** A plugin now defines one `PluginDescriptor` (name,
  version, metadata, `Register` and `Unregister`) and exposes it with `AM_DEFINE_PLUGIN`. The engine reads it from the
  single `AmGetPluginDescriptor` export instead of probing `RegisterPlugin`, `UnregisterPlugin`, `PluginName`,
  `PluginVersion` and the other exports by name, which are no longer read. The descriptor records the
  `AM_PLUGIN_ABI_VERSION` it was built with; a plugin built with another version is refused before the engine calls
  into it. `Register` and `Unregister` receive a `PluginHost` (engine, memory manager, frame callbacks).
  - Frame hooks are registered through `PluginHost::RegisterFrameCallback` (`ePluginFrameStage_BeforeUpdate`,
    `ePluginFrameStage_AfterUpdate`) instead of the `PluginBeforeUpdate` / `PluginUpdate` exports, and are removed
    with their plugin.
  - Plugin names must be unique; a second plugin with the same name is refused.
  - `PluginDescriptor::GetInterface` (optional) lets a plugin expose named interfaces; the game gets them with
    `Engine::GetPluginInterface(plugin, name, version, size)`, the same for static and dynamic plugins.
  - `AM_PLUGINS_UNSUPPORTED` is now `AM_DYNAMIC_PLUGINS_UNSUPPORTED`: on iOS and Android only the shared-library
    loader is disabled.

- **Centred sounds are 3 dB louder (re-level existing mixes).** Panning is constant power everywhere: a centred mono
  sound now reaches each side at -3.01 dB instead of -6.02 dB, and a stereo asset played without spatialization plays
  at unity on its own channels instead of being folded to mono and centred. Sounds keep their channels until the
  pipeline maps them: 3D multichannel sounds place each channel as an emitter around the sound's direction, its width
  set by the new `spread` property (sound definitions) and `spread_curve` (attenuations).

- **`Node::GetChannelPolicy` (new virtual; an ABI break for out-of-tree node plugins).** A node declares whether it
  takes a mono fold-down (`Mono`, the default, which matches the mono input nodes were written for), every channel
  (`PerChannel`) or handles layouts itself (`Custom`). Source stays compatible; binaries must be recompiled.
  `PipelineInstance::Configure` now returns `bool`: a pipeline whose mixer providers disagree on the channel count, or
  whose last node does not produce the output layout, is refused and the sound does not play.
  Plugin API:
  - `NodeInstance::SetPipelineOutputLayout` / `GetPipelineOutputLayout`: `Custom` nodes read the output layout here.
    A new protected member shifts the `NodeInstance` layout.
  - `ProcessorNodeInstance::EnableFoldDown` / `DisableFoldDown`.
  - `OutputNodeInstance::GetProvider`.
  - New pure virtuals `Sound::GetSpread()` and `Attenuation::GetSpreadFactor()` (source-breaking for implementers).

- Assets with 3, 5, 7 or more than 8 channels no longer play (they were averaged to mono before); the engine logs the
  reason. Supported: mono, stereo, quad, 5.1, 7.1.

- With no `spread` set, a 3D multichannel sound now plays at its asset's native width (stereo +-30 degrees) instead of
  as a mono point; uncorrelated stereo content is up to +3 dB louder than before. Set `spread` to 0 to keep the old
  point-source behaviour.

- `StereoPanning` and `StereoMixer` are now `SpeakerPanning` and `Mixer`. The old names stay registered as aliases,
  so existing pipeline assets load unchanged.

- The miniaudio driver opens the device with an explicit WAV/SMPTE channel map.

- **`ResamplerInstance::SetRatioRamp` (new virtual; an ABI break for out-of-tree resampler plugins).**
  `AM_API_PUBLIC` resampler implementations can now vary the conversion ratio across the output frames of a
  block instead of stepping it at the boundary. The header change is source-compatible — a plugin that does not
  override it inherits the base class's mean-ratio implementation, which advances the stream correctly but
  leaves the read position a staircase, audible as a click at every block boundary while a pitch glides — but
  adding a virtual shifts the vtable layout, so a binary built against an earlier SDK must be recompiled.

- A seek crossfades over 8 ms instead of 5 ms. A seek restarts the resampler from an empty history, and the longer
  fade keeps the band-limited onset of the new position below the click floor.

- Binaural decoding filters are built once at engine init and shared by every voice. Each decoder sums its ambisonic
  channels in the frequency domain (16 forward and 2 inverse FFTs per block at order 3, from 32 and 32), and FFT plans
  are shared per size. Starting a voice with the default pipeline dropped from 10745 to 910 profile samples over the
  `core_engine` tests in a debug build (`AmbisonicBinauralizer::Configure`: 9871 to 143), an estimated 1.3 ms per voice from
  about 15 ms; binaural decoding fell from 8.1% to 3.8% of the mix time.

- `AmbisonicSpeakerDecoder` decodes with AllRAD (ITU-R BS.2127 style): the sound field is decoded onto a dense
  grid of directions and each direction is panned with the speaker pan law, extended to the sphere with imaginary poles, then
  split in two bands by the ambisonic shelf filter with energy-matched max-rE above the crossover. Decoders are built
  once per output layout and order and shared by every voice. On 5.1 at third order, the loudness spread over a full
  orbit falls from 10.7 dB (single band) to 1.8 dB (high band), and a front-left source now reaches Ls about 6.8 dB more
  than Rs (it reached Rs 1.5 dB more). The fidelity scenario A1 measures it through the engine: 1.85 dB spread and -6.5 dB rear leak.

- Second-order binaural (`BinauralMediumQuality`) decodes on a 20-point dodecahedron instead of a 12-speaker
  horizontal ring, so it keeps elevation.

- Streamed sounds are decoded on a dedicated streaming thread instead of the audio thread. Each reader (a voice, or a
  multi-position instance) gets a decoded ring kept `buffer_ms` ahead (500 ms by default); the audio callback only copies
  from it. A streamed sound starts, and a seek takes effect, once `prefill_ms` (60 ms) is decoded, usually one or two
  frames later on a warm disk. A slow disk now causes a reported underrun (silence, the stream resumes where it stopped)
  instead of ending the sound.

### Added

- **Output formats.** `output.format` accepts `UInt8`, `Int16`, `Int24` and `Int32` besides `Float32`, and `Default` takes
  the native format of the device. The engine still mixes in 32-bit floats, and converts the final mix before giving it to
  the driver, with dither for the 8 and 16-bit formats. Other values than `Float32` wrote past the device buffer before.
- `Amplimix::MixInterleaved()` fills a driver's buffer with the mix in the requested format. It is a new virtual at the end
  of the interface; `Mix()` still gives the 32-bit float mix, one buffer per channel.

- **Statically linked plugins, on every platform.** Build a plugin with `AM_BUILDSYSTEM_STATIC_PLUGIN` and the same
  `AM_DEFINE_PLUGIN` registers it at static initialization; the game writes `AM_STATIC_LINK_PLUGIN(Name)` once and
  calls `Engine::RegisterStaticPlugins()` before `Initialize()`. This is the only way to use plugins on iOS and Android.
  `Engine::RegisterPlugin(const PluginDescriptor*)` registers a descriptor directly, and `Engine::IsPluginRegistered`
  checks for one by name.

- `amplitude_tests_shared`: a desktop runner for the tests that load plugins from shared libraries (`*__shared.cpp`),
  which no runner built before.

- **Sound tags (new virtuals; an ABI break for binaries that call `Sound`, `Collection` or `SwitchContainer`).**
  Sound, collection and switch container definitions take a `tags` list of strings; an empty tag string fails the load
  of the asset that carries it. `CreateTagId` hashes a tag name to an `AmTagID` (the engine refuses to load assets whose
  tags collide). `SoundObject::GetTags()` and `HasTag()` report the object's own tags, sorted. A playing sound carries
  the union of its tags, its collection's and its switch container's: `AmplimixLayer::GetTags()` and `HasTag()` expose
  it to node plugins. Source stays compatible, since all four are non-pure. ABI: the two virtuals added to
  `SoundObject` shift the slots of the virtuals `Sound`, `Collection` and `SwitchContainer` declare after it, so any
  binary calling virtuals on those handles (for example `IsLoop()` through a `SoundHandle`) must be recompiled. The two
  added to `AmplimixLayer` sit at the end of a leaf interface: old callers are unaffected, and only out-of-tree
  `AmplimixLayer` subclasses need a recompile.
- The engine configuration's optional `streaming` table: `buffer_ms`, `prefill_ms` and `synchronous` (decode on the
  rendering thread, for offline rendering).
- Surround output. The engine configuration's new `output.channels` renders Mono, Stereo, Quad, 5.1 or 7.1 (default
  Stereo); `Default` takes the device's native layout. `Engine::GetOutputLayout()` reports the active layout.
- `AmbisonicSpeakerDecoder` decodes the ambisonic branch to the output speakers; `sample_project/pipelines/surround.json`
  uses it. `AmbisonicBinauralDecoder` on a non-stereo output feeds L and R only, and warns once.
- `ChannelLayout` (public): named layouts, speaker azimuths and the ITU-R BS.775 fold-down matrices.
- `ChannelInstance::ResetRoom()`: an instance whose room was set with `SetRoom` follows the Engine again (the room of its
  entity when the game tracks rooms, the room it is in otherwise).

### Fixed

- Optimized GCC builds no longer lose or misplace channels, entities, listeners and rooms: the internal lists relied on
  undefined behavior.
- The audio thread no longer reads entities, listeners, rooms, environments and effects while the game changes them, and
  no longer allocates effect instances.
- A sound that takes the channel of another one, when none is free, no longer inherits its collection, entity or
  scheduled commands. Handles to the previous sound no longer control it, and the previous sound fires its Stop event. The
  `m_source` of an event is null when the channel plays another sound by then.
- `Play` can be called from an event callback when no channel is free, even if it takes the channel of that event.
- A sound shared by two banks loads when the first of them is unloaded before its files are.
- The SDK is built for macOS 12 and iOS 15 or later. When you build it for Apple platforms, pass the oldest version you
  target to xmake, for example `xmake f -p iphoneos --target_minver=15.0`. For macOS, also set the environment variable
  `MACOSX_DEPLOYMENT_TARGET` to that version, for the dependencies built with CMake. Otherwise, the libraries only target
  the version of your macOS or of your iOS SDK. Dependencies you installed before must be built again with
  `xmake require --force`.
- The SDK requires FlatBuffers 26.12.11. Install the same version of `flatc`: its generated code only compiles with the
  matching library. If xmake does not find that version, update its package list with `xmake repo -u`.
- `Driver::GetDeviceDescription` and `Amplimix::GetDeviceDescription` return a copy, because the thread of the audio device
  can change the description at any time. A closed MiniAudio device always reports the `Closed` state.
- `EnumerateDevices` of the MiniAudio driver reports the sample rate, channels and format of each device when the system gives them,
  and lists the devices connected since the last call. It fails when the driver is closed.
- The MiniAudio driver releases the device even when it fails to stop, and everything else when it fails to open. Without any
  audio system, the engine uses its own null driver instead of the one of miniaudio.
- `Amplimix::SetAfterMixCallback` and the device notification callback can be changed while the audio device is running.
- Unloading a sound bank while its collections play no longer freezes the game for up to 2 seconds each, and fires their
  Stop events.
- Unloading a sound bank, or quitting, while sound files are being loaded no longer leaves the loading threads with freed
  sounds. Loading another bank meanwhile is safe too.
- A sound no longer follows a freed RTPC, or reads a freed attenuation, after their bank is unloaded.
- A sound bank that fails to load from memory no longer corrupts the list of banks. Loading a bank again returns its id.
- Effect instances are released with their sound instead of accumulating.
- A `ChannelInstance` whose instance was removed no longer reads freed memory.
- `Thread::AwaitablePoolTask::Await` returns when the task was executed before the call, instead of waiting forever.
- `AmDitherReal32` stays within the requested range.
- `Thread::Terminate` no longer leaks memory on Linux, macOS and iOS.
- `DefaultMemoryAllocator` can be created without buckets; every block then comes from the system allocator.
- A voice that cannot start no longer crashes the engine: its sound instance was destroyed recursively. New voices also
  step over the mixer layers still held by long-lived ones, which refused a start every 4096 voices.
- Stereo output no longer needs a device buffer aligned for AVX.
- `Reflections` no longer writes past its buffers on outputs that are not stereo, and uses the output sample rate.
- `Stop` and `Pause` called right after `Play`, before the sound starts on the next frame, are no longer lost, whether
  they are immediate or scheduled on the audio clock.
- A `Stop`, `Pause` or start scheduled on the audio clock is no longer lost or carried out early when the channel is
  virtual at the time, or becomes virtual and real again before that frame.
- A device that opens but does not start is closed, instead of being reused with the mixer of a previous run.
- The methods of an invalid `Channel`, `ChannelInstance`, `Entity`, `Listener`, `Environment`, `Room` or `Bus` do nothing
  or return default values instead of crashing, so the result of a refused `Play` or of a `FindBus` with an unknown name
  can be used as is. Play events ignore the sounds that were refused.
- Virtual channels no longer take a real channel from a louder sound every frame when there are more sounds than real
  channels.
- Muting a bus silences its child buses.
- One play request on a `PlayAll` collection plays all its sounds, once each, as documented. The channel stopped after the
  first sound. The sequence scheduler also skips the sounds a playback already had, so overlapping playbacks of one
  collection each get all of them, and a sound that cannot start no longer ends the playback.
- A collection or switch container played while no real channel is free, or while the engine is paused, is no longer
  dropped: it can take the channel of a sound with a lower priority, or start when the engine resumes. The same goes for
  one that lost its real channel while paused, when it is resumed.
- A `Stop` or `Pause` scheduled on the audio clock also applies to the sounds a collection or a switch container starts
  before that frame, and a switch change no longer fires its Stop event early.
- A sound that ends while a switch change fades it out no longer stops the sounds of the new state.
- `Pause` right after `Stop` no longer brings the channel back as a paused one.
- A sound with a finite loop count keeps the number of passes it has left when it is paused while virtual.
- `Engine::StopAll()` stops virtual channels, and `Channel::Pause()` pauses them.
- Sounds without spatialization play without a listener.
- An RTPC has its default value as soon as it is loaded.
- The sounds of a removed entity stay where it was, instead of moving to the origin.
- Quad, 5.1 and 7.1 assets play; they were refused when loaded.
- WAV files with other chunks before `fmt `, such as Broadcast WAV files, are recognized.
- An environment without a zone has no effect, instead of crashing the engine.
- HRTF sounds played without an entity are attenuated with distance.
- Pausing and resuming the engine fades the output instead of cutting it.
- The engine can be initialized again after it was deinitialized while paused.
- `Engine::LoadPlugin` no longer lets `dylib` exceptions escape when a library cannot be opened or misses its entry
  point, and no longer leaks the library when loading fails.

- Source and listener directivity pointed to the right (+X) instead of forward (+Y): a directional source was
  loudest towards its right and silent towards its left, and a directional listener favoured sounds on its right. The
  lobe now follows the forward axis of the orientation. Only entities and listeners with a directivity above 0 sound
  different.
- The mixer ramped the playback ratio across each block instead of stepping it once per block. A moving pitch
  — a glide, Doppler, a playback-rate change — no longer leaves a staircase in the resampler's read position,
  which was audible as a click at every block boundary.
- `Convolver` convolves calls that start mid-block correctly, starts its history silent, and no longer overlap-adds
  with aligned SIMD loads at unaligned offsets (a debug assert, and a fault on SSE).
- `AmbisonicRotator` reversed rotations about the listener's right axis (pitch): a pitched listener, or one in a Y-up
  world, heard the ambisonic branch front-to-back swapped. The node converted the listener rotation as if the field were
  AmbiX, but the panning node encodes a mirrored field (Y to the right). The orientation processor's pitch step also had
  wrong T, M and K terms at second and third order, which garbled those channels for every listener, yawed ones included.
- Room reflections arrive from the right walls. They came from the mirrored side (left and right swapped), the front and
  back walls were timed from the listener's height and the floor and ceiling from its depth, and a rotated room placed
  the listener with the room's rotation instead of its inverse and turned the reflections the wrong way about pitch.
- Instanced channels no longer rescan the previous instances for every instance, every audio block: the cursors are
  carried over in one linear pass, and only in separate mode (up to about 230 us per block with 1024 instances).
- A recycled cursor write-back slot no longer hands the previous instance's playback position to the instance that
  takes its place.
- Instance snapshots are handed to the audio thread through a lock-free triple buffer, and carry the channel's
  instancing state: publishing several snapshots within one mix block can no longer free the one being read, and the
  audio thread no longer reads game-owned channel fields.
- Instance ids are no longer reused when a channel's instancing is disabled, enabled again or recycled, so a new
  instance cannot inherit the playback position of a dead one with the same id.
- The `ChannelInstance` setters serialize with the frame thread, which reads and publishes the same fields.
- A new entity, listener, environment or room no longer starts with what the one that used its pooled state before left
  behind (location, room, zone, reflections...). An entity's room also stops following a removed room whose state was
  reused by another one.
- Attenuation gains of the instances of a blended channel are evaluated once per block, instead of once more for each
  of the obstruction and the occlusion blends.
- `MonoPoleFilter` bounds its coefficient on a first call that carries no sample rate too.

### Known issues

- A transport fade with the `Linear` fader still ticks faintly at its start and end, about -85 dBFS against the
  -90 dBFS target (fidelity scenarios P2 `default_fade` and P3 `pause_resume`). It does not depend on the resampler;
  it is the corner of the fade curve itself, and is left to a follow-up on fade shapes.
- On a 5.1 output, a source orbiting across the narrow C-R pair ticks at about -89.9 dBFS at block starts against the
  -90 dBFS target (fidelity scenario S1), from per-block pan gain targets.
- The direct `SpeakerPanning` path ignores elevation (an overhead source pans by azimuth), while the same source on
  the ambisonic branch spreads over every speaker.
