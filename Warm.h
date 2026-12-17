#pragma once
// WARM: takes the harshness out of the guitar and makes it round.
//  Smooth = ringing tones and sharp moments, Squeak = finger squeaks, Touch = the click of the attack,
//  Body = the thin middle, Boom = low thump, Round = soft saturation, and Tune = moves every note to the right pitch.
#include "Listener.h"

namespace gz
{
// what the plugin knows about this particular guitar (LEARN fixes it, otherwise it adapts slowly)
struct Profile
{
    static constexpr int bands = 14;
    float gainDb = 17.0f;                            // brings the guitar to the working level
    float band[bands] = { 15.4f, 18.3f, 9.5f, 8.4f, 5.5f, 7.8f, 7.2f, 2.0f, -3.3f, -3.8f, -4.5f, -7.9f, -12.6f, -17.2f };                          // how loud each high band usually is
    float gate = 34.9f;                               // level of a quiet moment
    float boom = -20.9f;                             // usual level around 250 Hz
    float cents[Listener::nn] = {};                  // how far each note is out of tune
    bool learned = false;
};

// loudness the ear cares about (low end counts less), in blocks of 0.4 s, loud passages only
class Loudness
{
public:
    void prepare (float sampleRate) { sr = sampleRate; for (int c = 0; c < 2; ++c) { hp[c].highPass (80.0f, 0.5f, sr); sh[c].highShelf (1700.0f, 4.0f, sr); } len = (int) (sr * 0.4f); clear(); }
    void clear() { for (int c = 0; c < 2; ++c) { hp[c].reset(); sh[c].reset(); } n = 0; acc = 0.0; k = 0; }
    bool push (float l, float r)                     // true when a block is finished
    {
        const float a = sh[0].process (hp[0].process (l)), b = sh[1].process (hp[1].process (r)); acc += a * a + b * b;
        if (++k < len) return false;
        const float e = (float) (acc / len); acc = 0.0; k = 0; if (e < 1.0e-8f) return false;
        ring[n++ % 75] = e; if (n > 100000) n = 75 + n % 75; return true;
    }
    int blocks() const { return std::min (n, 75); }
    float value() const { float v[75]; const int m = blocks(); if (! m) return -120.0f; std::copy (ring, ring + m, v); std::sort (v, v + m); double s = 0.0; const int q = m * 3 / 10; for (int i = q; i < m; ++i) s += v[i]; return 10.0f * std::log10 ((float) (s / (m - q)) + 1.0e-20f); }
private:
    float sr = 48000.0f; Biquad hp[2], sh[2]; float ring[75] {}; int n = 0, k = 0, len = 19200; double acc = 0.0;
};

struct WarmParams { float smooth = 1, touch = 1, body = 1, boom = 1, round = 1, squeak = 0, tune = 1; };   // 1 = the approved "after" sound

class Warm
{
public:
    Profile profile;
    float reductionDb = 0.0f;

    void prepare (float sampleRate)
    {
        sr = sampleRate; S = sr < 70000.0f ? 1 : (sr < 140000.0f ? 2 : 4);
        N = 2048 * S; B = N / 2 + 1; smooth.prepare (N, N / 4, false); tuner.prepare (4096 * S, 512 * S, true);
        G.assign ((size_t) B, 0.0f); P.assign ((size_t) B, 0.0f); Q.assign ((size_t) B, 0.0f); tgt.assign ((size_t) B, 0.0f); eq.assign ((size_t) B, 0.0f); cum.assign ((size_t) B + 1, 0.0f); sq.assign ((size_t) B, 0.0f); gl.assign ((size_t) B, 1.0f);
        logf1.resize ((size_t) B); for (int k = 0; k < B; ++k) logf1[(size_t) k] = std::log2 (std::max (1.0f, (float) k * sr / (float) N));
        const int tb = 2048 * S + 1; off.assign ((size_t) tb, 0.0f); no.assign ((size_t) tb, 0.0f); lm.assign ((size_t) tb, 0.0f); mg.assign ((size_t) tb, 0.0f); pk.assign ((size_t) tb, 0); ps.assign ((size_t) tb, 0.0f);
        la = (int) (sr * 0.002f); for (int c = 0; c < 2; ++c) { look[c].prepare (la + 8); lp1[c].setLP (2200.0f, sr); lp2[c].setLP (2200.0f, sr); spl[c].setLP (1800.0f, sr); dc[c].prepare (sr); }
        fa = onePoleCoef (0.0005f, sr); fr = onePoleCoef (0.015f, sr); sa = onePoleCoef (0.09f, sr); sr2 = onePoleCoef (0.2f, sr); ga = onePoleCoef (0.0012f, sr); gr = onePoleCoef (0.04f, sr); slow20 = onePoleCoef (0.02f, sr);
        bd.bandPass (250.0f, 1.0f, sr); for (int c = 0; c < 2; ++c) { boomF[c].copyCoefs (bd); thumpF[c].bandPass (115.0f, 1.1f, sr); }
        lastBody = -9.0f; setBody (1.0f); clear();
    }
    void clear()
    {
        smooth.clear(); tuner.clear(); std::fill (G.begin(), G.end(), 0.0f); std::fill (off.begin(), off.end(), 0.0f); std::fill (lm.begin(), lm.end(), 0.0f); std::fill (sq.begin(), sq.end(), 0.0f);
        for (int c = 0; c < 2; ++c) { look[c].clear(); lp1[c].reset(); lp2[c].reset(); spl[c].reset(); dc[c].reset(); boomF[c].reset(); thumpF[c].reset(); hpF[c].reset(); b1[c].reset(); b2[c].reset(); shF[c].reset(); }
        w = 0; tf = 0; for (int c = 0; c < 2; ++c) { dlp1[c].reset(); dlp2[c].reset(); } fast = slow = 0.0f; tg = 1.0f; be = bs = te = ts = bw = tw2 = pluckHold = 0.0f; use[0] = use[1] = 1.0f; for (auto& q : loE) q = -90.0f; for (auto& q : hiE) for (float& z : q) z = -90.0f; fc = 0;
    }
    int latencyA() const { return N + la; }          // smoothing and touch
    int latencyTune() const { return 4096 * S; }

    void startLearning() { learning = true; heard = 0.0f; cnt = 0; loudSum.clear(); boomSum = 0.0; boomN = 0.0; }
    float learnProgress() const { return learning ? std::min (1.0f, heard / 10.0f) : (profile.learned ? 1.0f : 0.0f); }
    bool isLearning() const { return learning; }
    void forget() { profile.learned = false; learning = false; cnt = 60; }

    // keeps the working level (input samples, before everything)
    void measure (const float* L, const float* R, int n)
    {
        for (int i = 0; i < n; ++i) if (loudSum.push (L[i], R[i])) { if (learning) heard += 0.4f; if (learning || ! profile.learned) { const float want = clampf (-21.0f - loudSum.value(), -24.0f, 48.0f); goal = want; if (loudSum.blocks() <= 2 && ! settled) { profile.gainDb = want; settled = true; } } }
        if (learning || ! profile.learned) { if (goal > -90.0f) profile.gainDb += (1.0f - std::exp (-(float) n / (sr * (learning ? 0.4f : 1.5f)))) * (goal - profile.gainDb); }
        if (learning && heard >= 10.0f) { learning = false; profile.learned = true; if (goal > -90.0f) profile.gainDb = goal; }
    }
    void prepareLoudness() { loudSum.prepare (sr); goal = -100.0f; settled = false; }

    // Smooth + Squeak + Touch + Body + Boom + Round, in place
    void process (float* L, float* R, int n, const WarmParams& p)
    {
        if (std::abs (p.body - lastBody) > 0.004f) setBody (p.body);
        smooth.process (L, R, n, [&] (Cf* a) { smoothFrame (a, p); });
        const float g = dbToGain (profile.gainDb), ig = 1.0f / g;
        for (int i = 0; i < n; ++i)
        {
            float x[2] = { L[i], R[i] }, hi[2], lo[2], h = 0.0f;
            for (int c = 0; c < 2; ++c) { lo[c] = lp2[c].lp (lp1[c].lp (x[c])); hi[c] = x[c] - lo[c]; h = std::max (h, std::abs (hi[c])); look[c].write (w, x[c]); }
            // TOUCH: only the highs of an attack are held back, the note itself stays
            h *= g; fast += (h > fast ? fa : fr) * (h - fast); slow += (h > slow ? sa : sr2) * (h - slow);
            const float over = h + fast > 1.0e-5f ? 20.0f * std::log10 ((fast + 1.0e-6f) / (slow + 1.0e-5f)) - 5.0f : 0.0f, t = over > 0.0f ? dbToGain (-std::min (11.0f, over * 0.8f) * 1.35f * p.touch) : 1.0f; tg += (t < tg ? ga : gr) * (t - tg);
            float y[2]; for (int c = 0; c < 2; ++c) { const float d = look[c].at (w - la); dl[c][0] = d; const float l2 = dlp2[c].lp (dlp1[c].lp (d)); y[c] = l2 + (d - l2) * tg; }
            ++w;
            // BODY and BOOM (all at 0 = exactly the recording)
            for (float& u : use) u += slow20 * (p.touch + p.body + p.boom + p.round > 0.002f ? 1.0f - u : -u);
            float q[2], th[2], e = 0.0f, e2 = 0.0f;
            for (int c = 0; c < 2; ++c) { y[c] = b2[c].process (b1[c].process (hpF[c].process (y[c]))); q[c] = boomF[c].process (y[c]); th[c] = thumpF[c].process (y[c]); e += 0.5f * q[c] * q[c]; e2 += 0.5f * th[c] * th[c]; }
            be += slow20 * (e * g * g - be); te += slow20 * (e2 * g * g - te); if ((w & 15) == 0) { const float ob = 10.0f * std::log10 (be + 1.0e-12f) - profile.boom, ot = 10.0f * std::log10 (te + 1.0e-12f) - profile.boom; bw = std::min (0.55f * std::min (1.5f, p.boom), 0.07f * p.boom * std::max (0.0f, ob + 1.0f)); tw2 = std::min (0.8f, 0.06f * std::max (0.0f, p.boom - 1.0f) * std::max (0.0f, ot + 6.0f)); boomNow = be; }
            bs += slow20 * (bw - bs); ts += slow20 * (tw2 - ts);
            for (int c = 0; c < 2; ++c)
            {
                float z = shF[c].process (y[c] - q[c] * bs - th[c] * ts);
                // ROUND: soft even and odd warmth, highs are kept out of it so it never gets fizzy
                const float l2 = spl[c].lp (z), h2 = z - l2; if (p.round > 0.001f) { const float dr = 2.2f * (0.6f + 0.4f * std::max (1.0f, p.round)) * g, b = 0.18f, tb = 0.178081f, v = (std::tanh (l2 * dr + b) - tb) / dr / (1.0f - tb * tb); z = l2 + std::min (1.0f, 0.65f * p.round) * (v - l2) + h2; }
                const float d = dl[c][0], o = dc[c].process (z); (c ? R : L)[i] = d + (o - d) * use[c];
            }
        }
        if (be > 1.0e-7f) { const double k = std::min (boomN + n, (double) sr * 10.0); if (learning) { boomSum += (double) be * n; boomN += n; profile.boom = 10.0f * std::log10 ((float) (boomSum / boomN) + 1.0e-12f); } else if (! profile.learned) { (void) k; const float lin = std::pow (10.0f, profile.boom * 0.1f); profile.boom = 10.0f * std::log10 (lin + (1.0f - std::exp (-(float) n / (sr * 12.0f))) * (be - lin) + 1.0e-12f); } }
    }

    // moves every tone by the few cents its own note is off. Nothing is cut or stretched, so timing and touch stay.
    // 'behind' = how many samples this signal lies behind what the listener hears
    void tune (float* L, float* R, int n, const Listener& ear, int behind, float amount)
    {
        tuner.process (L, R, n, [&] (Cf* a) { ++tf; tuneFrame (a, ear, tf * 512 * S - 2048 * S - behind, amount); });
    }
private:
    void setBody (float amount)
    {
        lastBody = amount; const float a = clampf (amount, 0.0f, 2.0f);
        Biquad h, p, q, s; h.highPass (20.0f + 55.0f * std::min (1.0f, a), 0.7f, sr); p.peak (760.0f, 0.75f, 5.5f * a, sr); q.peak (430.0f, 0.9f, 1.5f * a, sr); s.highShelf (2800.0f, -3.0f * a, sr);
        for (int c = 0; c < 2; ++c) { hpF[c].copyCoefs (h); b1[c].copyCoefs (p); b2[c].copyCoefs (q); shF[c].copyCoefs (s); dlp1[c].setLP (2200.0f, sr); dlp2[c].setLP (2200.0f, sr); }
        auto mag = [] (const Biquad& b, float wn) { const Cf z = std::polar (1.0f, -wn), z2 = z * z; return std::norm (b.b0 + b.b1 * z + b.b2 * z2) / std::norm (1.0f + b.a1 * z + b.a2 * z2); };
        for (int k = 0; k < B; ++k) { const float wn = kPi * (float) k / (float) (B - 1); eq[(size_t) k] = 10.0f * std::log10 (mag (h, wn) * mag (p, wn) * mag (q, wn) * mag (s, wn) + 1.0e-9f); }
    }

    // one round: ringing tones that stick out of their surroundings + moments that are sharper than this guitar usually is
    void harsh (const std::vector<float>& lev, const float* bl, const float* ref, float amt, std::vector<float>& add)
    {
        cum[0] = 0.0f; for (int k = 0; k < B; ++k) cum[(size_t) k + 1] = cum[(size_t) k] + lev[(size_t) k];
        float ex[Profile::bands]; for (int b = 0; b < Profile::bands; ++b) ex[b] = std::max (0.0f, bl[b] - ref[b] - 4.0f);
        for (int k = 0; k < B; ++k)
        {
            const float lf = logf1[(size_t) k], wt = clampf (lf - 9.7313f, 0.0f, 1.0f); float red = 0.0f;
            if (wt > 0.0f) { const int a = std::max (1, (int) ((float) k * 0.78f)), b = std::min (B - 1, (int) ((float) k * 1.28f)); red = 0.55f * std::max (0.0f, lev[(size_t) k] - (cum[(size_t) b + 1] - cum[(size_t) a]) / (float) (b - a + 1) - 13.0f) * wt; }
            const float b = 4.0f * (lf - 10.55075f) - 0.5f; if (b > -1.0f && b < (float) Profile::bands) { const int i = (int) std::floor (b); const float u = b - (float) i; float e = 0.0f; if (i >= 0) e += (1.0f - u) * ex[i]; if (i + 1 < Profile::bands) e += u * ex[i + 1]; red += 0.6f * e; }
            add[(size_t) k] -= std::min (12.0f, red) * amt;
        }
    }
    void bandLevels (const std::vector<float>& power, float* bl) const
    {
        const float hz = sr / (float) N; for (int b = 0; b < Profile::bands; ++b) { const float f0 = 1500.0f * std::exp2 ((float) b * 0.25f), f1 = 1500.0f * std::exp2 ((float) (b + 1) * 0.25f); float s = 0.0f; for (int k = (int) (f0 / hz); k < std::min (B, (int) (f1 / hz)); ++k) s += power[(size_t) k]; bl[b] = 10.0f * std::log10 (s + 1.0e-9f); }
    }

    void smoothFrame (Cf* a, const WarmParams& p)
    {
        const float g2 = dbToGain (profile.gainDb) * dbToGain (profile.gainDb) * 0.25f / (float) (S * S); float e = 0.0f, low = 0.0f; const float hz = sr / (float) N;
        for (int k = 0; k < B; ++k) { const float q = (std::norm (a[k]) + std::norm (a[(N - k) & (N - 1)])) * g2; Q[(size_t) k] = q; P[(size_t) k] = 10.0f * std::log10 (q + 1.0e-9f); e += q; if ((float) k * hz > 80.0f && (float) k * hz < 1100.0f) low += q; tgt[(size_t) k] = 0.0f; }
        const float fl = 10.0f * std::log10 (e + 1.0e-9f); float bl[Profile::bands]; bandLevels (Q, bl);
        if (fl > -25.0f)
        { // slowly learns what is normal for this guitar
            if (learning || ! profile.learned)
            {
                ++cnt; const float st = learning ? std::max (0.12f, 6.0f / (1.0f + 0.12f * (float) cnt)) : std::max (0.03f, 1.0f / (1.0f + 0.02f * (float) cnt));
                profile.gate += st * (fl > profile.gate ? 0.3f : -0.7f);
                if (fl > profile.gate) for (int b = 0; b < Profile::bands; ++b) profile.band[b] += st * (bl[b] > profile.band[b] ? 0.6f : -0.4f);
            }
        }
        if (p.smooth > 0.001f && fl > -50.0f)
        {
            harsh (P, bl, profile.band, 1.3f * p.smooth, tgt);
            // and once more as it will be after Body, so the ringing it lifts goes down again
            float bl2[Profile::bands], ref2[Profile::bands]; for (int k = 0; k < B; ++k) { const float l = P[(size_t) k] + tgt[(size_t) k] + eq[(size_t) k]; P[(size_t) k] = l; Q[(size_t) k] = std::pow (10.0f, l * 0.1f); }
            bandLevels (Q, bl2); for (int b = 0; b < Profile::bands; ++b) { const int k = (int) (1500.0f * std::exp2 (((float) b + 0.5f) * 0.25f) / hz); ref2[b] = profile.band[b] + (k < B ? eq[(size_t) k] : 0.0f) + 0.5f; }
            harsh (P, bl2, ref2, p.smooth, tgt);
        }
        // SQUEAK: something high and loud appears while the low strings are not being plucked
        const float lowDb = 10.0f * std::log10 (low + 1.0e-9f); float mid3[3] = {}; { const float ed[4] = { 1400.0f, 2400.0f, 4000.0f, 7500.0f }; for (int j = 0; j < 3; ++j) { float s = 0.0f; for (int k = (int) (ed[j] / hz); k < std::min (B, (int) (ed[j + 1] / hz)); ++k) { const float v = (std::norm (a[k]) + std::norm (a[(N - k) & (N - 1)])) * g2; s += v; } mid3[j] = 10.0f * std::log10 (s + 1.0e-9f); } }
        float sqAmt[3] = {}; { float lowOld = 0.0f; for (int j = 3; j < 7; ++j) lowOld = j == 3 ? loE[(fc - j) & 31] : std::min (lowOld, loE[(fc - j) & 31]); const float pluck = clampf ((lowDb - lowOld - 2.5f) / 4.0f, 0.0f, 1.0f); pluckHold = std::max (pluck, pluckHold - 0.22f); for (int j = 0; j < 3; ++j) { float v[24]; for (int i = 0; i < 24; ++i) v[i] = hiE[j][(fc - 2 - i) & 31]; std::nth_element (v, v + 9, v + 24); sqAmt[j] = clampf ((mid3[j] - v[9] - 4.0f) * 1.8f, 0.0f, 24.0f) * (1.0f - pluckHold) * p.squeak * (mid3[j] > lowDb - 42.0f ? 1.0f : 0.0f); } }
        loE[fc & 31] = lowDb; for (int j = 0; j < 3; ++j) hiE[j][fc & 31] = mid3[j]; ++fc; if (fc > 1000000) fc = 32 + (fc & 31);
        if (p.squeak > 0.001f) for (int k = (int) (1200.0f / hz); k < B; ++k) { const float f = (float) k * hz, u = f < 1900.0f ? 0.0f : (f < 5200.0f ? (f < 3100.0f ? (f - 1900.0f) / 1200.0f : 1.0f + (f - 3100.0f) / 2100.0f) : 2.0f); const int i = std::min (1, (int) u); const float s = sqAmt[i] + (u - (float) i) * (sqAmt[i + 1] - sqAmt[i]), in = clampf ((f - 1200.0f) / 400.0f, 0.0f, 1.0f); tgt[(size_t) k] -= s * in; }
        double used = 0.0; int c2 = 0;
        for (int k = 0; k < B; ++k)
        {
            float s = 0.0f; int c = 0; for (int j = std::max (0, k - 2); j <= std::min (B - 1, k + 2); ++j) { s += tgt[(size_t) j]; ++c; } s /= (float) c;
            G[(size_t) k] += (s < G[(size_t) k] ? 0.75f : 0.18f) * (s - G[(size_t) k]); const float g = G[(size_t) k] > -0.01f ? 1.0f : dbToGain (std::max (-40.0f, G[(size_t) k]));
            a[k] *= g; if (k > 0 && k < N / 2) a[N - k] *= g; if ((float) k * hz > 1000.0f && (float) k * hz < 8000.0f) { used += G[(size_t) k]; ++c2; }
        }
        reductionDb += 0.1f * ((float) (used / std::max (1, c2)) - reductionDb);
    }

    void tuneFrame (Cf* a, const Listener& ear, int64_t centre, float amount)
    {
        const int n = 4096 * S, b = n / 2 + 1, Ha = 512 * S; const int64_t t = centre / Ha;
        for (int k = 0; k < b; ++k) mg[(size_t) k] = std::sqrt (0.5f * (std::norm (a[k]) + std::norm (a[(n - k) & (n - 1)])));
        int np = 0; for (int k = 2; k < b - 2; ++k) if (mg[(size_t) k] > mg[(size_t) k - 1] && mg[(size_t) k] >= mg[(size_t) k + 1] && mg[(size_t) k] > mg[(size_t) k - 2] && mg[(size_t) k] >= mg[(size_t) k + 2]) pk[(size_t) np++] = k; if (! np) pk[(size_t) np++] = 2;
        float mx = 0.0f, rg[Listener::nn], dv[Listener::nn], f0[Listener::nn]; for (int k = 0; k < Listener::nn; ++k) { rg[k] = ear.ring (k, t); mx = std::max (mx, rg[k]); dv[k] = ear.offTune (k); f0[k] = hzOf ((float) (k + Listener::lo) + dv[k] / 100.0f); }
        int act[Listener::nn], na = 0; for (int k = 0; k < Listener::nn; ++k) if (rg[k] > 1.0e-6f && rg[k] >= 0.04f * mx) act[na++] = k;
        for (int i = 0; i < np; ++i)
        {
            const int p = pk[(size_t) i]; const float la2 = std::log (mg[(size_t) p - 1] + 1e-9f), lb = std::log (mg[(size_t) p] + 1e-9f), lc = std::log (mg[(size_t) p + 1] + 1e-9f), den = std::min (-1.0e-4f, la2 - 2 * lb + lc), f = ((float) p + clampf (0.5f * (la2 - lc) / den, -0.5f, 0.5f)) * sr / (float) n;
            ps[(size_t) i] = 0.0f; if (mg[(size_t) p] < 1.0e-6f || f < 20.0f || f > 2600.0f) continue; float best = 0.0f, c = 0.0f;
            for (int q = 0; q < na; ++q) { const int k = act[q]; const int m = (int) std::lround (f / f0[k]); if (m < 1 || m > 16) continue; const float far = std::abs (1200.0f * std::log2 (f / (f0[k] * (float) m))); if (far >= 28.0f) continue; const float s = rg[k] / std::pow ((float) m, 1.1f) * (1.0f - far / 28.0f); if (s > best) { best = s; c = dv[k]; } }
            c *= amount; const float df = f * (std::exp2 (-c / 1200.0f) - 1.0f); float v = off[(size_t) p] + kTwoPi * df * (float) Ha / sr; if (mg[(size_t) p] > 2.5f * lm[(size_t) p] || amount < 0.001f) v = 0.0f; v -= kTwoPi * std::floor (v / kTwoPi + 0.5f); ps[(size_t) i] = sanitize (v);
        }
        int q = 0; for (int k = 0; k < b; ++k) { while (q + 1 < np && k > (pk[(size_t) q] + pk[(size_t) q + 1]) / 2) ++q; const float v = ps[(size_t) q]; no[(size_t) k] = v; if (v != 0.0f && k > 0 && k < n / 2) { const Cf r = std::polar (1.0f, v); a[k] *= r; a[n - k] *= std::conj (r); } }
        std::swap (off, no); std::copy (mg.begin(), mg.begin() + b, lm.begin());
    }

    float sr = 48000.0f; int S = 1, N = 2048, B = 1025, la = 96;
    Stft smooth, tuner;
    std::vector<float> G, P, Q, tgt, eq, cum, sq, gl, logf1, off, no, lm, mg, ps; std::vector<int> pk;
    Loudness loudSum; float goal = -100.0f, heard = 0.0f; bool learning = false, settled = false; int cnt = 0; double boomSum = 0.0, boomN = 0.0; float boomNow = 0.0f;
    History look[2]; OnePole lp1[2], lp2[2], dlp1[2], dlp2[2], spl[2]; DcBlock dc[2]; float dl[2][1] {}, use[2] { 1.0f, 1.0f };
    float fast = 0, slow = 0, tg = 1, fa = 0, fr = 0, sa = 0, sr2 = 0, ga = 0, gr = 0, slow20 = 0, be = 0, bs = 0, te = 0, ts = 0, bw = 0, tw2 = 0, lastBody = -9; int64_t w = 0, tf = 0;
    Biquad bd, boomF[2], thumpF[2], hpF[2], b1[2], b2[2], shF[2];
    float loE[32] {}, hiE[3][32] {}, pluckHold = 0.0f; int fc = 0;
};
} // namespace gz
