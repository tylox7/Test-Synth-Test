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

float oscillator (int shape, float phase, float dt, float duty = .5f, float skew = 0)
{
    if (shape == 1)
        return 2 * phase - 1 - blep (phase, dt);
    if (shape == 2)
    {
        // Centre the asymmetric pulse and move its falling BLEP with the disc edge.
        const float other = phase - duty + (phase < duty ? 1.f : 0.f);
        const float pulse = (phase < duty ? 2.f : 0.f) - 2 * duty;
        return .78f * (pulse + blep (phase, dt) - blep (other, dt));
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
    // A weak quadratic pickup bias. Remove its DC and fade the second harmonic.
    sum += skew * (fundamental * fundamental - .5f) * std::clamp ((.49f - 2 * dt) * 12.5f, 0.f, 1.f);
    return .68f * sum;
}

// Project the saturated pole waveform onto partials once, outside rendering.
// This avoids aliasing from applying the nonlinearity to a sampled M signal.
struct PickupTables
{
    static constexpr int partials = 32, phases = 32;
    std::array<float, partials> sine {}, cosine {};
    std::array<std::array<float, PickupModel::taps>, phases> pulses {};

    PickupTables()
    {
        constexpr int points = 512;
        for (int i = 0; i < points; ++i)
        {
            const float phase = float (i) / points;
            const float raw = oscillator (3, phase, 0);
            // Unequal positive and negative pole headroom. Omit the DC bin.
            const float flux = .78f * std::tanh (2.7f * raw + .38f);
            for (int j = 0; j < partials; ++j)
            {
                const float a = 2 * pi * (j + 1) * phase;
                sine[j] += (2.f / points) * flux * std::sin (a);
                cosine[j] += (2.f / points) * flux * std::cos (a);
            }
        }
        // Fractional-delay Blackman-windowed bandpass impulses for brush arcs.
        // Both cutoffs are below Nyquist, with room for the window transition.
        for (int i = 0; i < phases; ++i)
            for (int j = 0; j < PickupModel::taps; ++j)
            {
                const float x = j - 11 - float (i) / phases;
                const float a = pi * x / 12;
                const float window = .42f + .5f * std::cos (a) + .08f * std::cos (2 * a);
                pulses[i][j] = window * (x == 0 ? .56f :
                    (std::sin (.74f * pi * x) - std::sin (.18f * pi * x)) / (pi * x));
            }
    }
};

const PickupTables pickupTables;
}

void PickupModel::prepare (int index, float rate)
{
    uint32_t calibration = 0xfa71c5u + 0x9e3779b9u * uint32_t (index + 1);
    for (auto& cell : reflectivity) cell = randomBipolar (calibration);
    initialSeed = calibration;
    rise = -std::expm1 (-1 / (rate * .000014f));
    fall = -std::expm1 (-1 / (rate * .000048f));
    reset();
}

void PickupModel::reset()
{
    sparks = {};
    head = 0;
    seed = initialSeed;
    photo = cycle = 0;
}

Pickup PickupModel::read (float phase, float dt, float hz, int shape,
                          const MotorTolerances& t, float grit)
{
    const float dryCoil = oscillator (3, phase, dt, .5f, t.coilHarmonicSkew);
    const float cell = phase * segments;
    const int index = std::min (segments - 1, int (cell));
    const float frac = cell - index;
    const float sweep = dt * segments;
    // Shaft travel, independent of note events and pickup selection.
    if (phase < dt) cycle = randomBipolar (seed);
    if (sweep > frac && sweep < .48f)
    {
        const float strength = randomBipolar (seed) * (.07f + .26f * hz / (hz + 380))
                             * std::min (1.f, (.48f - sweep) * 8);
        const int offset = int ((1 - frac / sweep) * PickupTables::phases);
        const auto& pulse = pickupTables.pulses[std::clamp (offset, 0, PickupTables::phases - 1)];
        for (int j = 0; j < taps; ++j) sparks[(head + j) % taps] += strength * pulse[j];
    }
    const float spark = sparks[head];
    sparks[head] = 0;
    head = (head + 1) % taps;
    float coil = dryCoil;
    if (grit > 0)
    {
        const float a = 2 * pi * phase, sn = std::sin (a), cs = std::cos (a);
        float s = sn, c = cs, flux = 0;
        for (int i = 0; i < PickupTables::partials && (i + 1) * dt < .49f; ++i)
        {
            const float fade = std::min (1.f, (.49f - (i + 1) * dt) * 12.5f);
            flux += fade * (s * pickupTables.sine[i] + c * pickupTables.cosine[i]);
            const float next = s * cs + c * sn;
            c = c * cs - s * sn;
            s = next;
        }
        coil += grit * (.88f * (flux - dryCoil) + spark);
    }
    if (shape == 3) return { coil, coil };

    // Interpolate the irregular disc markings across the illuminated spot.
    const float mix = frac * frac * (3 - 2 * frac);
    const float texture = reflectivity[index] + mix * (reflectivity[(index + 1) % segments] - reflectivity[index]);
    const float detail = grit * std::clamp ((.41f - sweep) * 6.f, 0.f, 1.f);
    const float duty = t.squareDuty + detail * (.012f * cycle + .008f * reflectivity[6]);
    const float raw = oscillator (shape, phase, dt, duty);
    float optical = raw * (1 + detail * (.17f * texture + .025f * cycle));
    if (shape == 0)
    {
        // Biased cubic detector characteristic with DC removed. Fade each
        // added harmonic independently before it can fold above Nyquist.
        const float second = (raw * raw - .5f) * std::clamp ((.48f - 2 * dt) * 10, 0.f, 1.f);
        const float third = raw * (.75f - raw * raw) * std::clamp ((.48f - 3 * dt) * 10, 0.f, 1.f);
        optical += grit * (.26f * second + .45f * third);
    }
    photo += (optical - photo) * (optical > photo ? rise : fall);
    return { optical + grit * (photo - optical), coil };
}


Patch::Patch()
{
    for (int i = 0; i < 8; ++i) motorPan[i] = panSpecs[i].initial;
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

MotorTolerances MotorTolerances::forIndex (int motorIndex)
{
    // A separate, reproducible calibration stream in panel order, independent
    // of all evolving noise state. Keep the seed and field order stable.
    uint32_t state = 0x31a05debu + 0x9e3779b9u * (uint32_t (motorIndex) + 1u);
    auto draw = [&] (float lo, float hi)
    {
        return lo + (hi - lo) * (.5f + .5f * randomBipolar (state));
    };
    return { draw (.90f, 1.12f), draw (.88f, 1.14f), draw (-4.5f, 4.5f),
             draw (0, 2 * pi), draw (.0008f, .0022f),
             draw (-.08f, .08f), draw (.485f, .515f), draw (-.6f, .6f) };
}

void Motor::prepare (int motorIndex, float rate)
{
    *this = {};
    tolerances = MotorTolerances::forIndex (motorIndex);
    pickup.prepare (motorIndex, rate);
    pitchRatio = std::exp2 (tolerances.staticPitchOffsetCents / 1200);
    gainTrim = std::exp2 (tolerances.gainTrimDb / 6.0206f);
    seed = 0x6458a9c3u + 0x9e3779b9u * (uint32_t (motorIndex) + 1u);
    flutterSeed = seed ^ 0xb537e421u;
    bearingSeed = seed ^ 0x3bab761du;
    driverPhase = tolerances.discEccentricityPhase / (2 * pi);
    fastCoeff = -std::expm1 (-2 * pi * 95 / rate);
    slowCoeff = -std::expm1 (-2 * pi * 12 / rate);
    // Filtered white noise power falls as the sample rate rises.
    flutterScale = .005f * std::sqrt (rate / 48000);
}

void Motor::advanceRotation (float targetHz, const Bank& p, float rate)
{
    const double target = targetHz * pitchRatio * 60;
    const bool rising = target > currentRPM;
    const float speed = rising ? tolerances.accelMultiplier : tolerances.brakeMultiplier;
    const float timeMs = (rising ? p[accel] : p[brake]) / speed;
    if (lastTimeMs != timeMs)
    {
        lastTimeMs = timeMs;
        slew = coefficient (timeMs, rate);
    }
    currentRPM += (target - currentRPM) * slew;
    if (target == 0 && currentRPM < .6) currentRPM = 0;

    if (--countdown <= 0)
    {
        driftGoal = randomBipolar (seed) * .0014f;
        countdown = int (rate * (.04f + float (seed >> 16) * .000001f));
    }
    drift += (driftGoal - drift) * (45.f / rate);

    // Difference of two one-poles emphasises bearing noise around 12–95 Hz.
    const float white = randomBipolar (flutterSeed);
    fast += fastCoeff * (white - fast);
    slow += slowCoeff * (white - slow);
    const float rpm = float (currentRPM);
    flutter = (fast - slow) * flutterScale * (1 + .5f * rpm / (rpm + 26400));

    // One eccentricity cycle per revolution, including during silent braking.
    // Keep these perturbations out of the inertia integrator to avoid a random walk.
    const float scale = p[driftAmount] * .01f;
    wobble = scale * tolerances.eccentricityAmount
             * std::sin (2 * pi * float (rotorPhase) + tolerances.discEccentricityPhase);
    rotor.rpm = rpm * (1 + wobble + scale * (drift + flutter));
    const float hz = rotor.hz();
    rotorPhase += hz / rate;
    if (rotorPhase >= 1) rotorPhase -= 1;

    // Sweep against the calibrated note (including bend and detune). Use
    // the shaft speed, excluding pickup flutter. Coast against rest on release.
    const double error = target > 0 ? (currentRPM - target) / target : currentRPM / 24000;
    const double delta = std::abs (error) - (target > 0 ? .001 : 0);
    if (delta > 0)
    {
        // At most 1.15 turns/s: even the fastest ring stays legible at 60 Hz.
        displayTurns += std::copysign (1.15 * delta / (.2 + delta), error) / rate;
        displayTurns -= std::floor (displayTurns);
    }
    rotor.turns = float (displayTurns);
}

// Speed is the live shaft rate, even with the VCA completely closed.
float Motor::whir (float rate)
{
    const float hz = rotor.hz();
    if (hz == 0) { friction = {}; return 0; }
    const float speed = hz / (hz + 115);
    const float angle = 2 * pi * float (rotorPhase) + tolerances.discEccentricityPhase;
    const float second = std::clamp ((.48f - 2 * hz / rate) * 12, 0.f, 1.f);
    const float shaft = .051f * std::sin (angle) + .029f * second * std::sin (2 * angle + .51f);
    // Broad bearing band, normalised for the changing bandwidth in samples.
    const float centre = std::min (.36f, (210 + 3.6f * hz) / rate);
    const float noise = friction.process (randomBipolar (bearingSeed), std::tan (pi * centre), .82f, 1);
    const float hash = .043f * noise / std::sqrt (centre);
    return speed * std::min (1.f, hz / 20) * (shaft + hash);
}

float Motor::ripple (float rate, float velocity)
{
    const float hz = rotor.hz();
    const float speed = hz / (hz + 350);
    const float carrier = 4800 + 1750 * speed + 910 * velocity;
    driverPhase += carrier / rate;
    driverPhase -= std::floor (driverPhase);

    // First Fourier component of a variable-duty PWM current interacting
    // with shaft and commutator harmonics. Fade sidebands before Nyquist.
    const float duty = .12f + .47f * velocity + .2f * speed;
    const float switching = std::sin (pi * duty) * std::sin (2 * pi * driverPhase - pi * duty);
    const float a = float (rotorPhase) * 2 * pi;
    const auto fade = [=] (float n) { return std::clamp ((.47f - (carrier + n * hz) / rate) * 14, 0.f, 1.f); };
    const float poles = fade (1) * std::sin (a) + .54f * fade (5) * std::sin (5 * a);
    return (.018f + .054f * load) * (.2f + .8f * velocity) * speed * switching * poles;
}

void MagneticCore::prepare (float rate)
{
    *this = {};
    // Two field updates per sample. Magnetic after-effect relaxes at rest.
    eddy = -std::expm1 (-pi * 6900 / rate);
    retention = std::exp (-1.f / (.012f * 2 * rate));
}

float MagneticCore::magnetise (float input, float amount)
{
    if (amount == 0) { domain = flux = 0; previous = input; return input; }
    const float drive = 1 + amount * (1.1f + 4.8f * amount);
    const float coercivity = .04f + .19f * amount;
    auto step = [&] (float h)
    {
        // A reversible B-H curve plus a pinned domain (play operator).
        // Opposing field excursions must cross the coercive band to reverse it.
        const float b = std::tanh (drive * h);
        domain = retention * std::clamp (domain, b - coercivity, b + coercivity);
        flux += eddy * (.52f * b + .48f * domain - flux);
        return flux;
    };
    const float mid = step (.5f * (previous + input));
    previous = input;
    const float end = step (input);
    const float saturated = (.25f * mid + .75f * end) / (1 + .37f * amount);
    return input + amount * (saturated - input);
}

Pickup Motor::generate (float target, const Bank& p, float rate, float grit, float velocity, float iron)
{
    const double before = currentRPM;
    advanceRotation (target, p, rate);
    const float change = float (std::abs (currentRPM - before) * rate / 600000.0);
    load += slowCoeff * (change / (1 + change) - load);
    const float hz = rotor.hz();
    const float phase = float (rotorPhase), dt = hz / rate;
    const float scale = (1 + wobble) * std::min (1.f, hz / 12);
    // The coil remains live behind an optical disc, even while coasting.
    const auto signal = pickup.read (phase, dt, hz, int (p[wave]), tolerances, grit);
    const float pwm = iron * ripple (rate, velocity);
    return { scale * (signal.selected + (int (p[wave]) == 3 ? pwm : 0.f)),
             scale * (signal.coil + pwm), whir (rate) };
}

float coupledInput (const Pickups& bank, int slot, float crosstalkAmount)
{
    const float left = slot > 0 ? bank[slot - 1].coil : 0;
    const float right = slot < 3 ? bank[slot + 1].coil : 0;
    return bank[slot].selected + .25f * crosstalkAmount * (left + right);
}

float Motor::filterPickup (float raw, const Bank& p, float gain, float rate)
{
    if (ampEnv.stage == Envelope::idle) return 0;
    preFilter = std::tanh (gain * raw);
    return gainTrim * process (preFilter, p, rate);
}

Stereo panGains (float position, float width)
{
    const float pan = std::clamp (position * width, -1.f, 1.f);
    return { std::sqrt (.5f * (1 - pan)), std::sqrt (.5f * (1 + pan)) };
}

void Chassis::prepare (float rate)
{
    low = {};
    high = {};
    g85 = std::tan (pi * 85 / rate);
    g165 = std::tan (pi * 165 / rate);
}

float Chassis::tick (int channel, float excitation)
{
    const float bass = low[channel].process (excitation, g85, 1.f / 4.f, 1);
    const float knock = high[channel].process (excitation, g165, 1.f / 3.5f, 1);
    return bass + .72f * knock;
}

float Chassis::limit (float resonance, float amount)
{
    // More torque in the upper half of the knob, with headroom for Unison.
    const float gain = amount * (1.25f + 1.75f * amount);
    return .8f * std::tanh (resonance * gain / .8f);
}

void AnalogDistortion::prepare (float rate)
{
    emphasisG = std::tan (pi * 220 / rate);
    const float g = std::tan (pi * std::min (5200.f / rate, .45f));
    toneCoeff = g / (1 + g);
    powerCoeff = -std::expm1 (-1.f / (.045f * rate));
    reset();
}

void AnalogDistortion::reset()
{
    channels = {};
    dryPower = wetPower = 0;
}

Stereo AnalogDistortion::process (Stereo input, float amount)
{
    if (amount == 0)
    {
        reset();
        return input;
    }

    const float drive = 1 + 4 * amount, bias = .15f * amount;
    const float offset = std::tanh (bias);
    const float plateBias = .2f * amount, plateOffset = std::tanh (plateBias);
    auto shape = [=] (float x)
    {
        const float tube = std::tanh (drive * x + bias) - offset;
        const float rectified = tube + .11f * amount * tube * tube;
        const float plate = (1 + 1.4f * amount) * rectified + plateBias;
        const float hard = std::clamp (plate, -1.08f, .94f);
        return .65f * (hard - plateBias) + .35f * (std::tanh (plate) - plateOffset);
    };
    auto run = [&] (Channel& channel, float x)
    {
        // A unity-peak BP in parallel adds 6 dB at 220 Hz at full drive.
        const float mid = channel.emphasis.process (x, emphasisG, 1.1f, 1);
        const float hot = x + .9952623f * amount * mid;
        // Evaluate both stages at 2x and average the two half-steps.
        const float wet = .5f * (shape (.5f * (channel.previous + hot)) + shape (hot));
        channel.previous = hot;
        const float step = toneCoeff * (wet - channel.tone);
        const float filtered = channel.tone + step;
        channel.tone = filtered + step;
        return filtered;
    };
    const Stereo wet { run (channels[0], input.left), run (channels[1], input.right) };
    // One power follower for the pair keeps stereo placement stable. Bound
    // make-up gain so that quiet harmonics and release tails stay quiet.
    auto power = [] (Stereo x) { return x.left * x.left + x.right * x.right; };
    dryPower += powerCoeff * (power (input) - dryPower);
    wetPower += powerCoeff * (power (wet) - wetPower);
    const float trim = std::sqrt (std::clamp (dryPower / (wetPower + 1.e-12f), .0004f, 4.f));
    return { input.left + amount * (trim * wet.left - input.left),
             input.right + amount * (trim * wet.right - input.right) };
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

float VoicePath::process (float driven, const Bank& p, float rate)
{
    const float amp = ampEnv.tick (&p[ampA], .001f * rate);
    const float env = filterEnv.tick (&p[filterA], .001f * rate);
    if (ampEnv.stage == Envelope::idle) { filter = {}; filterEnv = {}; return 0; }
    const float fc = p[cutoff] * std::exp2 (env * p[depth]);
    return amp * filter.process (driven, std::max (12.f, fc) / rate,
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
    const float result = process (std::tanh (gain * sample), p, rate);
    if (ampEnv.stage == Envelope::idle) { hz = 0; previous = 0; }
    return result;
}

void FuzzBus::prepare (float rate, bool enabled)
{
    left.prepare (rate);
    right.prepare (rate);
    dryPower = wetPower = 0;
    coeff = -std::expm1 (-1.f / (.045f * rate));
    blend = enabled ? 1.f : 0.f;
}

Stereo FuzzBus::process (Stereo dry, Stereo tube, float amount, bool enabled, float smoothing)
{
    const float target = enabled ? 1.f : 0.f;
    blend += smoothing * (target - blend);
    if (std::abs (blend - target) < .0001f) blend = target;
    if (blend == 0 || amount == 0)
    {
        if (wetPower > 0)
        {
            left.reset();
            right.reset();
            dryPower = wetPower = 0;
        }
        return tube;
    }
    const Stereo wet { left.process (dry.left, amount), right.process (dry.right, amount) };
    auto power = [] (Stereo x) { return x.left * x.left + x.right * x.right; };
    dryPower += coeff * (power (dry) - dryPower);
    wetPower += coeff * (power (wet) - wetPower);
    const float trim = std::min (2.f, std::sqrt (dryPower / (wetPower + 1.e-12f)));
    const float mix = std::min (1.f, amount * 4);
    auto channel = [=] (float x, float y, float z)
    {
        return y + blend * (x + mix * (trim * z - x) - y);
    };
    return { channel (dry.left, tube.left, wet.left), channel (dry.right, tube.right, wet.right) };
}

float Lfo::sample (int waveform, float delay) const
{
    float t = float (phase) - delay;
    if (waveform == 4) return t < 0 ? previousHeld : held;
    if (t < 0) t += 1;
    switch (waveform)
    {
        case 1: return 1 - 4 * std::abs (t - .5f);
        case 2: return 2 * t - 1;
        case 3: return t < .5f ? 1.f : -1.f;
        default: return std::sin (2 * pi * t);
    }
}

float Lfo::tick (const LfoSettings& p, float rate)
{
    phase += p[speedHz] / rate;
    if (phase >= 1)
    {
        phase -= 1;
        previousHeld = held;
        held = randomBipolar (seed);
    }
    output = sample (int (p[shape]), 0);
    return output * p[amount] * .01f;
}

void Engine::prepare (float sampleRate, const Patch& p)
{
    rate = sampleRate;
    current = goal = p;
    smoothing = coefficient (15, rate);
    for (auto& body : chassis) body.prepare (rate);
    for (auto& pair : cores) for (auto& core : pair) core.prepare (rate);
    for (auto& stage : saturation) stage.prepare (rate);
    motorMix = {};
    orbit = positions = {};
    for (int i = 0; i < 2; ++i) fuzzBuses[i].prepare (rate, p.fuzz[i]);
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
    for (int i = 0; i < 8; ++i) slots[i % 4].motors[i / 4].prepare (i, rate);
    // Preserve the original digital noise and LFO sequences.
    uint32_t seed = 0x5614778bu;
    for (auto& slot : slots) slot.dco.seed = (seed += 0x9e3779b9u);
    for (auto& lfo : lfos)
    {
        lfo.seed = (seed += 0x9e3779b9u);
        lfo.held = randomBipolar (lfo.seed);
        lfo.previousHeld = -lfo.held;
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
                static_cast<VoicePath&> (m) = {};
                m.currentRPM = m.rotorPhase = m.displayTurns = 0;
                m.rotor = {};
                m.pickup.reset();
                m.friction = {};
                m.load = m.preFilter = 0;
                m.driverPhase = m.tolerances.discEccentricityPhase / (2 * pi);
            }
            const auto noiseSeed = s.dco.seed;
            s.dco = {};
            s.dco.seed = noiseSeed;
            s.gated = s.held = false;
        }
    if (immediate)
    {
        dc = {};
        for (auto& body : chassis) body.prepare (rate);
        for (auto& pair : cores) for (auto& core : pair) core.prepare (rate);
        for (auto& stage : saturation) stage.reset();
        for (int i = 0; i < 2; ++i) fuzzBuses[i].prepare (rate, goal.fuzz[i]);
    }
    if (current.unison && ! slots[0].gated) restoreKeys();
}

void Engine::modulate (std::array<Bank, 3>& banks, float& cross)
{
    // Sum sources before clamping. Smooth by destination so reassignment also
    // releases the previous destination without changing its stored base value.
    decltype (offsets) sums {};
    decltype (orbit) panSums {};
    for (int i = 0; i < 3; ++i)
    {
        auto& p = current.lfos[i];
        const auto& target = goal.lfos[i];
        for (int j : { speedHz, amount }) p[j] += smoothing * (target[j] - p[j]);
        p[shape] = target[shape];
        const auto index = std::clamp (int (target[destination]), 0, int (sums.size()) - 1);
        sums[index] += lfos[i].tick (p, rate);
        if (index == panTarget)
            for (int n = 0; n < 8; ++n)
                panSums[n] += lfos[i].sample (int (p[shape]), n / 8.f) * p[amount] * .01f;
    }
    for (size_t i = 1; i < offsets.size(); ++i)
    {
        auto& value = offsets[i];
        value += modSmoothing * (sums[i] - value);
        if (i == panTarget || i == widthTarget || std::abs (value) < 1.e-7f) continue;
        const auto& t = targets[i];
        const float delta = value * t.span;
        if (t.layer < 0) { cross = std::clamp (cross + delta, 0.f, 100.f); continue; }
        auto& parameter = banks[t.layer][t.param];
        if (t.param == cutoff) parameter *= std::exp2 (delta);
        else parameter += delta;
        parameter = std::clamp (parameter, specs[t.param].low, specs[t.param].high);
    }
    const float width = std::clamp (current.motorStereoWidth + offsets[widthTarget], 0.f, 1.f);
    for (int n = 0; n < 8; ++n)
    {
        orbit[n] += smoothing * (panSums[n] - orbit[n]);
        const float pan = std::clamp (current.motorPan[n] + orbit[n], -1.f, 1.f);
        const float split = n < 4 ? -1.f : 1.f;
        positions[n] = width * (pan + current.split * (split - pan));
    }
}

Stereo Engine::next()
{
    auto smooth = [this] (float& x, float y) { x += smoothing * (y - x); };
    // Snap the end of each ramp to ensure a true bypass at zero.
    auto smoothAmount = [&] (float& value, float target)
    {
        smooth (value, target);
        if (std::abs (value - target) < .00001f) value = target;
    };
    smoothAmount (current.motorStereoWidth, goal.motorStereoWidth);
    for (int i = 0; i < 8; ++i) smoothAmount (current.motorPan[i], goal.motorPan[i]);
    smoothAmount (current.opticalGrit, goal.opticalGrit);
    smoothAmount (current.microphonics, goal.microphonics);
    smoothAmount (current.ironHysteresis, goal.ironHysteresis);
    smoothAmount (current.crosstalkAmount, goal.crosstalkAmount);
    smoothAmount (current.chassisResonance, goal.chassisResonance);
    for (int i = 0; i < 2; ++i) smoothAmount (current.distortion[i], goal.distortion[i]);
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
    Stereo output;
    float modulator[4] {};
    for (int i = 0; i < 3; ++i)
    {
        const auto& p = banks[i];
        const float ratio = std::exp2 (p[tune] / 12);
        // Symmetric cents about the bank tuning, with independent motor drift.
        const float inner = current.unison && i != digital ? std::exp2 (p[detune] / 3600.f) : 1.f;
        const float outer = inner * inner * inner;
        const float spread[] { 1 / outer, 1 / inner, inner, outer };
        const float push = std::exp2 (p[drive] / 6.0206f);
        Pickups pickups {};
        Stereo bus, torque;
        std::array<Stereo, 4> gains {};
        // Snapshot all shafts before the first update, avoiding order-dependent pulling.
        std::array<float, 4> shafts {};
        if (i != digital)
            for (int n = 0; n < 4; ++n)
                shafts[n] = float (slots[n].motors[i].currentRPM / 60);
        for (int n = 0; n < 4; ++n)
        {
            auto& s = slots[n];
            if (i == 0) smooth (s.gain, s.velocity);
            const float pitch = std::min (.44f * rate, s.pitch * ratio * spread[n] * bends[s.channel]);
            if (i == digital)
            {
                if (s.dco.ampEnv.stage != Envelope::idle)
                {
                    const float dco = s.dco.tick (pitch, p, push, rate) * s.gain * p[level] * .01f;
                    output.left += dco;
                    output.right += dco;
                }
                continue;
            }
            auto& m = s.motors[i];
            if (! s.gated && m.currentRPM == 0 && m.ampEnv.stage == Envelope::idle) continue;
            const double previousRPM = m.currentRPM;
            gains[n] = panGains (positions[4 * i + n], 1.f);

            // Bounded attraction toward immediate neighbours only. Weight very
            // slow shafts down so a stopping motor cannot bend a held note.
            const float reference = pitch * m.pitchRatio;
            auto pull = [&] (float hz)
            {
                return hz / (hz + 12) * (hz - reference) / (hz + reference + .001f);
            };
            const float attraction = (n > 0 ? pull (shafts[n - 1]) : 0)
                                   + (n < 3 ? pull (shafts[n + 1]) : 0);
            const float target = pitch * (1 + .003f * current.crosstalkAmount * attraction);
            pickups[n] = m.generate (s.gated ? target : 0, p, rate, current.opticalGrit,
                                     std::min (1.f, s.gain * (current.unison ? 2.f : 1.f)), current.ironHysteresis);
            const float accelerationSpike = std::max (0.f, float (m.currentRPM - previousRPM));
            torque.left += accelerationSpike * s.gain * gains[n].left;
            torque.right += accelerationSpike * s.gain * gains[n].right;
        }
        if (i == digital) continue;

        Stereo field, acoustic;
        float envelope = 0;
        // Read only this frame's raw pickups. No feedback, wrap or cross-bank leakage.
        for (int n = 0; n < 4; ++n)
        {
            auto& s = slots[n];
            const float input = coupledInput (pickups, n, current.crosstalkAmount);
            auto& m = s.motors[i];
            const float value = m.filterPickup (input, p, push, rate);
            if (i == 0) modulator[n] = std::tanh (value);
            const float am = i == 0 ? 1.f : 1 + cross * .01f * modulator[n];
            bus.left += value * am * s.gain * gains[n].left;
            bus.right += value * am * s.gain * gains[n].right;

            // A second tap BEFORE each note's filter drives the common iron.
            // Gate pitched audio, but let the bearings follow the brake alone.
            const float tone = m.preFilter * m.ampEnv.value * am * s.gain * m.gainTrim;
            const float mic = current.microphonics * pickups[n].whir * m.gainTrim;
            field.left += (tone + mic) * gains[n].left;
            field.right += (tone + mic) * gains[n].right;
            acoustic.left += mic * gains[n].left;
            acoustic.right += mic * gains[n].right;
            envelope = std::max (envelope, m.filterEnv.value);
        }

        // Filter the common magnetic contribution with the same bank controls.
        // Subtract the linear tone tap so the original per-note filter/ADSR
        // path remains intact, including a sample-exact bypass at zero.
        const float fc = std::max (12.f, p[cutoff] * std::exp2 (envelope * p[depth])) / rate;
        auto returnBus = [&] (MagneticCore& core, float sum, float mic)
        {
            const float coupled = core.magnetise (sum, current.ironHysteresis);
            return core.filter.process ((coupled - sum) + mic, fc, p[resonance] * .01f, int (p[mode]));
        };
        bus.left += returnBus (cores[i][0], field.left, acoustic.left);
        bus.right += returnBus (cores[i][1], field.right, acoustic.right);
        const auto tube = saturation[i].process (bus, current.distortion[i]);
        const auto wet = fuzzBuses[i].process (bus, tube, current.distortion[i], goal.fuzz[i], smoothing);
        const float volume = p[level] * .01f;
        motorMix[i] = wet.mono() * volume;
        auto body = [&] (int side, float delta)
        {
            const float force = std::tanh (delta * rate / 3200000.f);
            return Chassis::limit (chassis[i].tick (side, force), current.chassisResonance);
        };
        output.left += (wet.left + body (0, torque.left)) * volume;
        output.right += (wet.right + body (1, torque.right)) * volume;
    }

    const float gain = .28f * std::exp2 (current.master / 6.0206f);
    auto render = [&] (float x, float& bias)
    {
        bias += dcRate * (x - bias);
        return std::tanh (gain * (x - bias));
    };
    return { render (output.left, dc.left), render (output.right, dc.right) };
}
}
