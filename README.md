# MotorSynthClone

Version 1.1 adds a four-voice digital engine, three assignable LFOs and stereo routing to the eight-motor VST3 instrument. This independent design is inspired by the Motor Synth MKII. It uses mathematical oscillators and an approximate inertia model. It does not use hardware samples or claim to reproduce a measured motor response.

## Build on 64-bit Windows

Use Visual Studio 2022 with **Desktop development with C++**, the Windows SDK, and CMake 3.22 or newer. Run these commands in PowerShell in the folder containing CMakeLists.txt.

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --target MotorSynthClone_VST3 --parallel
```

CMake downloads the JUCE 8.0.4 archive directly from GitHub and checks its SHA-256 hash. JUCE supplies the VST3 SDK. The first configure needs internet access. No separate JUCE checkout, Git installation, Projucer, or VST3 SDK setup is needed.

The finished bundle is at `build\MotorSynthClone_artefacts\Release\VST3\MotorSynthClone.vst3`. The build leaves existing plug-ins untouched.

## Install and play

1. Close your DAW. Copy the entire **MotorSynthClone.vst3** folder into `C:\Program Files\Common Files\VST3\`. Preserve the Contents folder and its subfolders.
2. Open a 64-bit VST3 host, rescan plug-ins, and load **Rotor Works / MotorSynthClone** on an instrument track.
3. Route MIDI to the track. Play a four-note chord. Motors 01–04 show Voice 1 and motors 05–08 show Voice 2. Each pair follows the same note.
4. Drag knobs vertically or horizontally. Double-click a knob to restore its default. Select a waveform or filter by clicking its button. Drag the bottom-right corner to resize.

The instrument accepts all 16 MIDI channels, velocity, pitch bend (±2 semitones), sustain pedal, all notes off, and all sound off. The DAW can automate and save all 69 parameters. The original 38 parameter IDs and their order are preserved. Loading a version 1.0 patch selects Mixed, mutes the DCO and clears all LFO assignments.

## Stereo output

**Motor Out** applies to the two motor banks. **Split L / R** sends Voice 1 to the left and Voice 2 to the right. **Mixed** sends both banks to both channels. The DCO stays centered in either mode. Cross-Mod still uses the Voice 1 signal before the level control, even in Split mode. A mono host receives the average of both output channels.

## DCO + LFO

Open **DCO + LFO** in the header. Each of the four MIDI notes drives two motors and one digital oscillator. The digital voices share note allocation, sustain, velocity and pitch bend with the motors but track pitch immediately. The four displays show DCO pitch and amp envelope level before the layer fader.

- **Waveform** selects sine, saw, square or triangle. Tune spans ±24 semitones. Level blends the digital engine with the motors.
- **Noise** crossfades from the oscillator to an independent white noise generator per note. **Fold** adds harmonics with a sine wavefolder. Both run at twice the host sample rate before downsampling.
- **Filter** gives each DCO voice its own drive, cutoff, resonance, envelope depth and state-variable filter. Choose LP 24, BP 12, HP 12 or AP 12. The filter and amp each have their own ADSR, independent of both motor banks.
- **LFO 01–03** run freely from 0.01 to 20 Hz. Choose sine, triangle, rising saw, square or sample and hold. Select a destination and move Depth away from zero. Negative depth inverts the modulation. The traces show the running LFO signals before depth scaling, even when the destination is Off.
- **Destinations** include pitch, level, cutoff, resonance and drive on each of the three layers, plus DCO noise, DCO fold and Cross-Mod. At full depth, pitch swings by up to 2 semitones, cutoff by 4 octaves, drive by 18 dB, resonance by 75 percentage points and the other percentages by 100 points. Multiple LFOs on one destination add before the parameter limits apply. Motor pitch modulation goes through acceleration and braking.

For a moving pad, start with the DCO triangle, Noise at 8%, Fold at 35% and Cutoff at 1.5 kHz. Set LFO 01 to a 0.35 Hz sine on DCO cutoff at +30%, LFO 02 to a 2 Hz triangle on DCO fold at +20%, and LFO 03 to a 4.8 Hz sine on DCO pitch at +4%.

## Sound design

- **Motor motion.** Acceleration and Brake set the time to cover 99% of a rising or falling frequency step. A released motor brakes toward zero during the amp release. A new note can catch a spinning pair. To hear this, set Brake near 1 second and play descending notes with short gaps. Set a longer Brake for more stable release pitch. The engine retriggers matching notes, prefers the most recently released pair, then steals the oldest gated note.
- **Rotors.** The numbers show the oscillators' current frequencies in hertz. The display compresses rotation speed logarithmically to keep the markers readable. Each motor has independent low-frequency drift of up to about 2.4 cents.
- **Waveforms.** Sine, saw and square model the optical discs. Saw and square use polyBLEP edge correction. M combines the fundamental with even and odd harmonics and a commutator component around the twelfth harmonic. Higher partials fade out near Nyquist.
- **Tune and level.** Each bank spans ±24 semitones. The initial sound layers M with a saw one octave lower and a centered digital sine. Try tuning the saw to +0.07 semitones for a slow beating unison.
- **Filter.** The signal runs through a soft saturator, then a zero-delay feedback state-variable filter per motor. LP 24 cascades two low-pass stages. BP 12, HP 12 and AP 12 use one second-order stage. All-pass changes phase while preserving steady-state magnitude. Mix both banks to hear the phase shift. Env Depth adds up to ±6 octaves to Cutoff, scaled by that bank's filter ADSR.
- **Envelopes.** Each bank has separate filter and amp attack, decay, sustain, and release controls. Times are in milliseconds or seconds and sustain is a percentage.
- **Cross-Mod.** Voice 1 modulates the amplitude of its paired Voice 2 motor after filtering and amp shaping. The modulation tap is before Voice 1 Level. Try setting Voice 1 Level to zero, selecting sine for both layers, then turning Cross-Mod up to hear the sidebands. Master sets the final level.

## Verification

Enable the optional offline checks in the same build folder.

```powershell
cmake -S . -B build -DMOTOR_TESTS=ON
cmake --build build --config Release --target MotorTests --parallel
ctest --test-dir build -C Release --output-on-failure
```

The tests check motor timing at 44.1, 48 and 96 kHz, voice stealing, sustain, filter responses, all 16 oscillator/filter combinations, cross-modulation, sample-accurate MIDI, parameter recall, output channels, and rotor data. The suite also checks per-channel isolation, mono fold-down, DCO polyphony and filtering, noise and folding, LFO shapes and assignments, and migration of version 1.0 sessions. Pass two PNG paths to MotorTests to capture both editor pages with a test chord.

The GitHub Actions workflow builds a native x64 VST3 with Visual Studio 2022. The optional LLVM-MinGW compatibility code is excluded on MSVC. JUCE 8.0.4 does not officially support MinGW. Test in your target DAW before relying on the plug-in in a session.

## Project files

- `Source/Engine.*` contains the DSP and voice allocator, independent of JUCE.
- `Source/Processor.*` contains MIDI scheduling, host parameters, state recall and audio routing.
- `Source/Editor.*` contains the custom UI and animated motor display.
- `Tests/Tests.cpp` contains the offline checks.

Rotor Works is placeholder vendor metadata. Choose your own vendor name, bundle identifier, manufacturer code and plug-in code before public release. Changing plug-in codes may break recall of previous sessions.

Review the [JUCE 8.0.4 licence](https://github.com/juce-framework/JUCE/blob/8.0.4/LICENSE.md) and the [bundled VST3 SDK terms](https://github.com/juce-framework/JUCE/blob/8.0.4/modules/juce_audio_processors/format_types/VST3_SDK/LICENSE.txt) before distribution.
