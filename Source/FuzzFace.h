#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace motor
{
// Germanium Fuzz Face in the NPN polarity convention. All voltages are in
// volts, all currents in amperes. Each channel owns its capacitor charges.
class FuzzFace
{
    struct Nodes { double b, c, e, out; }; // Q1 base, Q1 collector/Q2 base, Q2 emitter, Q2 collector
    Nodes v {}, quiescent {};
    double lastFuzz = 0, inputZ = 0, bypassZ = 0, inputCap = 0, bypassCap = 0, dc = 0, dcStep = 0;

    // Implicit backward-Euler companion circuits leave four nonlinear KCL
    // equations. Eliminate the collector, emitter and base in that order.
    void solve (double source, double gin, double emitter, double ge, int iterations)
    {
        constexpr double vt = .02585, is = 2.e-8, supply = 9;
        constexpr double feedback = 1. / 100000, g1 = 1. / 33000, g2 = 1. / 8200;
        constexpr double bf1 = 1. / 75, bf2 = 1. / 115, br = 1. / 2;
        auto junction = [=] (double volts)
        {
            return is * std::exp (std::clamp (volts / vt, -40., 25.));
        };
        for (int i = 0; i < iterations; ++i)
        {
            const auto [b, c, e, out] = v;
            const double f1 = junction (b), r1 = junction (b - c);
            const double f2 = junction (c - e), r2 = junction (c - out);
            // Ebers-Moll base and collector currents, including reverse transport.
            const double ib1 = bf1 * (f1 - is) + br * (r1 - is);
            const double ic1 = (f1 - is) - (1 + br) * (r1 - is);
            const double ib2 = bf2 * (f2 - is) + br * (r2 - is);
            const double ic2 = (f2 - is) - (1 + br) * (r2 - is);
            const double fb = feedback * (b - e);
            const double a = gin * (b - source) + fb + ib1;
            double h = g1 * (c - supply) + ic1 + ib2;
            double k = ge * (e - emitter) - fb - ic2 - ib2;
            const double m = g2 * (out - supply) + ic2;
            const double u = f1 / vt, w = r1 / vt, p = f2 / vt, q = r2 / vt;
            const double ab = gin + feedback + bf1 * u + br * w, ac = -br * w;
            double hb = u - (1 + br) * w;
            double hc = g1 + (1 + br) * w + bf2 * p + br * q, he = -bf2 * p;
            double kc = q - (1 + bf2) * p, ke = ge + feedback + (1 + bf2) * p;
            const double mc = p - (1 + br) * q, me = -p, mo = g2 + (1 + br) * q;
            const double hm = -br * q / mo, km = -q / mo;
            hc -= hm * mc; he -= hm * me; h -= hm * m;
            kc -= km * mc; ke -= km * me; k -= km * m;
            const double aa = ab - feedback * feedback / ke;
            const double ax = ac + feedback * kc / ke;
            const double ar = a + feedback * k / ke;
            hb += he * feedback / ke; hc -= he * kc / ke; h -= he * k / ke;
            const double dc1 = (hb * ar - aa * h) / (aa * hc - hb * ax);
            const double db = (-ar - ax * dc1) / aa;
            const double de = (-k + feedback * db - kc * dc1) / ke;
            const double dout = (-m - mc * dc1 - me * de) / mo;
            // Limit forward junction steps, leaving large reverse excursions free.
            auto limit = [] (double voltage, double delta)
            {
                return delta / std::max (.065, .14 - voltage);
            };
            const double t = 1 / std::max ({ 1., limit (b, db), limit (b - c, db - dc1),
                                             limit (c - e, dc1 - de), limit (c - out, dc1 - dout) });
            v = { b + t * db, c + t * dc1, e + t * de, out + t * dout };
            if (std::max ({ std::abs (db), std::abs (dc1), std::abs (de), std::abs (dout) }) < 1.e-7)
                break;
        }
    }

    // Symmetric half-band FIR for 2x interpolation and decimation.
    struct HalfBand
    {
        std::array<double, 15> x {};
        double tick (double in)
        {
            for (int i = 14; i > 0; --i) x[i] = x[i - 1];
            x[0] = in;
            return .5 * x[7] + .306 * (x[6] + x[8]) - .072 * (x[4] + x[10])
                 + .018 * (x[2] + x[12]) - .002 * (x[0] + x[14]);
        }
    } up, down;

    double tick (double in, double fuzz)
    {
        // Guitar-source impedance and series input coupling. The 20 uF cap
        // shunts the wiper to ground, bypassing more of the 1k pot clockwise.
        constexpr double sourceR = 10000;
        const double bottom = 1000 * fuzz, top = 1000 - bottom;
        const double fraction = bottom / (bottom + bypassZ);
        const double gin = 1 / (sourceR + inputZ), ge = 1 / (top + fraction * bypassZ);
        const double source = in - inputCap, emitter = fraction * bypassCap;
        // Most samples converge in a few iterations. Reserve extra junction
        // steps for fast transitions from deep saturation to cutoff.
        const auto previous = v;
        solve (source, gin, emitter, ge, 16);
        if (! (v.out > -1 && v.out < 10)) v = previous;
        inputCap += inputZ * gin * (source - v.b);
        bypassCap = v.e - top * ge * (v.e - emitter);
        dc += dcStep * (v.out - dc);
        return (v.out - dc) * .25;
    }

public:
    void prepare (double rate)
    {
        inputZ = 1 / (2 * rate * 2.2e-6);
        bypassZ = 1 / (2 * rate * 20.e-6);
        dcStep = -std::expm1 (-6.283185307179586 * 18 / (2 * rate));
        v = { .24, .84, .57, 4.4 };
        solve (0, 0, 0, .001, 80); // DC operating point with capacitors open
        quiescent = v;
        reset();
    }
    void reset()
    {
        v = quiescent;
        dc = v.out;
        inputCap = -v.b;
        lastFuzz = bypassCap = 0;
        up = down = {};
    }
    double collector() const { return v.out; }
    float process (float input, float amount)
    {
        const double fuzz = amount;
        // Store charge relative to the pot's DC operating point. Changing
        // the wiper or engaging the circuit at rest must not inject a click.
        bypassCap += (fuzz - lastFuzz) * quiescent.e;
        lastFuzz = fuzz;
        const double signal = .32 * input;
        const auto result = down.tick (tick (up.tick (2 * signal), fuzz));
        down.tick (tick (up.tick (0), fuzz));
        return float (result);
    }
};
}
