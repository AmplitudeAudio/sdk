# Changelog

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

## 1.0.0 - 2026-12-24

First release of the Amplitude Audio SDK, a cross-platform and data-driven audio engine for games.

### Added

#### Engine

- JSON project assets, compiled to versioned binary files and validated when loaded.
- Sound banks loaded from a file or from memory, with background loading of sound files.
- Entities, listeners, rooms and environments.
- Channel control: stop, pause, resume, seek, gain, location and event callbacks.
- Sample-accurate scheduling of starts, stops, pauses, resumes and seeks.
- Channel instancing, with a shared or separate playback position per instance.
- Priority-based voice management with virtual channels, for sounds, collections and switch containers.
- Automatic virtualization of sounds that are out of range.

#### Sound design

- Collections: play one or all, at random or in sequence.
- Switch containers, with a fade per entry.
- Events, with parallel or sequential actions.
- RTPCs for gains, pitches, priorities, spreads and effect parameters.
- Bus hierarchy with gain, mute, fades and auto-ducking.
- Tags on sounds, collections and switch containers.
- Faders: `Constant`, `Linear`, `Ease`, `EaseIn`, `EaseOut`, `EaseInOut`, `Exponential`, `SCurveSmooth` and
  `SCurveSharp`.

#### Mixing and output

- Mono, stereo, quad, 5.1 and 7.1 sounds and outputs.
- `UInt8`, `Int16`, `Int24`, `Int32` and `Float32` output formats, with dithering for 8 and 16-bit.
- Master limiter.
- Node-based pipelines, defined as assets.
- Resamplers: `linear`, `cubic`, `sinc` and `sinc_best`.
- In-memory and streamed sounds.

#### Spatial audio

- Constant-power panning on every output layout.
- Binaural rendering with HRTF and ambisonics, from first to third order.
- Ambisonic decoding to speakers (AllRAD).
- Distance attenuation with box, capsule, cone and sphere zones.
- Air absorption, obstruction, occlusion, directivity and near-field effect.
- Doppler effect.
- Room reflections and reverberation, with predefined and custom wall materials.

#### Effects

- Filters: `BassBoost`, `BiquadResonant`, `CompressorFilter`, `DCRemoval`, `Delay`, `Equalizer`, `Flanger`, `Lofi`,
  `MonoPole`, `PitchShift`, `Robotize` and `WaveShaper`.
- Reverbs: `Freeverb`, `Dattorro` and `RoomReverb`.
- Environment effects.

#### Files, codecs and devices

- WAV, MP3 and AMS (ADPCM) codecs.
- Disk, package (`.ampk`), Android asset and iOS bundle file systems.
- miniaudio and null drivers.

#### Plugins

- Custom drivers, codecs, filters, faders, resamplers, reverbs and pipeline nodes.
- Shared libraries on desktop, static linking on every platform.
- Custom plugin interfaces, through `Engine::GetPluginInterface`.

#### Tools

- `amac`: AMS audio compression.
- `amir`: HRTF datasets from IRCAM, MIT KEMAR, SADIE II and SOFA files.
- `ampk`: project packaging.

### Requirements

- Windows, Linux, Android, macOS 12 or later, or iOS 15 or later.
- AVX2 and FMA on Windows x64.
- To build: a C++20 compiler, [xmake](https://xmake.io) 3.0.4 or later, and `flatc` 26.12.11.

### Known issues

- Reverberation and reflections stop with their sound, without a tail.
- Environment effects cannot replace the original sound.
- Fast changes of obstruction, occlusion and room gain are audible as steps.
- HRTF instances that share a playback position sound blurred.
- The `Linear` fader makes a faint tick at the start and the end of a fade.
- Doppler is not supported on channels with several instances.
- Seeking is not supported on channels that play several sounds, or separate instances.
- Virtual channels do not fire `Loop` events.
- A scheduled resume can start early if the channel becomes virtual before its time.
- On iOS, files are read entirely when opened, and audio may not restart after an interruption.
- The CMake package does not list the dependencies of the static library.
