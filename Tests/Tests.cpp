#include "Processor.h"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace
{
using namespace motor;

void check (bool ok, const char* what)
{
    if (! ok) throw std::runtime_error (what);
}

double advance (Engine& e, int samples)
{
    double energy = 0;
    while (samples-- > 0)
    {
        const auto frame = e.next();
        const float sample = frame.mono();
        check (std::isfinite (sample) && std::abs (sample) <= 1, "Invalid output sample");
        energy += sample * sample;
    }
    return energy;
}

float calibrated (int i, float hz)
{
    return hz * std::exp2 (MotorTolerances::forIndex (i).staticPitchOffsetCents / 1200);
}

// The bank time is the nominal time to close 99% of a step.
float remaining (float fraction, float multiplier)
{
    return std::pow (.01f, fraction * multiplier);
}

void mechanics()
{
    for (int rate : { 44100, 48000, 96000 })
    {
        Patch p;
        p.crosstalkAmount = 0;
        p.banks[0][driftAmount] = p.banks[1][driftAmount] = 0;
        const auto t = MotorTolerances::forIndex (0);
        const float a = calibrated (0, 440);
        p.banks[0][accel] = 100;
        p.banks[0][brake] = 400;
        Engine e;
        e.prepare (float (rate), p);
        e.noteOn (1, 69, 1);
        advance (e, rate / 20);
        check (std::abs (e.frequency (0, 0) - a * (1 - remaining (.5f, t.accelMultiplier))) < .01f, "Spin-up rate");
        advance (e, rate);
        check (std::abs (e.frequency (1, 0) - calibrated (4, 220)) < .01f, "Independent tuning");
        e.pedal (1, true);
        e.noteOff (1, 69);
        advance (e, rate / 10);
        check (std::abs (e.frequency (0, 0) - a) < .01f, "Sustain pedal");
        e.pedal (1, false);
        advance (e, rate / 5);
        check (std::abs (e.frequency (0, 0) - a * remaining (.5f, t.brakeMultiplier)) < .01f, "Brake rate");
        advance (e, rate);
        check (advance (e, 500) < 1e-10, "Release tail");
        for (int j = 0; j < 4; ++j) e.noteOn (1, 69 + j, 1);
        advance (e, rate / 2);
        for (int i = 0; i < 2; ++i)
            for (int j = 0; j < 4; ++j)
                check (e.frequency (i, j) > 210, "Inactive motor in chord");
        e.noteOn (1, 57, 1);
        advance (e, rate / 5);
        const auto b = remaining (.5f, MotorTolerances::forIndex (1).brakeMultiplier);
        check (std::abs (e.frequency (0, 1) - calibrated (1, 220 * (1 + b))) < .01f, "Steal preserves downward inertia");
        e.allOff (1, true);
        check (advance (e, 100) == 0, "All sound off");
    }
}

void profiles()
{
    using T = MotorTolerances;
    auto verify = [] (float T::*field, float lo, float hi)
    {
        for (int i = 0; i < 8; ++i)
        {
            const float value = T::forIndex (i).*field;
            check (value >= lo && value <= hi, "Tolerance out of bounds");
            Motor m;
            m.prepare (i, 96000);
            check (m.tolerances.*field == value, "Sample rate changed calibration");
            for (int j = 0; j < i; ++j)
                check (value != T::forIndex (j).*field, "Duplicate motor calibration");
        }
    };
    verify (&T::accelMultiplier, .90f, 1.12f);
    verify (&T::brakeMultiplier, .88f, 1.14f);
    verify (&T::staticPitchOffsetCents, -4.5f, 4.5f);
    verify (&T::discEccentricityPhase, 0, 6.283186f);
    verify (&T::eccentricityAmount, .0008f, .0022f);
    verify (&T::coilHarmonicSkew, -.08f, .08f);
    verify (&T::squareDuty, .485f, .515f);
    verify (&T::gainTrimDb, -.6f, .6f);

    Patch p;
    p.crosstalkAmount = 0;
    p.unison = true;
    for (auto& bank : p.banks)
    {
        bank[tune] = bank[detune] = bank[driftAmount] = 0;
        bank[accel] = bank[brake] = 500;
    }
    Engine e;
    e.prepare (48000, p);
    for (int pass = 0; pass < 2; ++pass)
    {
        e.noteOn (1, 69, 1);
        advance (e, 4800);
        std::array<float, 8> turns {};
        for (int i = 0; i < 8; ++i)
        {
            const float rise = 1 - remaining (.2f, T::forIndex (i).accelMultiplier);
            check (std::abs (e.rotor (i).hz() - calibrated (i, 440) * rise) < .01f, "Unison spin-up");
            turns[i] = e.rotor (i).turns;
        }
        const auto range = std::minmax_element (turns.begin(), turns.end());
        // The new strobe integrates bounded relative error, not absolute RPM.
        check (*range.second - *range.first > .001f, "Strobes lack timing spread");
        e.noteOff (1, 69);
        advance (e, 4800);
        for (int i = 0; i < 8; ++i)
        {
            const auto t = T::forIndex (i);
            const float hz = calibrated (i, 440) * (1 - remaining (.2f, t.accelMultiplier));
            check (std::abs (e.rotor (i).hz() - hz * remaining (.2f, t.brakeMultiplier)) < .01f,
                   "Unison coast-down");
        }
        e.allOff (1, true);
    }
}

void couplingAndStrobe()
{
    // A disc selector changes the direct signal, never the underlying coil.
    Patch optical;
    auto& bank = optical.banks[0];
    Motor disc, inductive;
    disc.prepare (0, 48000);
    inductive.prepare (0, 48000);
    float difference = 0;
    for (int n = 0; n < 1000; ++n)
    {
        bank[wave] = 1;
        const auto saw = disc.generate (440, bank, 48000);
        bank[wave] = 3;
        const auto m = inductive.generate (440, bank, 48000);
        check (saw.coil == m.selected, "Optical pickup lost raw M signal");
        difference += std::abs (saw.selected - saw.coil);
    }
    check (difference > 1, "Disc selection ignored");

    for (int src = 0; src < 4; ++src)
    {
        Pickups pickups {};
        pickups[src] = { -.75f, 1 };
        for (int dst = 0; dst < 4; ++dst)
            for (float amount : { 0.f, .25f, .5f, 1.f })
            {
                const float expected = src == dst ? -.75f : std::abs (src - dst) == 1 ? .25f * amount : 0;
                check (std::abs (coupledInput (pickups, dst, amount) - expected) < 1.e-6f,
                       "Adjacent coils, direction or Crosstalk scaling");
            }
    }
    for (int rate : { 44100, 48000, 96000 })
    {
        auto responseAt = [rate] (double hz)
        {
            Chassis body;
            body.prepare (float (rate));
            double energy = 0;
            for (int n = 0; n < rate; ++n)
            {
                const auto y = body.tick (0, float (std::sin (6.283185307179586 * hz * n / rate)));
                check (body.tick (1, 0) == 0, "Chassis stereo isolation");
                if (n >= rate / 2) energy += y * y;
            }
            return std::sqrt (4 * energy / rate);
        };
        check (responseAt (85) > .95 && responseAt (165) > .7 && responseAt (120) < .4
               && responseAt (40) < .35 && responseAt (330) < .35, "Dual chassis resonances");
    }
    Patch p;
    p.unison = true;
    Engine e;
    e.prepare (48000, p);
    e.noteOn (1, 69, 1);
    advance (e, 12000);
    std::array<RotorState, 8> locked;
    for (int i = 0; i < 8; ++i) locked[i] = e.rotor (i);
    advance (e, 12000);
    for (int i = 0; i < 8; ++i)
        check (locked[i].turns == e.rotor (i).turns && locked[i].rpm != e.rotor (i).rpm,
               "Strobe must lock despite pickup drift");
    e.noteOn (1, 57, 1);
    advance (e, 1200);
    for (int i = 0; i < 8; ++i)
        check (locked[i].turns != e.rotor (i).turns, "Strobe failed to follow pitch change");
}

void mechanicalEffects()
{
    check (Chassis::limit (1, 0) == 0 && Chassis::limit (1, 1) > Chassis::limit (1, .35f)
           && std::abs (Chassis::limit (-1000, 1)) <= .8f, "Chassis mute, gain and soft limit");

    for (float rate : { 44100.f, 48000.f, 96000.f })
    {
        AnalogDistortion stage;
        stage.prepare (rate);
        double power = 0, second = 0, third = 0;
        for (int n = 0; n < int (rate); ++n)
        {
            const double phase = 6.283185307179586 * 440 * n / rate;
            const float dry = .5f * float (std::sin (phase));
            const float wet = stage.process ({ dry, dry }, 1).left;
            if (n < int (rate / 2)) continue;
            power += wet * wet;
            second += wet * std::cos (2 * phase);
            third += wet * std::sin (3 * phase);
        }
        check (std::abs (10 * std::log10 (power * 16 / rate)) < .5, "Distortion RMS compensation");
        check (std::abs (second) > .002 * rate && std::abs (third) > .005 * rate, "Missing harmonics");
        check (stage.process ({ .25f, 0 }, 0).left == .25f && stage.process ({}, 1).left == 0, "Dry bypass or stale tail");
    }

    // Use two adjacent motors at zero Drift. Vary one effect at a time.
    Patch base;
    base.split = base.motorStereoWidth = 1;
    base.banks[0][driftAmount] = base.banks[1][driftAmount] = 0;
    base.chassisResonance = base.crosstalkAmount = 0;
    for (int effect = 0; effect < 4; ++effect)
    {
        Engine dry, wet;
        auto patch = base;
        if (effect < 2) patch.distortion[effect] = 1;
        if (effect == 2) patch.crosstalkAmount = 1;
        if (effect == 3) patch.chassisResonance = 1;
        dry.prepare (48000, base);
        wet.prepare (48000, patch);
        for (auto* e : { &dry, &wet })
            for (int note : { 62, 69 }) e->noteOn (1, note, .8f);
        double left = 0, right = 0;
        for (int n = 0; n < 12000; ++n)
        {
            const auto a = dry.next(), b = wet.next();
            left += std::abs (a.left - b.left);
            right += std::abs (a.right - b.right);
        }
        check (effect == 1 ? left == 0 : left > .01, "Voice 1 effect isolation");
        check (effect == 0 ? right == 0 : right > .01, "Voice 2 effect isolation");
        wet.allOff (1, true);
        check (wet.next().mono() == 0, "Panic must clear effect tails");
    }
}

void modulation()
{
    Patch p;
    auto& bank = p.banks[0];
    bank[accel] = bank[brake] = 1;
    Motor low, high, copy;
    low.prepare (5, 48000);
    high.prepare (5, 48000);
    copy.prepare (5, 48000);
    double lowPower = 0, highPower = 0, change = 0;
    for (int n = 0; n < 48000; ++n)
    {
        const float prev = low.flutter;
        const auto& t = low.tolerances;
        const double angle = 6.283185307179586 * low.rotorPhase + t.discEccentricityPhase;
        const float pitch = n < 24000 ? 55.f : 110.f;
        low.advanceRotation (pitch, bank, 48000);
        copy.advanceRotation (pitch, bank, 48000);
        high.advanceRotation (1760, bank, 48000);
        check (std::abs (low.wobble - t.eccentricityAmount * std::sin (angle)) < 1.e-8,
               "Disc wobble failed to follow the shaft");
        check (low.rotor.rpm == copy.rotor.rpm && low.rotor.turns == copy.rotor.turns,
               "Non-reproducible motor sequence");
        lowPower += low.flutter * low.flutter;
        highPower += high.flutter * high.flutter;
        change += (low.flutter - prev) * (low.flutter - prev);
    }
    check (lowPower > 1.e-5 && change < .1 * lowPower && highPower > 1.4 * lowPower,
           "Flutter smoothing or RPM scaling");
    bank[driftAmount] = 0;
    for (int n = 0; n < 1000; ++n)
    {
        low.advanceRotation (110, bank, 48000);
        check (low.wobble == 0 && std::abs (low.rotor.hz() - calibrated (5, 110)) < .001f,
               "Zero Drift must leave just the static calibration");
    }
}

double response (int type, float testHz)
{
    Filter f;
    double energy = 0;
    for (int n = 0; n < 48000; ++n)
    {
        float sample = f.process (std::sin (6.283185307179586f * n * testHz / 48000.f),
                                  1000.f / 48000, 0, type);
        if (n >= 24000) energy += sample * sample;
    }
    return std::sqrt (energy / 12000);
}

void pickup()
{
    Patch p;
    auto& bank = p.banks[0];
    bank[driftAmount] = 0;
    for (int shape = 0; shape < 4; ++shape)
    {
        bank[wave] = float (shape);
        Motor motor;
        motor.prepare (3, 48000);
        motor.start();
        auto neutral = motor;
        neutral.tolerances.squareDuty = .5f;
        neutral.tolerances.coilHarmonicSkew = 0;
        auto unity = motor;
        unity.gainTrim = 1;
        auto sample = [&] (Motor& m)
        {
            return m.filterPickup (m.generate (220, bank, 48000).selected, bank, 1, 48000);
        };
        double diff = 0;
        for (int n = 0; n < 4800; ++n)
        {
            const float x = sample (motor);
            diff += std::abs (x - sample (neutral));
            check (std::abs (x - sample (unity) *
                   std::pow (10.f, motor.tolerances.gainTrimDb / 20)) < 1.e-6f, "Motor gain trim");
        }
        check (shape < 2 ? diff == 0 : diff > 1, "Pickup bias and optical duty cycle");
    }
}

void sound()
{
    check (response (0, 4000) < .005 && response (0, 100) > .99, "24 dB low-pass");
    check (response (1, 1000) > .99 && response (1, 100) < .16, "Band-pass");
    check (response (2, 100) < .011 && response (2, 8000) > .99, "High-pass");
    for (float hz : { 100.f, 1000.f, 8000.f })
        check (std::abs (response (3, hz) - 1) < .001, "All-pass gain");

    for (int shape = 0; shape < 4; ++shape)
        for (int filter = 0; filter < 4; ++filter)
        {
            Patch p;
            for (auto& b : p.banks)
            {
                b[wave] = float (shape);
                b[mode] = float (filter);
                b[drive] = 30;
                b[resonance] = 100;
                b[cutoff] = 20000;
                b[depth] = -6;
            }
            Engine e;
            e.prepare (44100, p);
            for (int note : { 21, 48, 91, 120 }) e.noteOn (1, note, .9f);
            check (advance (e, 22050) > 1, "Silent waveform or filter");
        }

    Patch patch;
    patch.banks[0][level] = 0;
    Engine dry, wet;
    dry.prepare (48000, patch);
    patch.cross = 100;
    wet.prepare (48000, patch);
    for (auto* e : { &dry, &wet }) e->noteOn (1, 60, 1);
    double difference = 0;
    for (int i = 0; i < 24000; ++i) difference += std::abs (dry.next().right - wet.next().right);
    check (difference > 20, "Voice 1 pre-fader AM");
}

void motorStereo()
{
    Patch patch;
    check (patch.motorStereoWidth == .75f && patch.split == 0, "Default stereo route");
    for (int i = 0; i < 8; ++i)
    {
        const auto gain = panGains (patch.motorPan[i], patch.motorStereoWidth);
        check (patch.motorPan[i] == -patch.motorPan[(i + 4) % 8]
               && std::abs (gain.left * gain.left + gain.right * gain.right - 1) < 1.e-6f, "Balanced equal power");
        for (float width : { 0.f, 1.f })
            for (float pan : { -1.f, 1.f })
            {
                auto p = patch;
                p.motorPan[i] = pan;
                p.motorStereoWidth = width;
                p.banks[1 - i / 4][level] = p.banks[digital][level] = 0;
                p.chassisResonance = p.distortion[i / 4] = 1;
                Engine e;
                e.prepare (48000, p);
                for (int n = 0; n < i % 4; ++n)
                {
                    e.noteOn (1, 50, 1);
                    e.allOff (1, true);
                }
                e.noteOn (1, 69, 1);
                double total = 0;
                for (int n = 0; n < 2400; ++n)
                {
                    const auto frame = e.next();
                    total += std::abs (frame.mono());
                    check (width == 0 ? frame.left == frame.right : (pan < 0 ? frame.right : frame.left) == 0,
                           "Motor pan and chassis isolation");
                }
                check (total > 1, "Silent motor");
            }
    }

    patch.banks[0][driftAmount] = 0;
    auto pitch = [&] (float coupling, int neighbour)
    {
        patch.crosstalkAmount = coupling;
        Engine e;
        e.prepare (48000, patch);
        e.noteOn (1, 69, 1);
        e.noteOn (1, neighbour, 1);
        advance (e, 24000);
        return e.frequency (0, 0);
    };
    const float base = pitch (0, 57);
    check (pitch (1, 57) < base - .2f && pitch (1, 81) > base + .2f, "Signed magnetic attraction");
}

void routingAndDigital()
{
    for (int layer = 0; layer < 3; ++layer)
    {
        Patch p;
        for (auto& bank : p.banks) bank[level] = 0;
        p.split = p.motorStereoWidth = 1;
        p.banks[layer][level] = 80;
        Engine e;
        e.prepare (48000, p);
        e.noteOn (1, 69, 1);
        double left = 0, right = 0;
        for (int n = 0; n < 12000; ++n)
        {
            const auto frame = e.next();
            left += std::abs (frame.left);
            right += std::abs (frame.right);
            if (layer == digital) check (frame.left == frame.right, "DCO must be centred");
        }
        check (layer == 1 ? left == 0 : left > 10, "Left isolation");
        check (layer == 0 ? right == 0 : right > 10, "Right isolation");
    }

    Patch p;
    p.banks[0][level] = p.banks[1][level] = 0;
    Engine e;
    e.prepare (48000, p);
    for (int i = 0; i < 4; ++i) e.noteOn (2, 57 + 3 * i, .8f);
    e.next();
    for (int i = 0; i < 4; ++i)
        check (std::abs (e.dcoHz (i) - 220 * std::exp2 (i / 4.f)) < .01f, "DCO pitch without inertia");
    e.noteOn (2, 69, 1);
    e.bend (2, 0);
    e.pedal (2, true);
    e.noteOff (2, 69);
    advance (e, 16000);
    check (std::abs (e.dcoHz (0) - 392) < .1f, "DCO steal, bend and sustain");
    e.pedal (2, false);
    advance (e, 16000);
    check (e.dcoHz (0) == 0 && e.dcoHz (1) > 0, "DCO release");

    auto difference = [] (const Patch& one, const Patch& two)
    {
        Engine a, b;
        a.prepare (48000, one);
        b.prepare (48000, two);
        a.noteOn (1, 60, 1);
        b.noteOn (1, 60, 1);
        double sum = 0;
        for (int n = 0; n < 12000; ++n) sum += std::abs (a.next().left - b.next().left);
        return sum;
    };
    auto test = p;
    test.banks[digital][noise] = 100;
    check (difference (p, test) > 10, "Noise mix");
    test = p;
    test.banks[digital][fold] = 95;
    check (difference (p, test) > 10, "Waveshaping");
    test = p;
    test.banks[0][cutoff] = test.banks[1][cutoff] = 80;
    check (difference (p, test) == 0, "Independent DCO filter");
    p.banks[digital][cutoff] = 400;
    p.banks[digital][depth] = 0;
    for (int j = 1; j <= 3; ++j)
    {
        test = p;
        test.banks[digital][mode] = float (j);
        check (difference (p, test) > 1, "DCO filter selection");
    }
    for (int j = 0; j < 3; ++j)
    {
        test = p;
        test.lfos[j] = { 0, 5, 85, 12 };
        check (difference (p, test) > 10, "Assignable DCO level modulation");
        test.lfos[(j + 1) % 3] = { 0, 5, -85, 12 };
        check (difference (p, test) == 0, "Opposite depths cancel on shared destination");
    }
    test = p;
    test.lfos[0] = { 3, 1, 50, 11 };
    e.prepare (48000, test);
    e.noteOn (1, 69, 1);
    advance (e, 4800);
    check (std::abs (e.dcoHz (0) - 466.164f) < .1f, "DCO pitch modulation");
    test.lfos[0][destination] = 0;
    e.setPatch (test);
    advance (e, 4800);
    check (std::abs (e.dcoHz (0) - 440) < .01f, "Removing modulation restores base pitch");
    for (int j = 0; j < 5; ++j)
    {
        Lfo lfo;
        float lo = 2, hi = -2;
        for (int n = 0; n < 48000; ++n)
        {
            const float v = lfo.tick ({ float (j), 10, 100, 1 }, 48000);
            lo = std::min (v, lo);
            hi = std::max (v, hi);
        }
        check (lo >= -1 && hi <= 1 && hi - lo > .5f, "LFO waveform range");
    }
}

void set (Processor& p, const juce::String& id, float value)
{
    auto* parameter = p.state.getParameter (id);
    check (parameter != nullptr, "Missing parameter");
    parameter->setValueNotifyingHost (parameter->convertTo0to1 (value));
}

void allocation()
{
    Patch p;
    p.crosstalkAmount = 0;
    for (auto& bank : p.banks)
    {
        bank[accel] = 5;
        bank[brake] = 20;
        bank[ampR] = 2;
        bank[driftAmount] = 0;
    }
    Engine e;
    e.prepare (48000, p);
    for (int n = 0; n < 9; ++n)
    {
        e.noteOn (1, 69, 1);
        advance (e, 960);
        for (int i = 0; i < 8; ++i)
        {
            const float expected = i % 4 == n % 4 ? (i < 4 ? 440.f : 220.f) : 0.f;
            check (std::abs (calibrated (i, expected) - e.rotor (i).hz()) < .1f, "Repeated key did not rotate through pairs");
        }
        e.noteOff (1, 69);
        advance (e, 3200);
    }

    e.prepare (48000, p);
    for (int n = 0; n < 12; ++n)
    {
        e.noteOn (1, 60 + n, 1);
        e.next();
        check (std::abs (e.dcoHz (n % 4) - 440 * std::exp2 ((n - 9) / 12.f)) < .01f,
               "Round-robin steal order");
    }
    e.noteOff (1, 60); // Already stolen. The replacement must remain gated.
    e.noteOff (1, 70); // Free slot 2 while slot 0 remains held.
    e.noteOn (1, 81, 1);
    advance (e, 960);
    check (e.dcoHz (0) > 400 && e.dcoHz (2) == 880, "Free pair must win over a held note");

    e.prepare (48000, p);
    e.noteOn (1, 69, 1);
    e.noteOn (1, 69, 1);
    e.noteOff (1, 69);
    advance (e, 3200);
    check (e.frequency (0, 0) == 0 && std::abs (e.frequency (0, 1) - calibrated (1, 440)) < .01f, "Overlapping repeated key release");

    p.unison = true;
    p.banks[0][detune] = 12;
    p.banks[1][detune] = 24;
    p.banks[0][brake] = 1000;
    p.banks[1][brake] = 2000;
    e.prepare (48000, p);
    e.noteOn (1, 69, 1);
    advance (e, 4800);
    for (int i = 0; i < 8; ++i)
    {
        const float base = i < 4 ? 440.f : 220.f;
        const float cents = 1200 * std::log2 (e.rotor (i).hz() / calibrated (i, base));
        check (std::abs (cents - (2 * (i % 4) - 3) * (i < 4 ? 4 : 8)) < .1f, "Bank detune spread");
    }
    e.noteOff (1, 69);
    advance (e, 12000);
    std::array<RotorState, 8> before;
    for (int i = 0; i < 8; ++i) before[i] = e.rotor (i);
    check (advance (e, 12000) < 1.e-6, "Audible output during silent coast");
    for (int i = 0; i < 8; ++i)
    {
        const auto now = e.rotor (i);
        const float expectedRatio = remaining (i < 4 ? .25f : .125f,
                                               MotorTolerances::forIndex (i).brakeMultiplier);
        check (std::abs (now.rpm / before[i].rpm - expectedRatio) < .001f, "Brake independent of gate");
        check (now.turns != before[i].turns && now.turns >= 0 && now.turns < 1, "Coasting display phase");
    }
    e.noteOn (1, 69, 1);
    e.next();
    check (e.rotor (0).hz() > 40, "Unison retrigger lost remaining speed");
    e.noteOn (2, 81, 1);
    e.next();
    for (int n = 0; n < 4; ++n) check (e.dcoHz (n) == 880, "Last-note priority");
    e.pedal (2, true);
    e.noteOff (2, 81);
    e.next();
    check (e.dcoHz (0) == 880, "Unison sustain");
    e.pedal (2, false);
    e.next();
    for (int n = 0; n < 4; ++n) check (e.dcoHz (n) == 440, "Return to held key");
    p.unison = false;
    e.setPatch (p);
    advance (e, 500);
    check (e.dcoHz (0) == 440 && e.dcoHz (1) == 0, "Unison to Poly");
    p.unison = true;
    e.setPatch (p);
    e.next();
    for (int n = 0; n < 4; ++n) check (e.dcoHz (n) == 440, "Poly to Unison");
    e.allOff (1, true);
    for (int i = 0; i < 8; ++i) check (e.rotor (i).rpm == 0, "Panic must stop all motors");

    p.banks[0][detune] = 0;
    p.banks[0][driftAmount] = 100;
    e.prepare (48000, p);
    e.noteOn (1, 69, 1);
    advance (e, 24000);
    const float first = e.frequency (0, 0);
    advance (e, 1200);
    check (std::abs (e.frequency (0, 0) - first) > .001f, "Dynamic motor drift");
}

// Exercise the JUCE timer's actual callback and compare the painted rotor
// faces without the frequency labels. A changed number alone cannot pass.
void rotorEditor()
{
    Processor p;
    set (p, "v1_ampR", 2);
    set (p, "v2_ampR", 2);
    set (p, "dco_ampR", 2);
    set (p, "v1_brake", 2000);
    set (p, "v2_brake", 2000);
    p.prepareToPlay (48000, 480);
    std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
    juce::Component* panel = nullptr;
    for (auto* child : editor->getChildren())
        if (child->findChildWithID ("voiceMode")) panel = child;
    check (panel != nullptr, "Voice mode panel");
    auto* timer = dynamic_cast<juce::Timer*> (panel);
    check (timer != nullptr && timer->getTimerInterval() == 1000 / 60, "60 Hz rotor timer");
    int position = 74;
    for (auto spec : { crosstalkSpec, chassisSpec, distortionSpecs[0], distortionSpecs[1] })
    {
        auto* param = p.state.getParameter (spec.id);
        check (param && param->isAutomatable() && param->getParameterIndex() == position,
               "Effect automation ID or order");
        check (param->getDefaultValue() == spec.initial && param->convertFrom0to1 (0) == 0
               && param->convertFrom0to1 (1) == 1, "Normalised effect range");
        check (std::abs (param->getValueForText (param->getText (.625f, 32)) - .625f) < .0001f,
               "Effect percentage round trip");
        auto* parent = position < 76 ? panel : panel->findChildWithID ("motorBank");
        auto* knob = dynamic_cast<juce::Slider*> (parent->findChildWithID (spec.id));
        check (knob && knob->isVisible(), "Missing effect encoder");
        param->setValueNotifyingHost (.75f);
        check (std::abs (knob->getValue() - .75) < .0001, "Host automation to encoder");
        knob->setValue (.125, juce::sendNotificationSync);
        check (param->getValue() == .125f, "Encoder to host automation");
        param->setValueNotifyingHost (spec.initial);
        ++position;
    }
    for (int i = 0; i <= 8; ++i)
    {
        const auto& spec = i == 8 ? widthSpec : panSpecs[i];
        auto* param = p.state.getParameter (spec.id);
        auto* parent = i == 8 ? panel : panel->findChildWithID ("motorBank");
        auto* dial = dynamic_cast<juce::Slider*> (parent->findChildWithID (spec.id));
        check (param && param->isAutomatable() && param->getParameterIndex() == 78 + i
               && dial && dial->isEnabled() && dial->isVisible(), "Stereo automation and control");
        for (float v : { 0.f, .125f, .5f, .875f, 1.f })
        {
            param->setValueNotifyingHost (v);
            check (std::abs (dial->getValue() - param->convertFrom0to1 (v)) < .0001
                   && std::abs (param->getValueForText (param->getText (v, 32)) - v) < .0001f, "Pan or width binding");
        }
        dial->setValue (spec.initial, juce::sendNotificationSync);
        check (std::abs (param->getValue() - param->getDefaultValue()) < .0001f, "Stereo reset");
    }
    auto* selector = panel->findChildWithID ("voiceMode");
    auto* button = dynamic_cast<juce::Button*> (selector->findChildWithID ("unison"));
    check (button != nullptr, "Unison switch");
    button->onClick();
    check (p.state.getRawParameterValue ("voiceMode")->load() == 1, "Unison switch binding");

    juce::AudioBuffer<float> out (2, 480);
    juce::MidiBuffer events;
    events.addEvent (juce::MidiMessage::noteOn (1, 69, 1.f), 0);
    for (int i = 0; i < 20; ++i) p.processBlock (out, events);
    timer->timerCallback();
    auto* scope = panel->findChildWithID ("oscilloscope");
    check (scope != nullptr, "Missing scope");
    for (int j = 0; j < 3; ++j)
    {
        auto* tab = dynamic_cast<juce::Button*> (scope->findChildWithID ("scope" + juce::String (j)));
        check (tab != nullptr, "Missing scope source");
        tab->onClick();
        check (tab->getToggleState(), "Scope source selection");
        const auto sweep = scope->createComponentSnapshot ({ 302, 13, scope->getWidth() - 324, 90 });
        int bright = 0;
        for (int x = 0; x < sweep.getWidth(); ++x)
            for (int y = 0; y < sweep.getHeight(); ++y)
                if (std::abs (y - 45) > 8 && sweep.getPixelAt (x, y).getBrightness() > .65f) ++bright;
        check (bright > 80, "Flat scope trace");
    }
    events.addEvent (juce::MidiMessage::noteOff (1, 69), 0);
    for (int i = 0; i < 30; ++i) p.processBlock (out, events);
    auto* bank = panel->findChildWithID ("motorBank");
    check (bank != nullptr, "Motor page");
    auto face = [&] (int i)
    {
        auto* wheel = bank->findChildWithID ("rotor" + juce::String (i + 1));
        check (wheel != nullptr, "Missing rotor component");
        return wheel->createComponentSnapshot ({ 14, 2, 92, 92 });
    };
    timer->timerCallback();
    std::array<juce::Image, 8> images;
    std::array<RotorState, 8> snapshots;
    for (int i = 0; i < 8; ++i)
    {
        images[i] = face (i);
        snapshots[i] = p.motorState (i);
    }
    for (int i = 0; i < 8; ++i) p.processBlock (out, events);
    timer->timerCallback();
    for (int i = 0; i < 8; ++i)
    {
        auto state = p.motorState (i);
        check (state.rpm > 0 && state.rpm < snapshots[i].rpm && state.turns != snapshots[i].turns,
               "Live rotor binding");
        const auto after = face (i);
        int changed = 0;
        for (int y = 0; y < 92; ++y)
            for (int x = 0; x < 92; ++x)
                if (images[i].getPixelAt (x, y) != after.getPixelAt (x, y)) ++changed;
        check (changed > 100, "Rotor face failed to animate during silent brake");
    }
}

void scopeFifo()
{
    Processor p;
    set (p, "v2_level", 0);
    set (p, "dco_level", 0);
    p.prepareToPlay (48000, 513);
    Processor::ScopeHistory samples {};
    juce::AudioBuffer<float> audio (2, 513);
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (1, 69, .8f), 0);
    for (int block = 0; block < 70; ++block)
    {
        p.processBlock (audio, midi);
        check (p.readScope (samples) == 513, "Scope FIFO wrap");
        float peak = 0;
        for (int n = 0; n < 513; ++n)
        {
            const auto& point = samples[samples.size() - 513 + n];
            check (point[1] == 0 && point[2] == .5f * (audio.getSample (0, n) + audio.getSample (1, n)),
                   "Scope isolation and mono sum");
            peak = std::max (peak, std::abs (point[0]));
        }
        check (peak > .001f, "Missing Voice 1 trace");
    }
    for (int i = 0; i < 50; ++i) p.processBlock (audio, midi);
    check (audio.getMagnitude (0, 513) > .01f && p.readScope (samples) == 2048,
           "Full monitor FIFO interrupted audio");
    check (p.readScope (samples) == 0, "Scope FIFO failed to drain");
    set (p, "v1_level", 0);
    set (p, "v2_level", 100);
    p.reset();
    midi.addEvent (juce::MidiMessage::noteOn (1, 69, .8f), 0);
    p.processBlock (audio, midi);
    check (p.readScope (samples) == 513 && samples.back()[0] == 0
           && std::abs (samples.back()[1]) > 1.e-6f, "Missing Voice 2 trace");
}

void stateAndMono()
{
    Processor p, mono;
    check (p.getParameters().size() == 87, "Host parameter count");
    juce::AudioBuffer<float> stereo (2, 512), single (1, 512);
    juce::MidiBuffer events;
    auto buses = mono.getBusesLayout();
    buses.outputBuses.set (0, juce::AudioChannelSet::mono());
    check (mono.setBusesLayout (buses), "Mono output layout");
    p.prepareToPlay (48000, 512);
    mono.prepareToPlay (48000, 512);
    events.addEvent (juce::MidiMessage::noteOn (1, 67, 1.f), 0);
    p.processBlock (stereo, events);
    events.addEvent (juce::MidiMessage::noteOn (1, 67, 1.f), 0);
    mono.processBlock (single, events);
    for (int i = 0; i < 512; ++i)
        check (single.getSample (0, i) == .5f * (stereo.getSample (0, i) + stereo.getSample (1, i)),
               "Mono fold-down");

    set (p, "voiceMode", 1);
    set (p, "v2_detune", 35);
    set (p, "crosstalkAmount", .625f);
    set (p, "chassisResonance", 1.f);
    set (p, "routing", 1);
    set (p, "motor1Pan", -.25f);
    set (p, "motor8Pan", .75f);
    set (p, "motorStereoWidth", .5f);
    set (p, "voice1Distortion", .875f);
    set (p, "voice2Distortion", .125f);
    set (p, "lfo3_target", 13);
    set (p, "lfo3_amount", -67);
    set (p, "dco_noise", 38);
    set (p, "v1_cutoff", 730);
    juce::MemoryBlock saved, legacy;
    p.getStateInformation (saved);
    auto xml = juce::AudioProcessor::getXmlFromBinary (saved.getData(), int (saved.getSize()));
    auto tree = juce::ValueTree::fromXml (*xml);
    for (int i = tree.getNumChildren(); --i >= 0;)
        if (tree.getChild (i).getProperty ("id").toString().startsWith ("motor"))
            tree.removeChild (i, nullptr);
    juce::AudioProcessor::copyXmlToBinary (*tree.createXml(), legacy);
    p.setStateInformation (legacy.getData(), int (legacy.getSize()));
    check (p.state.getRawParameterValue ("motorStereoWidth")->load() == 1
           && p.state.getRawParameterValue ("routing")->load() == 1, "Legacy full-width Split");
    for (int i = tree.getNumChildren(); --i >= 0;)
    {
        const auto id = tree.getChild (i).getProperty ("id").toString();
        if (id == "crosstalkAmount" || id == "chassisResonance"
            || id == "voice1Distortion" || id == "voice2Distortion"
            || id.startsWith ("dco_") || id.startsWith ("lfo") || id == "routing"
            || id == "voiceMode" || id.endsWith ("_detune") || id.endsWith ("_drift"))
            tree.removeChild (i, nullptr);
    }
    check (tree.getNumChildren() == 38, "Phase 1 state shape");
    juce::AudioProcessor::copyXmlToBinary (*tree.createXml(), legacy);
    p.setStateInformation (legacy.getData(), int (legacy.getSize()));
    auto value = [&] (const char* id) { return p.state.getRawParameterValue (id)->load(); };
    check (value ("crosstalkAmount") == .25f && value ("chassisResonance") == .35f
           && value ("voice1Distortion") == 0 && value ("voice2Distortion") == 0, "Legacy effect defaults");
    check (value ("motorStereoWidth") == 0 && value ("v1_cutoff") == 730 && value ("routing") == 0 && value ("dco_level") == 0
           && value ("lfo3_target") == 0 && value ("voiceMode") == 0 && value ("v2_detune") == 12, "Legacy state migration");
    p.reset();
    events.addEvent (juce::MidiMessage::noteOn (1, 60, 1.f), 0);
    p.processBlock (stereo, events);
    for (int i = 0; i < 512; ++i)
        check (stereo.getSample (0, i) == stereo.getSample (1, i), "Legacy mixed routing");
    p.setStateInformation (saved.getData(), int (saved.getSize()));
    check (value ("crosstalkAmount") == .625f && value ("chassisResonance") == 1
           && value ("voice1Distortion") == .875f && value ("voice2Distortion") == .125f, "Effect recall");
    check (value ("motorStereoWidth") == .5f && value ("motor1Pan") == -.25f && value ("motor8Pan") == .75f,
           "Stereo recall");
    check (value ("lfo3_target") == 13 && value ("lfo3_amount") == -67
           && value ("dco_noise") == 38 && value ("routing") == 1
           && value ("voiceMode") == 1 && value ("v2_detune") == 35, "Digital and unison state recall");
}

void processorTest (const char* screenshot, const char* second)
{
    Processor p;
    p.prepareToPlay (48000, 512);
    juce::AudioBuffer<float> out (2, 512);
    juce::MidiBuffer events;
    events.addEvent (juce::MidiMessage::noteOn (1, 60, 1.f), 127);
    p.processBlock (out, events);
    check (events.isEmpty() && out.getMagnitude (0, 127) == 0
           && out.getMagnitude (128, 384) > .001f, "Sample-accurate MIDI");
    bool different = false;
    for (int i = 0; i < 512; ++i)
        different |= out.getSample (0, i) != out.getSample (1, i);
    check (different, "Stereo bus");
    auto* param = p.state.getParameter ("v2_cutoff");
    param->setValueNotifyingHost (param->convertTo0to1 (841));
    juce::MemoryBlock data;
    p.getStateInformation (data);
    param->setValueNotifyingHost (1);
    p.setStateInformation (data.getData(), int (data.getSize()));
    check (p.state.getRawParameterValue ("v2_cutoff")->load() == 841, "State recovery");
    for (int n : { 64, 67, 71 }) events.addEvent (juce::MidiMessage::noteOn (1, n, .9f), 0);
    for (int i = 0; i < 220; ++i) p.processBlock (out, events);
    for (int i = 0; i < 3; ++i)
    {
        const auto history = p.lfoHistory (i);
        const auto range = std::minmax_element (history.begin(), history.end());
        check (*range.second - *range.first > 1.8f, "LFO history");
    }
    for (int i = 0; i < 8; ++i) check (p.motorHz (i) > 100, "Rotor data");

    if (screenshot != nullptr)
    {
        std::unique_ptr<juce::AudioProcessorEditor> ui (p.createEditor());
        for (int i = 0; i < 4; ++i) p.processBlock (out, events);
        for (auto* c : ui->getChildren())
            if (auto* timer = dynamic_cast<juce::Timer*> (c)) timer->timerCallback();
        auto capture = [&] (const char* path)
        {
            auto image = ui->createComponentSnapshot (ui->getLocalBounds());
            auto stream = juce::File::getCurrentWorkingDirectory().getChildFile (path).createOutputStream();
            check (stream && stream->setPosition (0) && stream->truncate().wasOk()
                   && juce::PNGImageFormat().writeImageToStream (image, *stream), "Editor snapshot");
        };
        capture (screenshot);
        if (second != nullptr)
        {
            auto* panel = ui->getChildComponent (0);
            for (int n = 0; n < ui->getNumChildComponents(); ++n)
                if (ui->getChildComponent (n)->findChildWithID ("digitalPage") != nullptr)
                    panel = ui->getChildComponent (n);
            auto* tab = dynamic_cast<juce::Button*> (panel->findChildWithID ("digitalPage"));
            check (tab != nullptr, "Digital page tab");
            tab->onClick();
            capture (second);
        }
    }
}
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    try
    {
        profiles();
        couplingAndStrobe();
        mechanicalEffects();
        modulation();
        mechanics();
        pickup();
        sound();
        motorStereo();
        routingAndDigital();
        allocation();
        rotorEditor();
        scopeFifo();
        stateAndMono();
        processorTest (argc > 1 ? argv[1] : nullptr, argc > 2 ? argv[2] : nullptr);
        std::cout << "MotorSynthClone checks passed.\n";
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
