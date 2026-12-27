# Changelog

All notable changes to the Amplitude Audio SDK are recorded here, newest version first.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/). Every change is listed under the
version that ships it. Each version uses the sections it needs among `Added`, `Changed`, `Deprecated`, `Removed`,
`Fixed` and `Security`, followed by `Requirements` and `Known issues`.

## 1.0.0 - 2026-12-24

First release of the Amplitude Audio SDK, a cross-platform and data-driven audio engine for games.

### Added

#### Engine

- Projects are described by asset files: engine configuration, buses, sounds, collections, switches, switch
  containers, events, effects, attenuations, RTPCs, pipelines and sound banks. They are written in JSON, then compiled
  to binary files.
- Sound banks load from a file or from memory. Their sound files load in the background, once the game calls
  `Engine::StartLoadSoundFiles`.
- Asset files are checked before they are used: one that is truncated, corrupted or incomplete is refused, with the
  reason in the log. A sound bank with an asset that does not load is refused as a whole.
- Compiled assets carry the version of their format, `AM_DATA_FORMAT_VERSION`. The engine refuses the ones without a
  version, and the ones out of the range it supports. Every 1.x version of the engine will load the assets of 1.0.0.
- Entities, listeners, rooms and environments represent the game world. The sounds of an entity (`Entity` scope) are
  affected by the room and the environments they are in. The engine finds the room from the shapes of the rooms, or
  the game sets it when `track_rooms` is `true`. The game sets the amount of each environment, or the engine computes
  it from their shapes when `track_environments` is `false`.
- `Channel` controls a playing sound: stop, pause, resume, seek, gain, location, and callbacks when it begins, ends,
  stops, pauses, resumes or loops.
- Starts, stops, pauses, resumes and seeks can be scheduled on the audio clock, to the sample. A virtual channel
  ignores the time of a scheduled resume, and resumes at once. So does a switch container in a state without sounds. A
  virtual channel cannot seek. Neither can a channel in the frame that plays it, one that plays several sounds, or one
  whose instances have their own positions.
- A channel can play from many positions at once (`Channel::AddInstance`). The instances share one playback position,
  or each has its own.
- When there are more sounds than channels, the ones with the lowest priority become virtual: they are tracked without
  being mixed, and are heard again when a channel is free. Between equal priorities, the quietest ones do, from their
  gain and from the gain their attenuation gives for their distance to the listener. The shape of the attenuation zone
  does not count. A sound never takes the channel of one with a higher priority, even a silent one. Collections and
  switch containers are not tracked: they stop when they lose their channel.
- Empty handles are safe to use, such as the result of a refused `Play` or of a `FindBus` with an unknown name: their
  methods do nothing, or return default values. Do not keep the handle of an object you removed, or any handle after
  `Engine::Deinitialize`.

#### Sound design

- Collections play one or all of their sounds, at random (with weights, and without repeating the last ones) or in
  sequence. The sounds play with the bus, effect, attenuation, spatialization and priority of the collection, and with
  the gain and pitch of their entry on top of those of the collection. Their own ones are ignored.
- Switch containers choose what to play from the state of a switch, and can change to the new state while playing:
  each sound then fades in or out with the duration and the fader of its entry. They stop after the last sound of the
  current state. With `UpdateOnChange`, they stay silent in a state they have no sound for, and play again when the
  switch leaves it: they keep their channel meanwhile, so stop the ones you no longer need.
- Events run several actions, in parallel or one after the other: play, pause, resume, stop, seek, mute and unmute
  buses. Events that run one action after the other can also wait. The first value of `parameters` is the position of
  a seek or the time of a wait, in milliseconds.
- RTPCs drive gains, pitches, priorities, spreads and effect parameters from game values, with optional fades.
- Buses form a tree, with gain, mute, fades and auto-ducking.
- Sounds, collections and switch containers can have tags, which node plugins can read.
- Faders: `Constant`, `Linear`, `Ease`, `EaseIn`, `EaseOut`, `EaseInOut`, `Exponential`, `SCurveSmooth` and
  `SCurveSharp`.

#### Mixing and output

- Mono, stereo, quad, 5.1 and 7.1, for the sounds and for the output. The output can also follow the layout of the
  device.
- The engine mixes in 32-bit floats and gives the driver the format it asks for: `UInt8`, `Int16`, `Int24`, `Int32` or
  `Float32`, with dither for the 8 and 16-bit ones.
- A limiter keeps the final mix within full scale, and leaves quieter mixes untouched.
- The way each voice is processed is a graph of nodes, defined in a pipeline asset.
- Resamplers, from the cheapest to the best: `linear`, `cubic`, `sinc` and `sinc_best` (the default).
- Sounds are decoded when their file loads, and stay in memory. Long sounds can be streamed instead: a dedicated
  thread decodes them ahead of the mixer.

#### Spatial audio

- Constant-power panning on every output layout. Sounds with several channels keep their width, set by `spread`. The
  closer the direction of a sound is to straight up or straight down, the more it spreads over all the speakers.
- Binaural rendering for headphones, with ambisonics from first to third order and HRTF datasets.
- Ambisonic decoding to speakers (AllRAD) for surround outputs, with the `AmbisonicSpeakerDecoder` node. The default
  pipeline of the sample project is made for headphones and stereo.
- Attenuation with distance and by zone (box, capsule, cone, sphere), air absorption, obstruction, occlusion,
  directivity of sources and listeners, and near-field effect.
- Doppler effect for entities, listeners and sounds that move, set by `sound_speed` and `doppler_factor`. A movement
  faster than sound is taken as a teleport, and has no Doppler effect. Neither do channels that play from many
  positions.
- Early reflections from the walls of rooms with predefined or custom materials, and reverberation. Its length follows
  the size of the room and the materials of its walls, up to 10 seconds.

#### Effects

- Filters: `BassBoost`, `BiquadResonant`, `CompressorFilter`, `DCRemoval`, `Delay`, `Equalizer`, `Flanger`, `Lofi`,
  `MonoPole`, `PitchShift`, `Robotize` and `WaveShaper`. `PitchShift` delays the sound by 1024 frames, about 21 ms at
  48 kHz.
- Reverbs, used as pipeline nodes: `Freeverb`, `Dattorro` and `RoomReverb`.
- Environments add an effect to the sounds inside them, on top of the original sound. The `Wet` parameter of the
  effect scales the amount of the environment.

#### Files, codecs and devices

- WAV, MP3 and AMS (ADPCM, mono or stereo) codecs.
- File systems for the disk, for packages (`.ampk`, with optional LZ4 compression), for Android assets and for iOS
  bundles.
- Audio devices through miniaudio, and a null driver when there is no device. On iOS, the audio restarts after an
  interruption, such as a call.

#### Plugins

- Plugins add drivers, codecs, filters, faders, resamplers, reverbs and pipeline nodes.
- A plugin is one `PluginDescriptor`, exposed with `AM_DEFINE_PLUGIN`. It is loaded from a shared library on desktop,
  or linked statically on every platform. A plugin built for another plugin ABI is refused.
- A plugin can offer its own interfaces to the game, through `Engine::GetPluginInterface`.

#### Tools

- `amac` compresses mono and stereo WAV files to the AMS format, and decompresses them.
- `amir` builds HRTF datasets from the IRCAM, MIT KEMAR and SADIE II databases, or from SOFA files.
- `ampk` packs a project in one file.

### Requirements

- Windows, Linux, macOS 12 or later, Android, and iOS 15 or later.
- On Windows x64, a processor with AVX2 and FMA. The engine does not check for them.
- Call the engine from one thread only, the one that calls `Engine::AdvanceFrame`.
- Building the SDK requires a C++20 compiler, [xmake](https://xmake.io) 3.0.4 or later, and `flatc` 26.12.11: the code
  it generates only compiles with the FlatBuffers library of the same version. If xmake does not find that version,
  update its package list with `xmake repo -u`.
- Compile the assets with `scripts/build_project.py`, or with a tool that writes the version of their format in the
  `header` field. `flatc` alone does not.
- When you build the SDK for macOS or iOS, pass the oldest version you target, for example
  `xmake f -p iphoneos --target_minver=15.0`. For macOS, also set the environment variable `MACOSX_DEPLOYMENT_TARGET`
  to that version. Otherwise, the libraries only target the version of your macOS or of your iOS SDK. Rebuild the
  packages you installed before with `xmake require --force`.

### Known issues

#### Spatial audio

- The reverberation and reflections of a sound stop with it, instead of fading out.
- An environment cannot replace the original sound: a low-pass filter does not muffle it, but makes its low
  frequencies up to 6 dB louder.
- Obstruction, occlusion and room gain change in steps, which can be heard when they change fast.
- With HRTF, when the instances of a channel share one playback position, their directions sweep from one to the next
  in each block, so they sound blurred.

#### Effects

- Fades with the `Linear` fader make a very faint tick when they start and end, at about -82 dBFS.

#### Platforms

- On iOS, opening a file reads all of it, packages included. The restart after an interruption is only tried once: if
  the system refuses it, the game stays silent.
- The CMake package does not list the libraries the static SDK depends on, such as LZ4 and the system libraries of
  your platform: link them yourself, or use the shared library.
