# MotorSynthClone

Version 1.9.0 adds RPM-tracked bearing sound, shaft harmonics, inductive driver ripple and a shared magnetic core for each bank. Each of the 24 factory programs has its own Microphonics and Iron Hysteresis settings. The engine models these effects without samples or measurements from the original instrument.

Version 1.8.2 adds fallback fonts and guards against an empty glyph run during the first editor paint. It also prevents editor shutdown from waiting indefinitely when the Windows display driver repeatedly fails to report vertical blanking. It statically links the Visual C++ runtime in MSVC builds, uses software rendering for the embedded FL Studio editor and handles startup blocks without output buffers. It keeps the existing VST3 class and parameter IDs.

Version 1.8 adds 24 embedded factory programs and a shared Optical Grit control. Round-robin Poly and eight-motor Unison use the same eight motor profiles. The digital layer, stereo routing and three assignable LFOs work in both modes. This independent design is inspired by the Motor Synth MKII. It uses mathematical oscillators and an approximate inertia model.

## Build on 64-bit Windows

Use Visual Studio 2022 with **Desktop development with C++**, the Windows SDK, and CMake 3.22 or newer. Run these commands in PowerShell in the folder containing CMakeLists.txt.

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --target MotorSynthClone_VST3 --parallel
```

CMake downloads the JUCE 8.0.4 archive directly from GitHub and checks its SHA-256 hash. After verification, CMake applies the small compatibility fixes in `Source/GuardJuceText.cmake` and `Source/GuardJuceVBlank.cmake` to the downloaded JUCE source. JUCE supplies the VST3 SDK. The first configure needs internet access. No separate JUCE checkout, Git installation, Projucer, or VST3 SDK setup is needed.

The single-file Windows plug-in is at `build\FLStudio\Release\MotorSynthClone.vst3`. The equivalent standard bundle is at `build\MotorSynthClone_artefacts\Release\VST3\MotorSynthClone.vst3`. The build leaves existing plug-ins untouched.

## Install and play

1. Close your DAW. Move any old MotorSynthClone.vst3 folder or file outside all plug-in search paths. Extract the ZIP and copy **MotorSynthClone.vst3** into `C:\Program Files\Common Files\VST3\`. Use only one copy. The Windows download contains a single file. If using the GitHub Actions bundle instead, keep its entire Contents folder intact.
2. In FL Studio, go to **Options → Manage plugins**. Enable **Verify plugins**, **Rescan previously verified plugins** and **Rescan plugins with errors**, then click **Find installed plugins**. Open **MotorSynthClone** as a generator in a new project before opening an existing session.
3. Route MIDI to the track. Play a bass line on the opening Unison preset, or select program 10 and hold a four-note chord. Motors 01–04 show Voice 1 and motors 05–08 show Voice 2. Each pair follows the same note.
4. Drag knobs vertically or horizontally. Double-click a knob to restore its default. Select a waveform or filter by clicking its button. Drag the bottom-right corner to resize.

The instrument accepts all 16 MIDI channels, velocity, pitch bend (±2 semitones), sustain pedal, all notes off, and all sound off. The DAW can automate and save all 130 parameters. Version 1.9 adds Microphonics and Iron Hysteresis at indices 128 and 129. Sessions saved without these controls restore them at zero, preserving the older sound. Version 1.8 appends Optical Grit at index 127. Projects saved before 1.8 load with Grit at zero to preserve their pickup sound. Saved patch values keep their existing LFO target indices. If the host recorded normalized LFO destination automation, check those lanes because the list now has 21 choices instead of 19. Existing sessions retain their motor placement. The new drive, stronger coupling, equal-power pan law and body resonator can change the tone and level of older patches. Sessions from before 1.2 start in Poly with Drift at 100%. Loading a version 1.0 patch selects Stereo at zero width, mutes the DCO and clears all LFO assignments.

## Factory programs

New instances open on **01 · Cyber Sub-Rotor** in Unison with Optical Grit at 35%, Microphonics at 40% and Iron Hysteresis at 45%. Use **PREV** and **NEXT** to wrap through the bank, or click the green display to choose a category and sound. The same 24 names are available through the VST3 program list in hosts that expose it. In FL Studio you can always use the built-in selector.

An asterisk indicates changes since recall. Each selection loads all 130 values, including pan trims, LFO targets and sequencer steps. To preserve edits, save the project or a host preset before switching. Reopening a project restores the selected index, the edited settings and any host-supplied program names. A blank rename restores the original name. The factory sounds remain unchanged. No preset files are required.

| Bass · 01–06 | Drones and pads · 07–12 | Leads · 13–18 | Rhythms · 19–24 |
| --- | --- | --- | --- |
| 01 Cyber Sub-Rotor | 07 Turbine Cathedral | 13 Scrapyard Siren | 19 Ratchet Factory |
| 02 Hardstyle Torque Punch | 08 Orbital Rotor Choir | 14 Commutator Screamer | 20 Neon Chase 16ths |
| 03 Fuzz Face Acid Grind | 09 Magnetic Crosstalk | 15 Replicant Brass | 21 Rotor Ping-Pong |
| 04 Dystopian Unison Reese | 10 Brass & Steam Strings | 16 Cross-Mod Arc | 22 Hardstyle Gate |
| 05 Optical 303 Squelch | 11 Slow Brake Requiem | 17 Broken Tachometer | 23 Steam Valve Pulse |
| 06 Hydraulic Low-End | 12 Subterranean Hum | 18 Tube Coil Solo | 24 Strobe Polyrhythm |

Try single notes around MIDI 38 for bass, or hold a D minor chord for several seconds on the pads. Play overlapping notes on the leads to hear the motors glide. Hold a chord for programs 19–21 and one key for 22–24. Each program has its own master trim, balanced using representative phrases. Output levels still depend on the notes and velocity.

## Performance strip

Click **OFF** beside **ARP / SEQ** and hold a chord. The eight numbered buttons run from left to right. The green lamp marks the current step. A dark button is a rest. The strip stays visible on both editor pages.

- **Mode** selects Up, Down, Up/Down, Random or 8-Step Seq. Up/Down reverses without duplicating the end notes. Random chooses from the held notes and octaves. Use sustain to keep the chord playing after releasing the keys.
- **Rate** spans quarters to thirty-seconds. D lengthens a step by half. T gives two-thirds of the straight duration. The instrument reads BPM from the host and uses the internal 30–300 BPM knob when BPM is unavailable. The default fallback is 120 BPM. The first strike sounds immediately. During playback the following boundaries align to the host quarter-note grid when available. A loop or seek restarts the pattern. Stopping playback releases the clocked notes.
- **Octave** spans one to three octaves. **Gate** sets the sounding portion of each hit from 10% to 100%. The amp envelope can continue through the rest of the step.
- **1x–4x** repeats the same note evenly within a step. Each strike goes through the motor allocator. In Poly each new strike advances to the next motor pair, retaining its spin. Unison plays the entire bank on each strike.
- **Tie** carries the final hit into the following active step. The linked step holds the same pitch, ignoring its pitch and ratchet settings. A rest breaks the chain.
- **8-Step Seq** reveals a semitone menu above each ratchet menu. Hold one note to transpose the pattern. Each step adds −12 to +12 semitones to the lowest held key. Octave advances after each eight-step pass. The initial pattern is 0, +7, +12, +3, +10, +7, +5, +3.

For a starting pattern, use 1/8 with 65% gate, set step 3 to 2x, tie step 5 to step 6, and switch step 8 off. Try 20 ms Acceleration and 900 ms Brake for quick attacks with coasting wheels.

## Oscilloscope and strobes

The oscilloscope stays visible on both editor pages. Select **Voice 1** or **Voice 2** to inspect the average of the two channels of that motor bank after pan, amp, filtering, cross-modulation, distortion and level, before the chassis return. **Master Sum** (amber) shows the average of the final left and right channels including the digital layer, chassis and master processing. Selecting a trace only affects the display. The editor opens on Master Sum.

The display searches for a rising zero crossing in 2,048 recent samples, draws a 1,024-sample sweep and scales it to the signal peak. The readout shows the peak in dB relative to 1.0. The 60 Hz timer drains a lock-free JUCE FIFO. If the editor falls behind, the audio thread skips monitor data and continues rendering audio.

The strobe masks have four rings with 8, 12, 16 and 24 teeth from hub to rim. The whole mask sweeps against a reference that follows the note, tuning, calibration, pitch bend, Unison spread and magnetic pull. Slower and faster shaft speeds sweep in opposite directions. Once the shaft speed is within 0.1% of the reference, the pattern holds still while the frequency readout continues to show flutter and disc wobble. Release the note and the rings coast against a stationary reference. For a clear view, try a 300 ms Acceleration and 1.5 s Brake in Unison.

## Mechanical controls and analog distortion

The six **Master / Mechanical** knobs stay visible on both pages. Each motor bank has a **Distortion** knob at the right of its filter row. Double-click any knob to restore its default.

| Host parameter | ID | Default | At maximum |
| --- | --- | --- | --- |
| Crosstalk | `crosstalkAmount` | 25% | 25% of each neighboring coil plus pitch pull |
| Chassis Resonance | `chassisResonance` | 35% | Strongest soft-limited body resonance |
| Optical Grit | `opticalGrit` | 35% | Full pickup imperfections and brush arcing |
| Microphonics | `microphonics` | 40% | Strongest shaft whir and friction noise during play and braking |
| Iron Hysteresis | `ironHysteresis` | 45% | Strong saturation, magnetic memory and inductive driver ripple |
| Stereo Width | `motorStereoWidth` | 75% | Full pan spread |
| Voice 1 Distortion | `voice1Distortion` | 0% | Voice 1 saturation |
| Voice 2 Distortion | `voice2Distortion` | 0% | Voice 2 saturation |

The processor stores each continuous amount from 0 to 1, displays it as a percentage and smooths changes on the audio thread. In FL Studio, move the desired knob, then use **Tools → Last tweaked → Create automation clip**. The two distortion amounts are independent of the existing Drive parameters.

**Microphonics** follows each motor's actual speed. Listen to **11 Slow Brake Requiem** with short amp releases to hear it in isolation. Each rotor contributes the first and second shaft harmonics and a band of independently seeded friction noise. The noise centre rises with speed. The acoustic signal follows the pan of its own motor and feeds the bank filter independently of the note gate. When the rotor slows, the sound fades to silence. The host receives a 12-second tail indication for long brakes.

**Iron Hysteresis** gives the four motors in each bank a shared magnetic load. Hold a chord on **09 Magnetic Crosstalk**, or raise Detune on **04 Dystopian Unison Reese**, then turn Iron up slowly. You can hear the beating notes change the saturation together. **02 Hardstyle Torque Punch** and **14 Commutator Screamer** start with a stronger setting.

- The left and right sums each have their own core. Each core combines a reversible saturation curve with a magnetic domain that retains its previous state until the field crosses a threshold. The flux follows with a short lag. Two updates per audio sample and time constants in seconds keep the response consistent across sample rates.
- The core uses the panned, velocity-weighted pickup signals before the note filters, plus the acoustic signal. The bank filter processes the change in signal caused by the core together with the acoustic signal. It uses the bank mode, resonance and cutoff with the highest active filter envelope. This parallel arrangement keeps the individual note filters and amp releases intact. Both paths feed the selected Tube or Fuzz circuit. The DCO stays independent.
- Iron also blends in the first switching harmonic of a variable-duty PWM driver. The M pickup and the coil feeding Crosstalk carry its sidebands. Velocity and speed set the switching character, rapid speed changes increase the ripple, and sidebands fade before Nyquist.

**Optical Grit** continuously blends in the imperfections of all eight pickups. Try 20% for a slight edge, 35% for the starting setting or 80–100% for a rougher sound. Set Grit, Microphonics and Iron Hysteresis to zero together to hear the original calibrated pickups. The digital layer stays independent. For a direct comparison, turn both banks’ Distortion down, turn off Crosstalk and mute the DCO.

- Each motor has a different, fixed 12-segment reflectivity map. A smoothly interpolated spot reads the disc. Small variations from turn to turn affect level and square-wave duty. The detector rises in 14 microseconds and falls in 48 microseconds. A biased cubic response adds second and third harmonics to the optical sine.
- The inductive M pickup uses an asymmetric magnetic saturation curve projected onto 32 harmonics. Partials fade before Nyquist. Each brush contact can excite a short band-limited pulse with a fractional sample offset. Arc energy grows with shaft speed and rolls off when the contact frequency approaches Nyquist. These impulses also enter the crosstalk path even when an optical waveform is selected.
- **Drift** changes shaft-speed instability. **Optical Grit** changes how the shaft is read. Set Drift to zero and raise Grit to hear the pickup without speed wander.

**Crosstalk** blends the raw inductive pickup of each immediate neighbor into the receiving motor before Drive and filtering. The two chains are 01–02–03–04 and 05–06–07–08. Neither wraps around or feeds the other. The default adds 6.25% per neighbor. Turning this control up also pulls the motor slightly toward its neighbors’ speeds. The pitch correction uses the previous shaft speeds and decreases as a neighbor stops. Zero disables both effects. Drift remains independent. Optical modes still generate an inductive signal, so a coasting coil can color an adjacent sounding note.

**Chassis Res** adjusts the stereo body sound excited by positive shaft acceleration. Each bank has independent left and right resonators at 85 Hz (Q 4) and 165 Hz (Q 3.5). The return follows each motor's pan. For a strong thump, turn the control past 50%. A soft limiter rounds off peaks on stacked attacks before the chassis return joins the master mix. Set it to zero to mute the return. To audition it, mute the DCO, shorten Acceleration, lengthen the amp attack and play short notes from rest.

**Tube** is the default switch position above each Distortion knob. In Tube mode, **Distortion** processes the bank’s stereo sum after the filters and envelopes, before Level. A 220 Hz boost reaches +6 dB at maximum. A biased soft stage, a small squared component and a second asymmetric soft/hard clipping stage add even and odd harmonics. A 5.2 kHz pole rolls off the highs. Stereo-linked gain compensation compares input and filtered output power over roughly 45 ms. A 0% setting bypasses this stage entirely. The DCO, chassis return and Voice 1 cross-modulation tap remain outside the distortion stage.

### Germanium Fuzz Face

Click **TUBE** above either Distortion control to switch that bank to **FUZZ**. The distortion amount sets the wiper of a 1 kΩ pot. Turning it clockwise bypasses more emitter resistance through the 20 µF capacitor. Zero is dry. The first quarter blends in the circuit to ease engagement. A linked stereo level follower compensates for changes in gain. Lower the pre-filter Drive or play softly to hear cleanup and bias recovery.

Each channel solves the Ebers–Moll currents of two transistors using a bounded Newton iteration at twice the audio rate. The circuit uses a 9 V supply, 33 kΩ and 8.2 kΩ collector resistors, 100 kΩ feedback, a 10 kΩ source and a 2.2 µF input capacitor. Both capacitor voltages evolve with the input. Half-band FIR filters handle interpolation and decimation. The wet output includes an 18 Hz DC blocker. The oversampling filters add seven samples of delay to the fuzz path.

The NPN model uses representative germanium parameters with 20 nA saturation current, forward gains of 75 and 115, and reverse gain of 2. These are engineering estimates. Individual 2N1308 and AC128 parts vary considerably. The circuit uses the NPN voltage convention even for the PNP-style sound.

For an independent reference run `ngspice -b Tests/FuzzFace.cir`. ngspice is optional and is only used to check the circuit. At 75% fuzz and 64 mV peak input at 220 Hz, ngspice 44.2 reports 4.3757 V quiescent Q2 collector bias, 4.5926 V average and 6.0189 V RMS over 50–100 ms. The offline tests compare the real-time solver with these results at 44.1, 48 and 96 kHz.

## Voice mode

**POLY** rotates through four pairs. Play the same short note four times to hear and see motors **1 + 5**, **2 + 6**, **3 + 7**, then **4 + 8**. The fifth strike wraps to the first pair. The allocator skips held and sustained pairs whenever a free one is available. With four gated notes it steals the pair at the rotating cursor. A coasting motor keeps its remaining speed when reused.

**UNISON** assigns all eight motors and all four digital slots to one note, with reduced gain per slot. The last key takes priority. Releasing it returns to the previous held key, respecting the sustain pedal. Switching modes while holding notes redistributes them without resetting the motors.

Each motor bank has two compact encoders above its rotors. **Detune** sets the outer Unison offsets in cents. At the default 12 cents, the four offsets are −12, −4, +4 and +12 cents before individual calibration. **Drift** controls slow speed wander, disc wobble and bearing flutter for that bank in both modes. The digital oscillators keep their own tuning.

To audition silent rotation, turn Microphonics and Iron Hysteresis down to zero, set both motor Brake controls to 2 seconds and all three amp releases to 10 ms. Play one note in Unison, then release it. The sound fades quickly while the eight wheels keep slowing. MIDI All Sound Off and processor reset stop rotation immediately.

## Individual motors

Hover over any rotor to see its acceleration and brake rates, pitch trim and gain trim. Each profile comes from the motor index (0–7 in code, 01–08 on the panel). Repeated notes, voice stealing, mode changes, panic, sample-rate changes and session reloads preserve the same calibration.

| Fixed property | Range | Effect |
| --- | --- | --- |
| Acceleration rate | 90–112% | Higher values reach the target sooner |
| Brake rate | 88–114% | Higher values slow down sooner |
| Pitch trim | ±4.5 cents | Adds to Tune and the Unison spread |
| Disc phase and eccentricity | 0–2π and 0.08–0.22% | Modulates pitch and amplitude once per revolution at 100% Drift |
| Coil skew | ±0.08 | Adds a small asymmetric component to the M pickup |
| Optical duty cycle | 48.5–51.5% | Shifts the falling edge of the square wave |
| Gain trim | ±0.6 dB | Adjusts each motor after its filter |

At 0% Drift, the time-varying wobble, flutter and wander disappear. Static calibration, timing and pickup differences remain. At 100%, a band of noise around 12–95 Hz adds subtle flutter that increases with RPM. At 200%, all three fluctuations double. The audio engine drives each strobe from the corresponding shaft speed.

To compare timing, select **UNISON**, match both banks' Tune settings, set Detune and Drift to zero and use a 500 ms Acceleration and 2 s Brake on both banks. Hold A4, then release it. Compare the frequency readouts as the motors approach their individual targets and coast down. Switch to **POLY** and repeat A4 to hear each pair in sequence.

## Stereo output

**Motor Out** defaults to **Stereo**. Use the trims under each wheel to position that motor before the stereo bank sum. The eight parameters `motor1Pan` through `motor8Pan` run from −1 (left) to +1 (right). The defaults mirror the two banks.

| Pair | Voice 1 | Voice 2 |
| --- | --- | --- |
| 1 + 5 | L 80% | R 80% |
| 2 + 6 | R 40% | L 40% |
| 3 + 7 | L 40% | R 40% |
| 4 + 8 | R 80% | L 80% |

**Stereo Width** (`motorStereoWidth`) multiplies each pan before equal-power panning. At the default 75%, an 80% left trim places the motor 60% left. Set width to zero for mono or 100% for the full spread.

**Split L / R** bypasses the trims and assigns Voice 1 left and Voice 2 right. Width still narrows both banks toward the center. Old Split patches load at 100% width. Old Mixed patches load in Stereo at 0%. The DCO stays centered. Cross-Mod uses the Voice 1 signal before panning and Level. A mono host receives the average of the two output channels.

## DCO + LFO

Open **DCO + LFO** in the header. Each of the four MIDI notes drives two motors and one digital oscillator. The digital voices share note allocation, sustain, velocity and pitch bend with the motors but track pitch immediately. The four displays show DCO pitch and amp envelope level before the layer fader.

- **Waveform** selects sine, saw, square or triangle. Tune spans ±24 semitones. Level blends the digital engine with the motors.
- **Noise** crossfades from the oscillator to an independent white noise generator per note. **Fold** adds harmonics with a sine wavefolder. Both run at twice the host sample rate before downsampling.
- **Filter** gives each DCO voice its own drive, cutoff, resonance, envelope depth and state-variable filter. Choose LP 24, BP 12, HP 12 or AP 12. The filter and amp each have their own ADSR, independent of both motor banks.
- **LFO 01–03** run freely from 0.01 to 20 Hz. Choose sine, triangle, rising saw, square or sample and hold. Select a destination and move Depth away from zero. Negative depth inverts the modulation. The traces show the running LFO signals before depth scaling, even when the destination is Off.
- **Destinations** include pitch, level, cutoff, resonance and drive on each of the three layers, plus DCO noise, DCO fold and Cross-Mod. At full depth, pitch swings by up to 2 semitones, cutoff by 4 octaves, drive by 18 dB, resonance by 75 percentage points and the other percentages by 100 points. Multiple LFOs on one destination add before the parameter limits apply. Motor pitch modulation goes through acceleration and braking.
- **MOTOR PAN** moves the eight pan positions with a 45° offset between successive motors. Each LFO uses its selected shape, including delayed sample-and-hold changes. The small green indicators show the actual positions after modulation and width. The knobs show the saved trims. Select Stereo for individual movement.
- **STEREO WIDTH** changes the spread in either routing mode. Multiple LFOs sum before the width is clamped between mono and full spread. Try LFO 01 at 0.32 Hz and +65% on Motor Pan, then LFO 02 at 0.12 Hz and +20% on Stereo Width.

For a moving pad, start with the DCO triangle, Noise at 8%, Fold at 35% and Cutoff at 1.5 kHz. Set LFO 01 to a 0.35 Hz sine on DCO cutoff at +30%, LFO 02 to a 2 Hz triangle on DCO fold at +20%, and LFO 03 to a 4.8 Hz sine on DCO pitch at +4%.

## Sound design

- **Motor motion.** Acceleration and Brake set the nominal time to cover 99% of a rising or falling speed change. Each motor divides that time by its corresponding rate multiplier. On release, the motor brakes toward rest independently of the amp envelope. Longer Brake settings keep the pitch steadier during the audible tail.
- **Rotors.** The readings show oscillator frequency in hertz. Each motor integrates its own strobe phase on the audio thread. The editor requests updates at 60 Hz and reads a consistent speed and phase pair for each wheel, even when the amp is silent. Actual frame delivery depends on host scheduling. If the host suspends audio processing, the rotor simulation pauses with it.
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

The tests check shaft harmonics, independent bearing noise, braking tails, magnetic memory, intermodulation between motors, velocity-dependent driver ripple, complete recall and audible output of every factory program, pickup harmonics, reproducibility, clean bypass, preset navigation, program aliases, edited-state recovery, motor timing at 44.1, 48 and 96 kHz, voice stealing, sustain, filter responses, all 16 oscillator/filter combinations, cross-modulation, sample-accurate MIDI, parameter recall, output channels, and rotor data. The suite also checks per-channel isolation, mono fold-down, DCO polyphony and filtering, noise and folding, LFO shapes and assignments, and migration of version 1.0 sessions. The motor tests verify profile bounds and uniqueness, deterministic motion, calibration after panic, RPM-dependent flutter, phase-locked wobble, pickup bias, duty cycle, gain trims, repeated strikes, slot stealing, pedal and mode changes, detune spread, silent braking and the painted motion of all eight wheels. Stereo tests check all eight motor paths at both pan limits and zero width, including the chassis return, plus automation, state recall and Split migration. Effect checks cover host and knob updates, state recall, old patch defaults, distortion harmonics, gain compensation, channel isolation and chassis limiting. Additional checks cover the coupling matrix, raw coil generation, resonator tuning and stereo isolation, strobe lock and glide, scope isolation, buffer wraparound, overflow and rendering all three traces. Pass two PNG paths to MotorTests to capture both editor pages with a test chord.

The GitHub Actions workflow builds a native x64 VST3 with Visual Studio 2022. The optional LLVM-MinGW compatibility code is excluded on MSVC. JUCE 8.0.4 does not officially support MinGW. Test in your target DAW before relying on the plug-in in a session.

## Project files

- `Source/Engine.*` contains the DSP and voice allocator, independent of JUCE.
- `Source/Processor.*` contains MIDI scheduling, host parameters, state recall and audio routing.
- `Source/FactoryPresets.*` expands the 24 sound designs into complete parameter snapshots at startup.
- `Source/Sequencer.h` handles the held keys, clock, ties, ratchets and pitch sequence.
- `Source/FuzzFace.h` solves the stereo channels independently. `Tests/FuzzFace.cir` is the reference netlist.
- `Source/Editor.*` contains the custom UI and animated motor display.
- `Tests/Tests.cpp` contains the offline checks.

Rotor Works is placeholder vendor metadata. Choose your own vendor name, bundle identifier, manufacturer code and plug-in code before public release. Changing plug-in codes may break recall of previous sessions.

Review the [JUCE 8.0.4 licence](https://github.com/juce-framework/JUCE/blob/8.0.4/LICENSE.md) and the [bundled VST3 SDK terms](https://github.com/juce-framework/JUCE/blob/8.0.4/modules/juce_audio_processors/format_types/VST3_SDK/LICENSE.txt) before distribution.

## Windows load regression tests

Configure with `-DMOTOR_TESTS=ON`, build the full Release solution, then run `ctest --test-dir build -C Release --output-on-failure`. The MSVC suite loads the VST3 from both locations, connects the component and controller, activates audio and attaches the editor twice to separate Win32 windows. The test executable's FL prefix selects JUCE's FL Studio code paths. This is a small native test host and does not run Image-Line's wrapper.
