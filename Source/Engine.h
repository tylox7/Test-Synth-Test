#pragma once
#include "FuzzFace.h"
#include <array>
#include <cstdint>

namespace motor
{
enum Param
{
    wave, accel, brake, tune, level, mode, drive, cutoff, resonance, depth,
    filterA, filterD, filterS, filterR, ampA, ampD, ampS, ampR, noise, fold, detune, driftAmount, count
};

struct Spec
{
    const char* id;
    const char* name;
    const char* unit;
    float low, high, centre, initial;
};

// Times are in milliseconds. A centre value sets the physical value at 50% travel.
inline constexpr std::array<Spec, count> specs {{
    { "wave", "Waveform", "", 0, 3, 1.5f, 3 },
    { "accel", "Acceleration", "ms", 1, 3000, 150, 32 },
    { "brake", "Brake", "ms", 1, 5000, 350, 600 },
    { "tune", "Tune", "st", -24, 24, 0, 0 },
    { "level", "Level", "%", 0, 100, 50, 75 },
    { "mode", "Filter mode", "", 0, 3, 1.5f, 0 },
    { "drive", "Drive", "dB", 0, 30, 15, 5 },
    { "cutoff", "Cutoff", "Hz", 20, 20000, 1200, 3300 },
    { "res", "Resonance", "%", 0, 100, 50, 19 },
    { "depth", "Filter depth", "oct", -6, 6, 0, 2 },
    { "filterA", "Filter attack", "ms", 1, 5000, 160, 16 },
    { "filterD", "Filter decay", "ms", 1, 5000, 240, 380 },
    { "filterS", "Filter sustain", "%", 0, 100, 50, 30 },
    { "filterR", "Filter release", "ms", 1, 8000, 350, 390 },
    { "ampA", "Amp attack", "ms", 1, 5000, 160, 8 },
    { "ampD", "Amp decay", "ms", 1, 5000, 240, 320 },
    { "ampS", "Amp sustain", "%", 0, 100, 50, 78 },
    { "ampR", "Amp release", "ms", 1, 8000, 350, 210 },
    { "noise", "Noise", "%", 0, 100, 50, 0 },
    { "fold", "Fold", "%", 0, 100, 50, 20 },
    { "detune", "Detune", "ct", 0, 50, 25, 12 },
    { "drift", "Drift", "%", 0, 200, 100, 100 }
}};
inline constexpr Spec crossSpec { "cross", "Cross-Mod", "%", 0, 100, 50, 0 };
inline constexpr Spec masterSpec { "master", "Master", "dB", -60, 6, -12, -6 };

inline constexpr Spec crosstalkSpec { "crosstalkAmount", "Crosstalk", "%", 0, 1, .5f, .25f };
inline constexpr Spec chassisSpec { "chassisResonance", "Chassis Resonance", "%", 0, 1, .5f, .35f };
inline constexpr Spec distortionSpecs[] {
    { "voice1Distortion", "Voice 1 Distortion", "%", 0, 1, .5f, 0 },
    { "voice2Distortion", "Voice 2 Distortion", "%", 0, 1, .5f, 0 }
};

inline constexpr Spec gritSpec { "opticalGrit", "Optical Grit", "%", 0, 1, .5f, .35f };
inline constexpr Spec micSpec { "microphonics", "Microphonics", "%", 0, 1, .5f, .40f };
inline constexpr Spec ironSpec { "ironHysteresis", "Iron Hysteresis", "%", 0, 1, .5f, .45f };
inline constexpr Spec widthSpec { "motorStereoWidth", "Motor Stereo Width", "%", 0, 1, .5f, .75f };
inline constexpr Spec panSpecs[] {
    { "motor1Pan", "Motor 1 Pan", "pan", -1, 1, 0, -.8f },
    { "motor2Pan", "Motor 2 Pan", "pan", -1, 1, 0,  .4f },
    { "motor3Pan", "Motor 3 Pan", "pan", -1, 1, 0, -.4f },
    { "motor4Pan", "Motor 4 Pan", "pan", -1, 1, 0,  .8f },
    { "motor5Pan", "Motor 5 Pan", "pan", -1, 1, 0,  .8f },
    { "motor6Pan", "Motor 6 Pan", "pan", -1, 1, 0, -.4f },
    { "motor7Pan", "Motor 7 Pan", "pan", -1, 1, 0,  .4f },
    { "motor8Pan", "Motor 8 Pan", "pan", -1, 1, 0, -.8f }
};

constexpr int digital = 2;
constexpr bool usesParameter (int layer, int index)
{
    return layer == digital ? index < detune && index != accel && index != brake
                            : index < noise || index >= detune;
}

enum LfoParam { shape, speedHz, amount, destination, lfoCount };
inline constexpr Spec rateSpec { "rate", "Rate", "Hz", .01f, 20, 2, 1 };
inline constexpr Spec amountSpec { "amount", "Depth", "%", -100, 100, 0, 0 };

// Destination order is part of the host preset format. Cutoff spans are octaves.
struct Target { const char* name; int layer; Param param; float span; };
inline constexpr Target targets[] {
    { "Off", -1, count, 0 },
    { "V1 pitch", 0, tune, 2 }, { "V1 level", 0, level, 100 },
    { "V1 cutoff", 0, cutoff, 4 }, { "V1 resonance", 0, resonance, 75 },
    { "V1 drive", 0, drive, 18 },
    { "V2 pitch", 1, tune, 2 }, { "V2 level", 1, level, 100 },
    { "V2 cutoff", 1, cutoff, 4 }, { "V2 resonance", 1, resonance, 75 },
    { "V2 drive", 1, drive, 18 },
    { "DCO pitch", digital, tune, 2 }, { "DCO level", digital, level, 100 },
    { "DCO cutoff", digital, cutoff, 4 }, { "DCO resonance", digital, resonance, 75 },
    { "DCO drive", digital, drive, 18 }, { "DCO noise", digital, noise, 100 },
    { "DCO fold", digital, fold, 100 }, { "Cross-Mod", -1, count, 100 },
    { "MOTOR PAN", -1, count, 1 }, { "STEREO WIDTH", -1, count, 1 }
};
constexpr int panTarget = 19, widthTarget = 20;
using LfoSettings = std::array<float, lfoCount>;
using Bank = std::array<float, count>;
struct Patch
{
    Patch();
    std::array<Bank, 3> banks {};
    std::array<LfoSettings, 3> lfos {{{ 0, .5f, 0, 0 }, { 1, 2, 0, 0 }, { 0, 5, 0, 0 }}};
    bool unison = false;
    std::array<bool, 2> fuzz {};
    float opticalGrit = gritSpec.initial;
    float microphonics = micSpec.initial, ironHysteresis = ironSpec.initial;
    float split = 0, motorStereoWidth = widthSpec.initial;
    std::array<float, 8> motorPan {};
    float cross = crossSpec.initial, master = masterSpec.initial;
    float crosstalkAmount = crosstalkSpec.initial, chassisResonance = chassisSpec.initial;
    std::array<float, 2> distortion { distortionSpecs[0].initial, distortionSpecs[1].initial };
};

struct Envelope
{
    enum Stage { idle, attack, decay, sustain, release } stage = idle;
    float value = 0, step = 0;
    void start();
    void stop (float releaseSamples);
    float tick (const float* adsr, float samplesPerMs);
};

struct Filter
{
    struct Stage
    {
        float s1 = 0, s2 = 0;
        float process (float x, float g, float k, int type);
    } a, b;
    float process (float x, float normalisedCutoff, float res, int type);
};

struct VoicePath
{
    Filter filter;
    Envelope ampEnv, filterEnv;
    void start();
    void stop (const Bank&, float rate);
    float process (float driven, const Bank&, float rate);
};

// One atomic snapshot per motor. Turns tracks strobe error in [0, 1).
struct RotorState
{
    float rpm = 0, turns = 0;
    float hz() const { return rpm / 60; }
};

struct MotorTolerances
{
    float accelMultiplier, brakeMultiplier, staticPitchOffsetCents;
    float discEccentricityPhase, eccentricityAmount;
    float coilHarmonicSkew, squareDuty, gainTrimDb;
    static MotorTolerances forIndex (int motorIndex);
};

struct Pickup
{
    float selected = 0, coil = 0, whir = 0;
};
using Pickups = std::array<Pickup, 4>;
float coupledInput (const Pickups&, int slot, float crosstalkAmount);

struct Stereo
{
    float left = 0, right = 0;
    float mono() const { return (left + right) * .5f; }
};

Stereo panGains (float position, float width);

struct Chassis
{
    std::array<Filter::Stage, 2> low {}, high {};
    float g85 = 0, g165 = 0;
    void prepare (float rate);
    float tick (int channel, float excitation);
    static float limit (float resonance, float amount);
};

struct AnalogDistortion
{
    void prepare (float rate);
    void reset();
    Stereo process (Stereo input, float amount);

private:
    struct Channel
    {
        Filter::Stage emphasis;
        float previous = 0, tone = 0;
    };
    std::array<Channel, 2> channels {};
    float emphasisG = 0, toneCoeff = 0, powerCoeff = 0;
    float dryPower = 0, wetPower = 0;
};

struct PickupModel
{
    static constexpr int segments = 12, taps = 24;
    std::array<float, segments> reflectivity {};
    std::array<float, taps> sparks {};
    uint32_t seed = 0, initialSeed = 0;
    float rise = 0, fall = 0, photo = 0, cycle = 0;
    int head = 0;
    void prepare (int index, float rate);
    void reset();
    Pickup read (float phase, float dt, float hz, int shape, const MotorTolerances&, float grit);
};

struct MagneticCore
{
    // One magnetic circuit per bank and stereo side.
    float domain = 0, flux = 0, previous = 0;
    float eddy = 0, retention = 0;
    Filter filter;
    void prepare (float rate);
    float magnetise (float input, float amount);
};

struct Motor : VoicePath
{
    MotorTolerances tolerances {};
    PickupModel pickup;
    Filter::Stage friction;
    uint32_t bearingSeed = 1;
    float driverPhase = 0, load = 0;
    float whir (float rate);
    float ripple (float rate, float velocity);
    double rotorPhase = 0, displayTurns = 0, currentRPM = 0;
    float pitchRatio = 1, gainTrim = 1;
    float lastTimeMs = 0, slew = 0;
    float drift = 0, driftGoal = 0, wobble = 0, flutter = 0;
    float fast = 0, slow = 0, fastCoeff = 0, slowCoeff = 0, flutterScale = 0;
    RotorState rotor;
    uint32_t seed = 1, flutterSeed = 1;
    int countdown = 0;
    void prepare (int motorIndex, float rate);
    void advanceRotation (float targetHz, const Bank&, float rate);
    Pickup generate (float target, const Bank&, float rate, float grit = gritSpec.initial,
                     float velocity = 1, float iron = 0);
    float filterPickup (float raw, const Bank&, float gain, float rate);
    float preFilter = 0;
};

struct Dco : VoicePath
{
    double phase = 0;
    uint32_t seed = 1;
    float hz = 0, previous = 0;
    float tick (float frequency, const Bank&, float gain, float rate);
};

struct Lfo
{
    double phase = 0;
    float held = 0, previousHeld = 0, output = 0;
    float sample (int waveform, float delay) const;
    uint32_t seed = 1;
    float tick (const LfoSettings&, float rate);
};

struct FuzzBus
{
    FuzzFace left, right;
    float dryPower = 0, wetPower = 0, coeff = 0, blend = 0;
    void prepare (float rate, bool enabled);
    Stereo process (Stereo dry, Stereo tube, float amount, bool enabled, float smoothing);
};

class Engine
{
public:
    void prepare (float sampleRate, const Patch&);
    void setPatch (const Patch&);
    void noteOn (int channel, int note, float velocity);
    void noteOff (int channel, int note);
    void pedal (int channel, bool down);
    void bend (int channel, int wheel);
    void allOff (int channel, bool immediate);
    Stereo next();
    float pan (int motor) const { return positions[motor]; }
    float bankSignal (int bank) const { return motorMix[bank]; }
    float dcoEnvelope (int slot) const { return slots[slot].dco.ampEnv.value; }
    float dcoHz (int slot) const { return slots[slot].dco.hz; }
    float lfoValue (int index) const { return lfos[index].output; }
    // Bank-major display order: pairs (0,4), (1,5), (2,6), (3,7).
    RotorState rotor (int index) const { return slots[index % 4].motors[index / 4].rotor; }
    float frequency (int layer, int slot) const { return rotor (layer * 4 + slot).hz(); }

private:
    struct Slot
    {
        std::array<Motor, 2> motors;
        Dco dco;
        int channel = 0, note = -1;
        uint64_t age = 0;
        bool held = false, gated = false;
        float pitch = 0, velocity = 0, gain = 0;
        bool sounding() const;
    };
    struct Key
    {
        uint64_t age = 0; // Nonzero while held or sustained.
        int presses = 0;
        float velocity = 0;
    };
    std::array<std::array<Key, 128>, 16> keys {};
    int nextSlot = 0;
    void trigger (Slot&, int channel, int note);
    void playUnison (int channel, int note);
    void restoreKeys();
    void release (Slot&);
    std::array<Slot, 4> slots {};
    std::array<float, 17> bends {};
    std::array<bool, 17> pedals {};
    uint64_t serial = 0;
    Patch current, goal;
    std::array<Lfo, 3> lfos {};
    std::array<float, sizeof (targets) / sizeof (Target)> offsets {};
    std::array<float, 8> orbit {}, positions {};
    std::array<FuzzBus, 2> fuzzBuses {};
    Stereo dc;
    std::array<Chassis, 2> chassis;
    std::array<std::array<MagneticCore, 2>, 2> cores;
    std::array<AnalogDistortion, 2> saturation;
    std::array<float, 2> motorMix {};
    float rate = 48000, smoothing = 0, modSmoothing = 0, dcRate = 0;
    void modulate (std::array<Bank, 3>&, float& cross);
};
}
