# Changelog

All notable changes to the Amplitude Audio SDK are recorded here, newest version first.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/). Every change is listed under the
version that ships it. Each version uses the sections it needs among `Added`, `Changed`, `Deprecated`, `Removed`,
`Fixed` and `Security`, followed by `Requirements` and `Known issues`.

## 1.0.0 - 2026-12-24

First release of the Amplitude Audio SDK, a cross-platform and data-driven audio engine for games.

### Added

#### Engine

- Projects are described by asset files: engine configuration, buses, sounds, collections, switches, switch containers,
  events, effects, attenuations, RTPCs, pipelines and sound banks. They are written in JSON and compiled with `flatc`.
- Sound banks load from a file or from memory. Their sound files load in the background, once the game calls
  `Engine::StartLoadSoundFiles`.
- Entities, listeners, rooms and environments represent the game world. The sounds of an entity (`Entity` scope) are
  affected by the room and the environments they are in. The engine finds the room from the shapes of the rooms, or the
  game sets it when `track_rooms` is `true`. The game sets the amount of each environment, or the engine computes it
  from their shapes when `track_environments` is `false`.
- `Channel` controls a playing sound: stop, pause, resume, seek, gain, location, and callbacks when it begins, ends,
  stops, pauses, resumes or loops.
- Starts, stops, pauses, resumes and seeks can be scheduled on the audio clock, to the sample. A virtual channel
  ignores the time of a scheduled resume, and resumes at once. It cannot seek. Neither can a channel that plays several
  sounds, or whose instances have their own positions.
- A channel can play from many positions at once (`Channel::AddInstance`). The instances share one playback position, or
  each has its own.
- When there are more sounds than channels, the ones with the lowest priority become virtual: they are tracked without
  being mixed, and are heard again when a channel is free. Collections and switch containers are not tracked: they stop
  when they lose their channel.
- Empty handles are safe to use, such as the result of a refused `Play` or of a `FindBus` with an unknown name: their
  methods do nothing, or return default values. Do not keep the handle of an object you removed, or any handle after
  `Engine::Deinitialize`.

#### Sound design

- Collections play one or all of their sounds, at random (with weights, and without repeating the last ones) or in
  sequence.
- Switch containers choose what to play from the state of a switch, and can fade to the new state while playing.
- Events run several actions, in parallel or one after the other: play, pause, resume, stop, mute and unmute buses.
  Events that run one action after the other can also wait: the first value of `targets` is the time in milliseconds.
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
- Long sounds can be streamed: a dedicated thread decodes them ahead of the mixer.

#### Spatial audio

- Constant-power panning on every output layout. Sounds with several channels keep their width, set by `spread`.
- Binaural rendering for headphones, with ambisonics from first to third order and HRTF datasets.
- Ambisonic decoding to speakers (AllRAD) for surround outputs, with the `AmbisonicSpeakerDecoder` node. The default
  pipeline of the sample project is made for headphones and stereo.
- Attenuation with distance and by zone (box, capsule, cone, sphere), air absorption, obstruction, occlusion,
  directivity of sources and listeners, and near-field effect.
- Early reflections from the walls of rooms with predefined or custom materials, and reverberation.

#### Effects

- Filters: `BassBoost`, `BiquadResonant`, `CompressorFilter`, `DCRemoval`, `Delay`, `Equalizer`, `Flanger`, `Lofi`,
  `MonoPole`, `PitchShift`, `Robotize` and `WaveShaper`.
- Reverbs, used as pipeline nodes: `Freeverb`, `Dattorro` and `RoomReverb`.
- Environments apply an effect to the sounds inside them.

#### Files, codecs and devices

- WAV, MP3 and AMS (ADPCM, mono or stereo) codecs.
- File systems for the disk, for packages (`.ampk`, with optional LZ4 compression), for Android assets and for iOS
  bundles.
- Audio devices through miniaudio, and a null driver when there is no device.

#### Plugins

- Plugins add drivers, codecs, filters, faders, resamplers, reverbs and pipeline nodes.
- A plugin is one `PluginDescriptor`, exposed with `AM_DEFINE_PLUGIN`. It is loaded from a shared library on desktop, or
  linked statically on every platform. A plugin built for another plugin ABI is refused.
- A plugin can offer its own interfaces to the game, through `Engine::GetPluginInterface`.

#### Tools

- `amac` compresses mono and stereo WAV files to the AMS format, and decompresses them.
- `amir` builds HRTF datasets from the IRCAM, MIT KEMAR and SADIE II databases, or from SOFA files.
- `ampk` packs a project in one file.

### Requirements

- Windows, Linux, macOS 12 or later, Android, and iOS 15 or later.
- On Windows x64, a processor with AVX2 and FMA. The engine does not check for them.
- Call the engine from one thread only, the one that calls `Engine::AdvanceFrame`.
- Building the SDK requires a C++20 compiler, [xmake](https://xmake.io), and `flatc` 26.12.11: the code it generates
  only compiles with the FlatBuffers library of the same version. If xmake does not find that version, update its
  package list with `xmake repo -u`.
- When you build the SDK for macOS or iOS, pass the oldest version you target, for example
  `xmake f -p iphoneos --target_minver=15.0`. For macOS, also set the environment variable `MACOSX_DEPLOYMENT_TARGET`
  to that version. Otherwise, the libraries only target the version of your macOS or of your iOS SDK. Rebuild the
  packages you installed before with `xmake require --force`.

### Known issues

#### Engine

- The Doppler effect is not applied: `doppler_factor` is read, but changes nothing.
- The `Seek` action of events does nothing. Use `Channel::SetPlaybackPosition`.
- The sounds of a collection play with their own effect, attenuation and spatialization, not with those of the
  collection. For gain and pitch it is the opposite: only those of the collection apply. The ones set on its entries, or
  on the sounds, are ignored.
- When the current state of a switch container plays several sounds, the first one that ends stops the others.
- A sound that is not streamed is decoded when it starts, on the thread that calls `Engine::AdvanceFrame`, unless it is
  already playing. Long sounds can delay that frame: stream them.
- Every loaded sound keeps its file open.
- A priority driven by an RTPC is read when the sound starts, and then only when its gain changes.
- The distance of a sound does not lower its priority when channels are shared out.

#### Spatial audio

- The reverberation and reflections of a sound stop with it, instead of fading out.
- The damping of the `Reverb` and `Freeverb` nodes is inverted: rooms with hard walls sound the dullest. `Dattorro` and
  `RoomReverb` ignore the materials of the room. With all of them, the reverberation depends on the proportions of the
  room, not on its size.
- A sound gets louder as soon as it enters an environment, by up to 6 dB, because the effect adds a second copy of the
  original signal. The copy fades as the amount of the environment grows, and is gone at 1.
- Obstruction, occlusion and room gain change in steps, which can be heard when they change fast.
- With HRTF, when the instances of a channel share one playback position, their directions sweep from one to the next in
  each block, so they sound blurred.
- `SpeakerPanning` ignores the height of the sounds.

#### Effects

- `DCRemoval`, `PitchShift`, `Robotize`, and `Flanger` on stereo sounds do not give the expected result.
- `BiquadResonant` is unstable when its frequency is above half of the output sample rate.
- The `Dattorro` reverb buzzes.
- Fades with the `Linear` fader make a very faint tick when they start and end, at about -82 dBFS.

#### Platforms

- On iOS, the audio does not restart after an interruption, such as a call. Opening a file reads all of it, packages
  included.
- The CMake package does not list the libraries the static SDK depends on, such as LZ4 and the system libraries of your
  platform: link them yourself, or use the shared library.
