#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace motor
{
struct Pattern
{
    struct Step { bool active = true, tie = false; int repeats = 1, pitch = 0; };
    std::array<Step, 8> steps {};
    bool enabled = false;
    int mode = 0, division = 6, octaves = 1;
    float gate = .7f, tempo = 120;
    double beats() const
    {
        constexpr double lengths[] { 1, 1.5, 2./3, .5, .75, 1./3, .25, .375, 1./6, .125, .1875, 1./12 };
        return lengths[division];
    }
};

struct Transport
{
    double bpm = 0, ppq = 0;
    bool playing = false, hasPosition = false;
};

// Keys are sorted once on input. No MIDI allocation or event queue is needed
// between substeps. Both live and clocked notes use the same Engine allocator.
class Sequencer
{
    struct Key { int channel = 0, note = 0, count = 0; float velocity = 0; };
    std::array<Key, 16 * 128> keys {};
    std::array<bool, 17> pedals {};
    int size = 0, cursor = 0, index = -1, repeat = 0;
    bool running = false, continuing = false, synced = false;
    double initialFraction = 0;
    Key playing {}, selected {};
    Pattern pattern;
    Pattern::Step step;
    double phase = 0, increment = 0, grid = 0, delta = 0;
    uint32_t random = 0x18557abe;

    template<class Synth> void release (Synth& engine)
    {
        if (playing.channel) engine.noteOff (playing.channel, playing.note);
        playing = {};
    }
    template<class Synth> void stop (Synth& engine)
    {
        release (engine);
        index = -1;
        cursor = 0;
        phase = 0;
        step = {};
    }
    void erase (int i)
    {
        for (++i; i < size; ++i) keys[i - 1] = keys[i];
        --size;
    }
    Key choose()
    {
        const int notes = size * pattern.octaves;
        int pos = cursor % notes;
        if (pattern.mode == 1) pos = notes - 1 - pos;
        if (pattern.mode == 2 && notes > 1)
        {
            const int cycle = 2 * (notes - 1);
            pos = cursor % cycle;
            if (pos >= notes) pos = cycle - pos;
        }
        if (pattern.mode == 3)
        {
            random ^= random << 13; random ^= random >> 17; random ^= random << 5;
            pos = int (random % unsigned (notes));
        }
        if (pattern.mode == 4) pos = size * (cursor / 8 % pattern.octaves);
        Key result = keys[pos % size];
        result.note += 12 * (pos / size) + (pattern.mode == 4 ? step.pitch : 0);
        result.note = std::clamp (result.note, 0, 127);
        ++cursor;
        return result;
    }
public:
    int currentStep() const { return index; }

    template<class Synth> void begin (Synth& engine, const Pattern& next, double rate, Transport host)
    {
        if (next.enabled != pattern.enabled)
        {
            stop (engine);
            if (next.enabled)
            {
                for (int c = 1; c <= 16; ++c) engine.allOff (c, false);
            }
            else
            {
                for (int c = 1; c <= 16; ++c) engine.pedal (c, pedals[c]);
                for (int i = 0; i < size; ++i)
                {
                    const auto& k = keys[i];
                    for (int j = 0; j < std::max (1, k.count); ++j)
                        engine.noteOn (k.channel, k.note, k.velocity);
                    if (! k.count) engine.noteOff (k.channel, k.note);
                }
            }
        }
        const bool seek = host.playing && host.hasPosition && synced
                       && std::abs (host.ppq - grid) > std::max (delta * 2, 1.e-5);
        if (next.enabled && (seek || host.playing != running || next.mode != pattern.mode
                             || (host.playing && next.division != pattern.division)))
        {
            stop (engine);
            if (! host.playing && running) { size = 0; pedals = {}; }
        }
        pattern = next;
        running = host.playing;
        synced = running && host.hasPosition;
        if (synced) grid = host.ppq;
        const double bpm = host.bpm > 0 && std::isfinite (host.bpm) ? host.bpm : pattern.tempo;
        delta = std::clamp (bpm, 1., 1000.) / (60 * rate);
        increment = delta / pattern.beats();
    }

    template<class Synth> void note (Synth& engine, int channel, int pitch, float velocity)
    {
        int i = 0;
        while (i < size && (keys[i].note < pitch || (keys[i].note == pitch && keys[i].channel < channel))) ++i;
        const bool found = i < size && keys[i].channel == channel && keys[i].note == pitch;
        if (velocity > 0)
        {
            if (! found)
            {
                for (int j = size++; j > i; --j) keys[j] = keys[j - 1];
                keys[i] = { channel, pitch, 0, velocity };
            }
            ++keys[i].count;
            keys[i].velocity = velocity;
            if (! pattern.enabled) engine.noteOn (channel, pitch, velocity);
        }
        else
        {
            if (found && keys[i].count > 0 && --keys[i].count == 0 && ! pedals[channel]) erase (i);
            if (! pattern.enabled) engine.noteOff (channel, pitch);
        }
    }
    template<class Synth> void pedal (Synth& engine, int channel, bool down)
    {
        pedals[channel] = down;
        if (! down)
            for (int i = size; --i >= 0;)
                if (keys[i].channel == channel && ! keys[i].count) erase (i);
        if (! pattern.enabled) engine.pedal (channel, down);
    }
    template<class Synth> void allOff (Synth& engine, int channel, bool immediate)
    {
        pedals[channel] = false;
        for (int i = size; --i >= 0;)
            if (keys[i].channel == channel) erase (i);
        if (playing.channel == channel || ! size) stop (engine);
        engine.allOff (channel, immediate);
    }

    template<class Synth> void tick (Synth& engine)
    {
        if (synced) grid += delta;
        if (! pattern.enabled) return;
        if (! size)
        {
            if (index >= 0) stop (engine);
            return;
        }
        if (index < 0 || phase >= 1 - 1.e-9)
        {
            if (index < 0)
            {
                // Start immediately, then line up the next step with the host grid.
                const double beat = synced ? (grid - delta) / pattern.beats() : 0;
                phase = beat - std::floor (beat + 1.e-9);
            }
            else phase -= 1;
            index = (index + 1) % 8;
            continuing = playing.channel && step.tie && pattern.steps[index].active;
            step = pattern.steps[index];
            if (! continuing) release (engine);
            if (step.active && ! continuing) selected = choose();
            else if (pattern.mode == 4) ++cursor;
            repeat = -1;
            if (continuing) step.repeats = 1;
            const double offset = std::max (0., phase * step.repeats);
            initialFraction = offset - std::floor (offset);
        }
        if (step.active)
        {
            const double sub = std::max (0., phase * step.repeats);
            const int current = int (sub + 1.e-9);
            if (current != repeat)
            {
                if (repeat >= 0) initialFraction = 0;
                repeat = current;
                if (! continuing)
                {
                    release (engine);
                    playing = selected;
                    engine.noteOn (playing.channel, playing.note, playing.velocity);
                }
            }
            const bool link = step.tie && repeat == step.repeats - 1 && pattern.steps[(index + 1) % 8].active;
            // An off-grid first strike uses the remaining fraction of this
            // subdivision so the gate cannot have expired before the hit.
            const double gateEnd = initialFraction + pattern.gate * (1 - initialFraction);
            if (! link && sub - repeat >= gateEnd - 1.e-9) release (engine);
        }
        phase += increment;
    }
};
}
