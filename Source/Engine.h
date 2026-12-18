#pragma once
#include <array>
#include <cstdint>

namespace motor
{
enum Param
{
    wave, accel, brake, tune, level, mode, drive, cutoff, resonance, depth,
    filterA, filterD, filterS, filterR, ampA, ampD, ampS, ampR, count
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
    { "ampR", "Amp release", "ms", 1, 8000, 350, 210 }
}};
inline constexpr Spec crossSpec { "cross", "Cross-Mod", "%", 0, 100, 50, 0 };
inline constexpr Spec masterSpec { "master", "Master", "dB", -60, 6, -12, -6 };

using Bank = std::array<float, count>;
struct Patch
{
    Patch();
    std::array<Bank, 2> banks {};
    float cross = crossSpec.initial, master = masterSpec.initial;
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

struct Motor
{
    double phase = 0;
    float speed = 0, hz = 0, drift = 0, driftGoal = 0;
    uint32_t seed = 1;
    int countdown = 0;
    Filter filter;
    Envelope ampEnv, filterEnv;
    float tick (float target, const Bank&, float up, float down, float gain, float sampleRate);
};

class Engine
{
public:
    void prepare (float sampleRate, const Patch&);
    void setPatch (const Patch& p) { goal = p; }
    void noteOn (int channel, int note, float velocity);
    void noteOff (int channel, int note);
    void pedal (int channel, bool down);
    void bend (int channel, int wheel);
    void allOff (int channel, bool immediate);
    float next();
    float frequency (int layer, int slot) const { return slots[slot].motors[layer].hz; }

private:
    struct Slot
    {
        std::array<Motor, 2> motors;
        int channel = 0, note = -1;
        uint64_t age = 0;
        bool held = false, gated = false;
        float pitch = 0, velocity = 0, gain = 0;
        bool sounding() const;
    };
    void release (Slot&);
    std::array<Slot, 4> slots {};
    std::array<float, 17> bends {};
    std::array<bool, 17> pedals {};
    uint64_t serial = 0;
    Patch current, goal;
    float rate = 48000, smoothing = 0, dc = 0, dcRate = 0;
};
}
