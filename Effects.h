#pragma once
// EFFECTS: one at a time, played from the notes the listener hears.
#include "Listener.h"
#include "Strings.h"

namespace gz
{
enum Fx { fxOff = 0, fxMusicBox, fxMemory, fxHalo, fxRumble, fxAir, fxBackwards, fxTape, fxCount };

inline float around50 (float v, float octavesPer50 = 2.0f) { return std::exp2 ((v - 50.0f) / 50.0f * octavesPer50); }   // 50 = 1

// clean sine for a phase 0..1
inline float sine (float p) { p -= std::floor (p); const float x = p < 0.5f ? p * 4.0f - 1.0f : 3.0f - p * 4.0f, x2 = x * x; return -x * (1.5707963f + x2 * (-0.6459641f + x2 * (0.0796926f + x2 * (-0.0046817f + x2 * 0.00016044f)))); }

class Effects
{
public:
    void prepare (float sampleRate, int lookahead)
    {
        sr = sampleRate; ahead = lookahead; teeth.prepare (sr); tape.prepare ((int) (sr * 0.2f));
        for (int c = 0; c < 2; ++c)
        {
            bx[c][0].peak (620, 3, 3, sr); bx[c][1].peak (1350, 1.2f, 2, sr); bx[c][2].highPass (450, 0.7f, sr); bx[c][3].highShelf (6000, -5, sr);
            hl[c][0].highPass (180, 0.7f, sr); hl[c][1].lowPass (1800, 0.7f, sr); rb[c][0].highPass (55, 0.7f, sr); rb[c][1].lowPass (750, 0.7f, sr);
            ar[c][0].highPass (200, 0.7f, sr); ar[c][1].lowPass (1300, 0.7f, sr); ar[c][2].copyCoefs (ar[c][0]); ar[c][3].copyCoefs (ar[c][1]);
        }
        tpH.highPass (90, 0.7f, sr); growlN.bandPass (190, 0.7f, sr); clear();
    }
    void clear()
    {
        teeth.clear(); tape.clear(); rng = Rng (77u); for (auto& c : bx) for (auto& b : c) b.reset(); for (auto& c : hl) for (auto& b : c) b.reset(); for (auto& c : rb) for (auto& b : c) b.reset(); for (auto& c : ar) for (auto& b : c) b.reset(); for (auto& b : sh) b.reset();
        for (int k = 0; k < Listener::nTone; ++k) { e1[k] = e2[k] = held[k] = low2[k] = 0.0f; ph[k] = rng.uni(); for (int j = 0; j < 8; ++j) vp[k][j] = rng.uni(); for (auto& b : nb[k]) b.reset(); }
        frameAt = -1; dipAt = -1; sinceTooth = -2000000; nMem = 0; step = 0; memNext = 0.0; slow = 1.0f; quietFor = 1.0e9f; pedal = 1.0f; age = 9.0f; lastPhrase = -1000000; enSeen = 0; dr[0] = Drift(); dr[1] = Drift(); dr[2] = Drift(); tpH.reset(); tpL.reset(); lastTone = -1.0f; lastBand = -1; w = 0; growlN.reset(); shPrev = -999.0f;
        dr[0].prepare (sr, 0.8f, rng); dr[1].prepare (sr, 7.0f, rng); dr[2].prepare (sr, 1.3f, rng);
    }

    // a pluck that will be heard in 'wait' samples
    void pluck (const Pluck& p, int wait, int type, const float* k, float offAll)
    {
        if (p.count > 0) { mem[nMem % 16] = p.note[0]; ++nMem; if (nMem > 100000) nMem = 16 + nMem % 16; quietFor = (float) -wait; }
        if (type == fxMusicBox && p.sure)
        {
            const int w0 = wait + (int) (sr * 0.006f); if (w0 - 0 < sinceTooth + (int) (sr * 0.15f) && sinceTooth > -1000000) return; sinceTooth = w0;
            strike (p.sureNote, 0.30f * std::pow (p.sureAmp / 0.16f, 0.4f), w0, k[2], around50 (k[1]), offAll);
        }
    }

    // guitar = the tuned guitar at working level. o = song position. Returns true while something can still sound.
    void process (int type, const float* k, const float* gl, const float* gr, float* L, float* R, int n, int64_t o, const Listener& ear, float offAll)
    {
        for (int i = 0; i < n; ++i) L[i] = R[i] = 0.0f;
        if (sinceTooth > -1000000) sinceTooth -= n;
        switch (type)
        {
            case fxMusicBox: teeth.render (L, R, n, 0.07f, rng); wood (L, R, n); break;
            case fxMemory:   memory (k, L, R, n, offAll); break;
            case fxHalo:     halo (k, L, R, n, o, ear, offAll); break;
            case fxRumble:   rumble (k, L, R, n, o, ear, offAll); break;
            case fxAir:      air (k, L, R, n, o, ear, offAll); break;
            case fxTape:     wornTape (k, gl, gr, L, R, n); break;
            default: return;
        }
        const float t = k[3] ; const float tone = type == fxHalo ? k[2] : t; if (std::abs (tone - shPrev) > 0.2f) { shPrev = tone; for (auto& b : sh) { Biquad q; q.highShelf (type == fxRumble ? 250.0f : (type == fxMusicBox || type == fxMemory ? 2200.0f : 700.0f), (tone - 50.0f) * 0.24f, sr); b.copyCoefs (q); } }
        for (int i = 0; i < n; ++i) { L[i] = sh[0].process (L[i]); R[i] = sh[1].process (R[i]); }
    }
    void typeChanged() { const Rng keep = rng; clear(); rng = keep; }

private:
    void strike (int note, float amp, int wait, float octave, float ring, float offAll)
    {
        int m = note + 12; const int base = octave < 33.0f ? 69 : (octave > 67.0f ? 93 : 81); while (m < base) m += 12; while (m > base + 17) m -= 12;
        teeth.quiet ((float) m, wait, 2.5f, true, 2); teeth.tooth (hzOf ((float) m + offAll / 100.0f), amp, (float) m, wait, 0.5f + 0.28f * std::sin ((float) m * 1.3f), ring);
    }
    void wood (float* L, float* R, int n) { for (int i = 0; i < n; ++i) { float* q[2] = { L + i, R + i }; for (int c = 0; c < 2; ++c) *q[c] = bx[c][3].process (bx[c][2].process (bx[c][1].process (bx[c][0].process (*q[c])))); } }

    // remembers your last notes and plays them back in the gaps, never in quite the same order
    void memory (const float* k, float* L, float* R, int n, float offAll)
    {
        quietFor += (float) n; memNext -= n; const int size = 3 + (int) (k[0] * 0.1301f);
        if (memNext <= 0.0)
        {
            const int have = std::min (nMem, size); if (have > 3 && quietFor < sr * 5.0f && rng.uni() > 0.22f) { const int a = mem[(nMem - 1 - (step * 3 + rng.range (2)) % have) & 15]; const float fade = clampf (1.4f - quietFor / (sr * 4.0f), 0.0f, 1.0f); strike (a, (0.22f + 0.10f * rng.uni()) * fade, 8, rng.uni() > 0.8f ? 80.0f : 50.0f, around50 (k[2]), offAll); }
            ++step; slow = step % 16 > 11 ? slow * 1.09f : 1.0f; memNext = sr * 0.2206 / around50 (k[1] + 5.0f, 1.5f) * slow * (0.985 + 0.03 * rng.uni());
        }
        teeth.render (L, R, n, 0.07f, rng); wood (L, R, n);
    }

    // single soft tones, one per note. A neighbouring new note stops the old one, so nothing beats.
    void halo (const float* k, float* L, float* R, int n, int64_t o, const Listener& ear, float offAll)
    {
        const int64_t f = o / ear.toneHop(); const float keep = std::pow (0.9925f, 1.0f / around50 (k[1] - 10.0f)); constexpr int top = 43;
        if (f != frameAt) { frameAt = f; float now[top + 3]; for (int j = 0; j < top + 3; ++j) now[j] = ear.level (j, f); for (int j = 0; j < top; ++j) { held[j] = std::max (now[j], held[j] * keep); for (int d : { -2, -1, 1, 2 }) if (j + d >= 0 && now[j + d] > 1.3f * now[j] && now[j + d] > 0.004f) held[j] *= 0.8f; } }
        const float ca = onePoleCoef (0.28f * around50 (k[0] + 10.0f), sr), cr = onePoleCoef (0.25f, sr), wide = 0.3f * k[3] / 50.0f;
        for (int j = 0; j < top; ++j)
        {
            if (held[j] < 1.0e-6f && e2[j] < 1.0e-6f) continue; const float hz = hzOf ((float) (j + Listener::lo) + offAll / 100.0f), fr = hz / sr, tilt = std::pow (std::min (1.0f, 260.0f / hz), 0.35f), pan = clampf (0.5f + wide * (2.0f * (float) (j * 7 % 12) / 11.0f - 1.0f), 0.0f, 1.0f), gL = std::cos (pan * 1.5708f), gR = std::sin (pan * 1.5708f);
            const float a0 = std::pow (e2[j] + 1.0e-7f, 0.7f); for (int i = 0; i < n; ++i) { e1[j] += (held[j] > e1[j] ? ca : cr) * (held[j] - e1[j]); e2[j] += ca * (e1[j] - e2[j]); } const float a1 = std::pow (e2[j] + 1.0e-7f, 0.7f);
            for (int i = 0; i < n; ++i) { ph[j] += fr; if (ph[j] >= 1.0f) ph[j] -= 1.0f; const float s = (a0 + (a1 - a0) * (float) (i + 1) / (float) n) * tilt * (sine (ph[j]) + 0.16f * sine (2.0f * ph[j]) + 0.05f * sine (3.0f * ph[j])); L[i] += s * gL; R[i] += s * gR; }
        }
        for (int i = 0; i < n; ++i) { L[i] = hl[0][1].process (hl[0][0].process (L[i])); R[i] = hl[1][1].process (hl[1][0].process (R[i])); }
    }

    float levelAt (const Listener& ear, int j, int64_t o) const { const int H = ear.toneHop(); const int64_t f = o / H; const float u = (float) (o - f * H) / (float) H; return ear.level (j, f) * (1.0f - u) + ear.level (j, f + 1) * u; }

    // only the low end, bowed, with growl
    void rumble (const float* k, float* L, float* R, int n, int64_t o, const Listener& ear, float offAll)
    {
        // a new phrase starts: dip quickly, then rise
        { const int64_t have = ear.energyFrames(); if (enSeen < have - 200) enSeen = have - 200; while (enSeen < have - 2) { const int64_t at = enSeen * ear.energyHop(); if (ear.rises (enSeen, 5.0f) && (float) (at - lastPhrase) > 1.9f * sr) { lastPhrase = at; dipAt = at - (int64_t) (0.12f * sr); } ++enSeen; } if (dipAt >= 0 && o >= dipAt) { age = 0.0f; dipAt = -1; } }
        const float depth = k[1] / 55.0f, move = k[2] / 35.0f, drive = 7.0f * around50 (k[0] + 5.0f, 1.6f), floorDb = -8.0f * move;
        const float aa = onePoleCoef (0.22f, sr), ar0 = onePoleCoef (1.0f, sr), ab = onePoleCoef (0.3f, sr), br = onePoleCoef (0.9f, sr), down = onePoleCoef (0.07f, sr), up = onePoleCoef (0.03f, sr);
        for (int j = 0; j < 28; ++j)
        {
            const float t0 = levelAt (ear, j, o); float& a = e1[j]; float& a2 = e2[j]; float& b = held[j]; float& b2 = low2[j]; if (std::max (std::max (t0, a2), b2) < 1.0e-6f) continue;
            const float f = hzOf ((float) (j + Listener::lo) + offAll / 100.0f) / sr; static const float de[4] = { -1.0f, -0.3333f, 0.3333f, 1.0f }; float inc[8]; for (int q = 0; q < 4; ++q) { inc[q] = f * std::exp2 (de[q] * 7.0f / 1200.0f); inc[4 + q] = 0.5f * f * std::exp2 (de[q] * 6.0f / 1200.0f); }
            for (int i = 0; i < n; ++i)
            {
                a += (t0 > a ? aa : ar0) * (t0 - a); a2 += aa * 2.0f * (a - a2); b += (t0 > b ? ab : br) * (t0 - b); b2 += ab * 2.0f * (b - b2);
                float q[8]; for (int z = 0; z < 8; ++z) { vp[j][z] += inc[z]; if (vp[j][z] >= 1.0f) vp[j][z] -= 1.0f; q[z] = sine (vp[j][z]); }
                const float bb = j < 24 ? 0.8f * depth * b2 : 0.0f; L[i] += a2 * (0.4f * q[0] + 0.3f * q[1] + 0.15f * q[2] + 0.1f * q[3]) + bb * (0.4f * q[4] + 0.3f * q[5] + 0.15f * q[6] + 0.1f * q[7]); R[i] += a2 * (0.1f * q[0] + 0.15f * q[1] + 0.3f * q[2] + 0.4f * q[3]) + bb * (0.1f * q[4] + 0.15f * q[5] + 0.3f * q[6] + 0.4f * q[7]);
            }
        }
        for (int i = 0; i < n; ++i)
        {
            age += 1.0f / sr; const float u = clampf ((age - 0.25f) / 0.9f, 0.0f, 1.0f), want = (i & 15) == 0 ? (wantDip = dbToGain (floorDb * (1.0f - u))) : wantDip; pedal += (want < pedal ? down : up) * (want - pedal);
            const float no = growlN.process (rng.bi()) * 0.5f * (std::abs (L[i]) + std::abs (R[i])), g = pedal * (1.0f + 0.12f * move * dr[2].next (rng)) * (7.0f / drive) * std::pow (drive / 7.0f, 0.55f);
            L[i] = rb[0][1].process (rb[0][0].process (g * std::tanh (drive * (L[i] + no)) / 7.0f)); R[i] = rb[1][1].process (rb[1][0].process (g * std::tanh (drive * (R[i] + no)) / 7.0f));
        }
    }

    // breath that blows the same notes, dark and long
    void air (const float* k, float* L, float* R, int n, int64_t o, const Listener& ear, float offAll)
    {
        const float ca = onePoleCoef (0.18f * around50 (k[1] + 10.0f), sr), cr = onePoleCoef (2.0f * around50 (k[2] - 15.0f, 1.6f), sr), breath = k[0] / 40.0f, toneG = 0.035f * clampf (1.8f - 0.8f * breath, 0.2f, 1.8f);
        const int bandKey = (int) std::lround (offAll); if (bandKey != lastBand) { lastBand = bandKey; for (int j = 0; j < 44; ++j) { const float hz = hzOf ((float) (j + Listener::lo) + offAll / 100.0f); Biquad a, b; a.bandPass (hz, 30, sr); b.bandPass (hz, 12, sr); nb[j][0].copyCoefs (a); nb[j][1].copyCoefs (b); nb[j][2].copyCoefs (a); nb[j][3].copyCoefs (b); } }
        for (int j = 18; j < 43; ++j)
        {
            const float t0 = ear.level (j, o / ear.toneHop()); if (t0 < 1.0e-6f && e1[j] < 1.0e-6f) continue; const float hz = hzOf ((float) (j + Listener::lo) + offAll / 100.0f), wt = std::pow (std::min (1.0f, 300.0f / hz), 0.6f), fr = hz / sr;
            for (int i = 0; i < n; ++i) { e1[j] += (t0 > e1[j] ? ca : cr) * (t0 - e1[j]); ph[j] += fr; if (ph[j] >= 1.0f) ph[j] -= 1.0f; const float t = toneG * sine (ph[j]), g = wt * e1[j]; L[i] += g * (breath * nb[j][1].process (nb[j][0].process (rng.bi())) + t); R[i] += g * (breath * nb[j][3].process (nb[j][2].process (rng.bi())) + t); }
        }
        for (int i = 0; i < n; ++i) { float* q[2] = { L + i, R + i }; for (int c = 0; c < 2; ++c) *q[c] = ar[c][3].process (ar[c][2].process (ar[c][1].process (ar[c][0].process (*q[c])))); }
    }

    // a worn cassette: slow drift, a little flutter, dull and soft. No hiss.
    void wornTape (const float* k, const float* gl, const float* gr, float* L, float* R, int n)
    {
        if (std::abs (k[2] - lastTone) > 0.2f) { lastTone = k[2]; Biquad q; q.lowPass (3000.0f * around50 (80.0f - k[2], 1.2f), 0.7f, sr); tpL.copyCoefs (q); }
        const float wob = 0.0020f * k[0] / 35.0f, flu = 0.00006f * k[1] / 20.0f, drop = 0.25f * k[2] / 30.0f;
        for (int i = 0; i < n; ++i)
        {
            const float m = tpL.process (tpH.process (0.5f * (gl[i] + gr[i]))); tape.write (w, std::tanh (3.0f * m) / 3.0f);
            const double d = sr * (0.008 + std::max (-0.0075f, wob * dr[0].next (rng) + flu * dr[1].next (rng))); const float g = 1.0f - std::min (0.7f, drop * std::max (0.0f, dr[2].next (rng)));
            L[i] = tape.read ((double) w - d - 3.0) * g; R[i] = tape.read ((double) w - d - 3.0 - sr * 0.0025) * g; ++w;
        }
    }

    float sr = 48000.0f; int ahead = 0; Rng rng { 77u };
    StringBank teeth; Biquad bx[2][4], hl[2][2], rb[2][2], ar[2][4], sh[2], nb[Listener::nTone][4], tpH, tpL, growlN;
    History tape; int64_t w = 0; Drift dr[3];
    float e1[Listener::nTone] {}, e2[Listener::nTone] {}, held[Listener::nTone] {}, low2[Listener::nTone] {}, ph[Listener::nTone] {}, vp[Listener::nTone][8] {};
    int64_t frameAt = -1, lastPhrase = 0, dipAt = -1, enSeen = 0; float pedal = 1.0f, age = 9.0f, wantDip = 1.0f;
    int mem[16] {}, nMem = 0, step = 0, sinceTooth = -2000000, lastBand = -1; double memNext = 0.0; float slow = 1.0f, quietFor = 0.0f, lastTone = -1.0f, shPrev = -999.0f;
};
} // namespace gz
