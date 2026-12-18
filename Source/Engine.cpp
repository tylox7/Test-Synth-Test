#include "Engine.h"
#include <algorithm>
#include <cmath>

namespace motor
{
namespace
{
constexpr float pi = 3.14159265359f;

float coefficient (float ms, float rate)
{
    return -std::expm1 (-4605.17019f / (ms * rate)); // 99% of a step in ms
}

float randomBipolar (uint32_t& seed)
{
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return float (seed & 65535u) / 32767.5f - 1;
}

float blep (float p, float dt)
{
    if (p < dt) { const float t = p / dt - 1; return -t * t; }
    if (p > 1 - dt) { const float t = (p - 1) / dt + 1; return t * t; }
    return 0;
}

float oscillator (int shape, float phase, float dt)
{
    if (shape == 1)
        return 2 * phase - 1 - blep (phase, dt);
    if (shape == 2)
    {
        const float other = phase < 0.5f ? phase + 0.5f : phase - 0.5f;
        return 0.78f * ((phase < 0.5f ? 1.f : -1.f) + blep (phase, dt) - blep (other, dt));
    }

    const float angle = 2 * pi * phase;
    const float fundamental = std::sin (angle);
    if (shape == 0) return fundamental;

    // Inductive pickup. The last three partials model the commutator and sidebands.
    // Recursively generate sin(n*x), fading each partial out before Nyquist.
    constexpr float partials[] { .31f, .38f, -.14f, .18f, .09f, -.11f,
                                  .04f, .055f, 0, .023f, .065f, -.025f };
    const float twiceCos = 2 * std::cos (angle);
    float sum = fundamental, prev = 0, now = fundamental;
    for (int n = 2; n <= 13 && n * dt < .49f; ++n)
    {
        const float next = twiceCos * now - prev;
        sum += partials[n - 2] * next * std::min (1.f, (.49f - n * dt) * 12.5f);
        prev = now;
        now = next;
    }
    return .68f * sum;
}
}

Patch::Patch()
{
    for (auto& bank : banks)
        for (int i = 0; i < count; ++i)
            bank[i] = specs[i].initial;
    banks[1][wave] = 1;
    banks[1][tune] = -12;
    banks[1][accel] = 56;
    banks[1][cutoff] = 1800;
    banks[digital][wave] = 0;
    banks[digital][level] = 35;
    banks[digital][cutoff] = 6000;
    banks[digital][drive] = 0;
}

void Envelope::start() { stage = attack; } // retrigger from the present level
void Envelope::stop (float samples)
{
    if (stage == idle || stage == release) return;
    step = value / std::max (1.f, samples);
    stage = release;
}

float Envelope::tick (const float* p, float samplesPerMs)
{
    const float hold = .01f * p[2];
    switch (stage)
    {
        case idle: break;
        case attack:
            value += 1 / (p[0] * samplesPerMs);
            if (value >= 1)
            {
                value = 1;
                step = (1 - hold) / (p[1] * samplesPerMs);
                stage = decay;
            }
            break;
        case decay:
            value -= step;
            if (value <= hold || step == 0) { value = hold; stage = sustain; }
            break;
        case sustain: value = hold; break;
        case release:
            value -= step;
            if (value <= 0) { value = 0; stage = idle; }
            break;
    }
    return value;
}

float Filter::Stage::process (float x, float g, float k, int type)
{
    // TPT state-variable filter. Solve the feedback loop for this sample.
    const float band = (s1 + g * (x - s2)) / (1 + g * (g + k));
    const float low = s2 + g * band;
    s1 = 2 * band - s1;
    s2 = 2 * low - s2;
    switch (type)
    {
        case 1: return k * band;
        case 2: return x - k * band - low;
        case 3: return x - 2 * k * band;
        default: return low;
    }
}

float Filter::process (float x, float fc, float res, int type)
{
    const float g = std::tan (pi * std::min (.45f, fc));
    const float k = 1.41421356f - 1.22f * res;
    const float y = a.process (x, g, k, type);
    // Keep the second stage warm, even when the selected output uses one pole pair.
    const float lp4 = b.process (y, g, 1.41421356f, 0);
    return type == 0 ? lp4 : y;
}

void Motor::advanceRotation (float targetHz, float up, float down, float driftScale, float rate)
{
    // One simulated revolution per oscillator period. Brake independently of the VCA.
    const float target = targetHz * 60;
    currentRPM += (target - currentRPM) * (target > currentRPM ? up : down);
    if (target == 0 && currentRPM < .6f) currentRPM = 0;
    if (--countdown <= 0)
    {
        driftGoal = randomBipolar (seed) * .0014f;
        countdown = int (rate * (.04f + float (seed >> 16) * .000001f));
    }
    drift += (driftGoal - drift) * (45.f / rate);
    rotor.rpm = currentRPM * (1 + drift * driftScale);
    const float hz = rotor.hz();
    phase += hz / rate;
    if (phase >= 1) phase -= 1;

    // A bounded visual speed avoids aliasing fast audio cycles at display rates.
    // Integrating here keeps motion independent of UI stalls and editor lifetime.
    displayTurns += (4.0 * hz / (400.0 + hz)) / rate;
    if (displayTurns >= 1) displayTurns -= 1;
    rotor.turns = float (displayTurns);
}

float Motor::tick (float target, const Bank& p, float up, float down, float gain, float rate)
{
    advanceRotation (target, up, down, p[driftAmount] * .01f, rate);
    if (ampEnv.stage == Envelope::idle) return 0;
    const float hz = rotor.hz();
    const float raw = oscillator (int (p[wave]), float (phase), hz / rate) * std::min (1.f, hz / 12);
    return process (raw, p, gain, rate);
}

void VoicePath::start()
{
    ampEnv.start();
    filterEnv.start();
}

void VoicePath::stop (const Bank& p, float rate)
{
    ampEnv.stop (p[ampR] * rate * .001f);
    filterEnv.stop (p[filterR] * rate * .001f);
}

float VoicePath::process (float raw, const Bank& p, float gain, float rate)
{
    const float amp = ampEnv.tick (&p[ampA], .001f * rate);
    const float env = filterEnv.tick (&p[filterA], .001f * rate);
    if (ampEnv.stage == Envelope::idle) { filter = {}; filterEnv = {}; return 0; }
    const float fc = p[cutoff] * std::exp2 (env * p[depth]);
    return amp * filter.process (std::tanh (gain * raw), std::max (12.f, fc) / rate,
                                 p[resonance] * .01f, int (p[mode]));
}

float Dco::tick (float frequency, const Bank& p, float gain, float rate)
{
    hz = frequency;
    const float dt = .5f * hz / rate;
    const float mix = p[noise] * .01f, shapeMix = p[fold] * .01f;
    // Run the oscillator and sine folder at 2x. Decimate with a three-tap FIR.
    auto subSample = [&]
    {
        phase += dt;
        if (phase >= 1) phase -= 1;
        const float t = float (phase);
        const float tone = p[wave] == 3 ? 1 - 4 * std::abs (t - .5f)
                                       : oscillator (int (p[wave]), t, dt);
        const float input = tone + mix * (randomBipolar (seed) - tone);
        return input + shapeMix * (std::sin ((1 + 5 * shapeMix) * input) - input);
    };
    const float first = subSample();
    const float second = subSample();
    const float sample = .25f * (previous + 2 * first + second);
    previous = second;
    const float result = process (sample, p, gain, rate);
    if (ampEnv.stage == Envelope::idle) { hz = 0; previous = 0; }
    return result;
}

float Lfo::tick (const LfoSettings& p, float rate)
{
    phase += p[speedHz] / rate;
    if (phase >= 1) { phase -= 1; held = randomBipolar (seed); }
    const float t = float (phase);
    switch (int (p[shape]))
    {
        case 1: output = 1 - 4 * std::abs (t - .5f); break;
        case 2: output = 2 * t - 1; break;
        case 3: output = t < .5f ? 1.f : -1.f; break;
        case 4: output = held; break;
        default: output = std::sin (2 * pi * t); break;
    }
    return output * p[amount] * .01f;
}

void Engine::prepare (float sampleRate, const Patch& p)
{
    rate = sampleRate;
    current = goal = p;
    smoothing = coefficient (15, rate);
    dcRate = -std::expm1 (-2 * pi * 6 / rate);
    dc = {};
    modSmoothing = coefficient (2, rate);
    offsets = {};
    lfos = {};
    slots = {};
    keys = {};
    nextSlot = 0;
    bends.fill (1);
    pedals.fill (false);
    serial = 0;
    uint32_t seed = 0x6458a9c3u;
    for (auto& slot : slots)
        for (auto& m : slot.motors)
            m.seed = (seed += 0x9e3779b9u);
    for (auto& slot : slots) slot.dco.seed = (seed += 0x9e3779b9u);
    for (auto& lfo : lfos)
    {
        lfo.seed = (seed += 0x9e3779b9u);
        lfo.held = randomBipolar (lfo.seed);
    }
}

bool Engine::Slot::sounding() const
{
    return dco.ampEnv.stage != Envelope::idle || motors[0].ampEnv.stage != Envelope::idle || motors[1].ampEnv.stage != Envelope::idle;
}

void Engine::setPatch (const Patch& p)
{
    goal = p;
    if (p.unison == current.unison) return;
    current.unison = p.unison;
    // Revoice keys on a live mode change without resetting any motor.
    for (auto& slot : slots)
        if (slot.gated) release (slot);
    nextSlot = 0;
    restoreKeys();
}

void Engine::trigger (Slot& slot, int channel, int note)
{
    const auto& key = keys[channel - 1][note];
    slot.channel = channel;
    slot.note = note;
    slot.held = key.presses > 0;
    slot.gated = true;
    slot.age = key.age;
    // Attenuate a four-way stack while leaving release tails at their current gain.
    slot.velocity = key.velocity * (current.unison ? .5f : 1.f);
    if (! slot.sounding()) slot.gain = slot.velocity;
    slot.pitch = 440 * std::exp2 ((note - 69) / 12.f);
    for (auto& m : slot.motors) m.start();
    slot.dco.start();
}

void Engine::playUnison (int channel, int note)
{
    for (auto& slot : slots) trigger (slot, channel, note);
}

void Engine::restoreKeys()
{
    // Only needed on mode changes and unison fallback. Take the four newest
    // distinct keys without allocating memory or replaying MIDI events.
    struct Note { int channel, note; uint64_t age; };
    std::array<Note, 4> recent {};
    for (int c = 0; c < 16; ++c)
        for (int n = 0; n < 128; ++n)
        {
            Note candidate { c + 1, n, keys[c][n].age };
            if (candidate.age == 0) continue;
            for (auto& key : recent)
                if (candidate.age > key.age) std::swap (candidate, key);
        }
    if (current.unison)
    {
        if (recent[0].age != 0) playUnison (recent[0].channel, recent[0].note);
        return;
    }
    for (int i = 3; i >= 0; --i)
        if (recent[i].age != 0)
        {
            trigger (slots[nextSlot], recent[i].channel, recent[i].note);
            nextSlot = (nextSlot + 1) % 4;
        }
}

void Engine::noteOn (int channel, int note, float velocity)
{
    auto& key = keys[channel - 1][note];
    key.age = ++serial;
    key.velocity = velocity;
    ++key.presses;
    if (current.unison) return playUnison (channel, note);

    // Scan from the rotating cursor, including for repeated notes. If every
    // slot is gated, steal at the cursor and advance just as on a free hit.
    int chosen = nextSlot;
    for (int offset = 0; offset < 4; ++offset)
    {
        const int index = (nextSlot + offset) % 4;
        if (! slots[index].gated) { chosen = index; break; }
    }
    trigger (slots[chosen], channel, note);
    nextSlot = (chosen + 1) % 4;
}

void Engine::release (Slot& s)
{
    s.held = s.gated = false;
    for (int i = 0; i < 2; ++i)
        s.motors[i].stop (current.banks[i], rate);
    s.dco.stop (current.banks[digital], rate);
}

void Engine::noteOff (int channel, int note)
{
    auto& key = keys[channel - 1][note];
    if (key.presses == 0) return;
    --key.presses;
    if (key.presses == 0 && ! pedals[channel]) key.age = 0;
    if (current.unison)
    {
        if (key.presses || ! slots[0].gated || slots[0].channel != channel || slots[0].note != note) return;
        for (auto& slot : slots)
        {
            slot.held = false;
            if (! pedals[channel]) release (slot);
        }
        if (! pedals[channel]) restoreKeys();
        return;
    }

    // Pair overlapping strikes of the same key FIFO. Ignore an older off
    // belonging to a stolen copy instead of cutting a later strike short.
    Slot* oldest = nullptr;
    int held = 0;
    for (auto& slot : slots)
        if (slot.held && slot.channel == channel && slot.note == note)
        {
            ++held;
            if (! oldest || slot.age < oldest->age) oldest = &slot;
        }
    if (oldest && held > key.presses)
    {
        oldest->held = false;
        if (! pedals[channel]) release (*oldest);
    }
}

void Engine::pedal (int channel, bool down)
{
    pedals[channel] = down;
    if (down) return;
    for (auto& key : keys[channel - 1])
        if (key.presses == 0) key.age = 0;
    for (auto& s : slots)
        if (s.channel == channel && s.gated && ! s.held) release (s);
    if (current.unison && ! slots[0].gated) restoreKeys();
}

void Engine::bend (int channel, int wheel)
{
    bends[channel] = std::exp2 ((wheel - 8192) / (8192.f * 6));
}

void Engine::allOff (int channel, bool immediate)
{
    pedals[channel] = false;
    keys[channel - 1] = {};
    for (auto& s : slots)
        if (s.channel == channel)
        {
            if (! immediate) { release (s); continue; }
            for (auto& m : s.motors)
            {
                const auto seed = m.seed;
                m = {};
                m.seed = seed;
            }
            const auto noiseSeed = s.dco.seed;
            s.dco = {};
            s.dco.seed = noiseSeed;
            s.gated = s.held = false;
        }
    if (immediate) dc = {};
    if (current.unison && ! slots[0].gated) restoreKeys();
}

void Engine::modulate (std::array<Bank, 3>& banks, float& cross)
{
    // Sum sources before clamping. Smooth by destination so reassignment also
    // releases the previous destination without changing its stored base value.
    decltype (offsets) sums {};
    for (int i = 0; i < 3; ++i)
    {
        auto& p = current.lfos[i];
        const auto& target = goal.lfos[i];
        for (int j : { speedHz, amount }) p[j] += smoothing * (target[j] - p[j]);
        p[shape] = target[shape];
        const auto index = std::clamp (int (target[destination]), 0, int (sums.size()) - 1);
        sums[index] += lfos[i].tick (p, rate);
    }
    for (size_t i = 1; i < offsets.size(); ++i)
    {
        auto& value = offsets[i];
        value += modSmoothing * (sums[i] - value);
        if (std::abs (value) < 1.e-7f) continue;
        const auto& t = targets[i];
        const float delta = value * t.span;
        if (t.layer < 0) { cross = std::clamp (cross + delta, 0.f, 100.f); continue; }
        auto& parameter = banks[t.layer][t.param];
        if (t.param == cutoff) parameter *= std::exp2 (delta);
        else parameter += delta;
        parameter = std::clamp (parameter, specs[t.param].low, specs[t.param].high);
    }
}

Stereo Engine::next()
{
    auto smooth = [this] (float& x, float y) { x += smoothing * (y - x); };
    smooth (current.cross, goal.cross);
    smooth (current.master, goal.master);
    smooth (current.split, goal.split);
    if (std::abs (current.split - goal.split) < .0001f) current.split = goal.split;
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < count; ++j)
            if (j == wave || j == mode) current.banks[i][j] = goal.banks[i][j];
            else smooth (current.banks[i][j], goal.banks[i][j]);

    auto banks = current.banks;
    float cross = current.cross;
    modulate (banks, cross);
    float sum[3] {}, modulator[4] {};
    for (int i = 0; i < 3; ++i)
    {
        const auto& p = banks[i];
        const float up = i == digital ? 0 : coefficient (p[accel], rate);
        const float down = i == digital ? 0 : coefficient (p[brake], rate);
        const float ratio = std::exp2 (p[tune] / 12);
        // Symmetric cents about the bank tuning, with independent motor drift.
        const float inner = current.unison && i != digital ? std::exp2 (p[detune] / 3600.f) : 1.f;
        const float outer = inner * inner * inner;
        const float spread[] { 1 / outer, 1 / inner, inner, outer };
        const float push = std::exp2 (p[drive] / 6.0206f);
        for (int n = 0; n < 4; ++n)
        {
            auto& s = slots[n];
            if (i == 0) smooth (s.gain, s.velocity);
            const float pitch = std::min (.44f * rate, s.pitch * ratio * spread[n] * bends[s.channel]);
            float value = 0;
            if (i == digital)
            {
                if (s.dco.ampEnv.stage == Envelope::idle) continue;
                value = s.dco.tick (pitch, p, push, rate);
            }
            else
            {
                auto& m = s.motors[i];
                if (! s.gated && m.currentRPM == 0 && m.ampEnv.stage == Envelope::idle) continue;
                value = m.tick (s.gated ? pitch : 0, p, up, down, push, rate);
                if (i == 0) modulator[n] = std::tanh (value);
                else value *= 1 + cross * .01f * modulator[n];
            }
            sum[i] += value * s.gain * p[level] * .01f;
        }
    }

    const float gain = .28f * std::exp2 (current.master / 6.0206f);
    auto render = [&] (float x, float& bias)
    {
        bias += dcRate * (x - bias);
        return std::tanh (gain * (x - bias));
    };
    const float bleed = 1 - current.split;
    return { render (sum[0] + bleed * sum[1] + sum[digital], dc.left),
             render (sum[1] + bleed * sum[0] + sum[digital], dc.right) };
}
}
