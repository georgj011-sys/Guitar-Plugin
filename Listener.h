#pragma once
// LISTENER: hears the guitar a fifth of a second before you do and works out
//  - which notes ring right now (all notes explained together, overtones belong to the note that makes them)
//  - when something is plucked or strummed, and which notes were plucked
//  - how many cents every note is out of tune
// It gets the guitar at a steady working level. No memory is allocated while it runs.
#include "Fourier.h"
#include <cstring>

namespace gz
{
inline float hzOf (float note) { return 440.0f * std::exp2 ((note - 69.0f) / 12.0f); }

struct Pluck
{
    int64_t at = 0;             // sample position
    int count = 0;              // how many notes
    int note[6] {};
    float amp[6] {};
    bool sure = false;          // the strongest note passed the strict check (music box)
    int sureNote = 0; float sureAmp = 0.0f;
    float clear = 0.0f;         // how clearly it stands out (1 = certain)
    // strummed chord
    bool strum = false;
    int strings = 0; int string[6] {};
    float strumAmp = 0.0f, bass = 0.0f;
};

class Listener
{
public:
    static constexpr int lo = 38, nn = 50;          // D2 .. D#6 for "which notes ring"
    static constexpr int nTone = 63;                // D2 .. E7 for "how loud and how high exactly"
    static constexpr int K = 620;

    float sensitivity = 1.0f;                       // above 1 hears quieter plucks
    bool strumming = false;
    float boxSensitivity = 1.0f;                    // above 1 lets more unsure notes into the music box

    void prepare (float sampleRate)
    {
        sr = sampleRate; S = sr < 70000.0f ? 1 : (sr < 140000.0f ? 2 : 4);
        H = 512 * S; W = 5200 * S; N = 8192 * S; h1 = 256 * S; n1 = 1024 * S; Np = 16384 * S;
        hist.prepare (Np * 2 + 1024); f8.prepare (N); f1.prepare (n1); f16.prepare (Np);
        a8.resize ((size_t) N); a1.resize ((size_t) n1); a16.resize ((size_t) Np);
        hannW.resize ((size_t) W); for (int i = 0; i < W; ++i) hannW[(size_t) i] = 0.5f - 0.5f * std::cos (kTwoPi * (float) i / (float) W);
        hannN.resize ((size_t) N); for (int i = 0; i < N; ++i) hannN[(size_t) i] = 0.5f - 0.5f * std::cos (kTwoPi * (float) i / (float) N);
        hann1.resize ((size_t) n1); for (int i = 0; i < n1; ++i) hann1[(size_t) i] = 0.5f - 0.5f * std::cos (kTwoPi * (float) i / (float) n1);
        A.resize ((size_t) (Np / 2)); B.resize ((size_t) (Np / 2)); D.resize ((size_t) (Np / 2)); tmp.resize ((size_t) (Np / 2));
        roll.assign ((size_t) (RF * nn), 0.0f); tone.assign ((size_t) (TF * nTone), 0.0f); toneHz.assign ((size_t) (TF * nTone), 0.0f);
        logS.assign ((size_t) (8 * 172), 0.0f); flux.assign ((size_t) FF, 0.0f);
        buildTemplates(); for (auto& c : cents) c.n = 0; for (float& d : dev) d = 0.0f; devAll = 0.0f; clear();
    }

    void clear()
    {
        hist.clear(); std::fill (roll.begin(), roll.end(), 0.0f); std::fill (tone.begin(), tone.end(), 0.0f); std::fill (flux.begin(), flux.end(), 0.0f); std::fill (logS.begin(), logS.end(), 0.0f);
        for (float& q : h) q = 0.01f;
        now = 0; lastOn = -1000000; lastStrum = -1000000; nPast = 0; nStr = 0; qHead = qTail = 0; remember (dev);
        for (auto& e : en) e = -120.0f; eAcc = 0.0f; eCnt = 0; eIdx = 0; ampN = 0; fluxHas = -1; for (float& q : amps) q = 0.0f;
    }

    // starts with what is already known: how many cents each note is off
    void remember (const float* known)
    {
        for (int k = 0; k < nn; ++k) { const float d = sanitize (known[k]); Cents& c = cents[k]; dev[k] = d; c.n = d != 0.0f ? 8 : 0; for (int i = 0; i < 64; ++i) { c.c[i] = d; c.at[i] = -1000000000; } }
        float v[nn]; int m = 0; for (int k = 0; k < nn; ++k) if (cents[k].n) v[m++] = dev[k]; devAll = 0.0f; if (m > 2) { std::nth_element (v, v + m / 2, v + m); devAll = v[m / 2]; }
    }

    int scale() const { return S; }
    int lookahead() const { return 9984 * S; }       // after this many samples a pluck has been worked out
    int hop() const { return H; }
    int toneHop() const { return 2 * H; }
    int64_t position() const { return now; }

    float ring (int k, int64_t frame) const          // how strongly note lo + k rings
    {
        if (k < 0 || k >= nn || frame < 0 || frame * H + W / 2 > now || frame * H + (int64_t) (RF - 8) * H < now) return 0.0f;
        return roll[(size_t) ((frame & (RF - 1)) * nn + k)];
    }
    float level (int k, int64_t frame) const         // plain loudness of the tone at note lo + k
    {
        if (k < 0 || k >= nTone || frame < 0 || frame * 2 * H + N / 2 > now || frame * 2 * H + (int64_t) (TF - 8) * 2 * H < now) return 0.0f;
        return tone[(size_t) ((frame & (TF - 1)) * nTone + k)];
    }
    float offTune (int k) const { return k < 0 || k >= nn ? 0.0f : dev[k]; }
    float offAll() const { return devAll; }

    bool nextPluck (Pluck& p) { if (qHead == qTail) return false; p = queue[qHead]; qHead = (qHead + 1) & 63; return true; }

    // a clear new phrase start: louder by 'need' dB than just before. Returns the position or -1. Call once per 10 ms frame index.
    int64_t energyFrames() const { return eIdx; }
    int energyHop() const { return (int) (sr * 0.01f); }
    bool rises (int64_t i, float need) const
    {
        if (i < 5 || i + 2 > eIdx) return false;
        auto e = [this] (int64_t j) { return en[(size_t) (j & 255)]; };
        const float b = (e (i - 2) + e (i - 3) + e (i - 4)) / 3.0f, a = std::max (e (i), e (i + 1));
        return a - b > need && a > -38.0f;
    }

    void push (const float* x, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            const float v = sanitize (x[i]); hist.write (now, v); ++now;
            eAcc += v * v; if (++eCnt == energyHop()) { en[(size_t) (eIdx & 255)] = gainToDb (std::sqrt (eAcc / (float) eCnt) + 1.0e-6f); ++eIdx; eAcc = 0.0f; eCnt = 0; }
            if (now % h1 == 0) { fluxFrame (now / h1 - 4); if (now % H == 0) ringFrame (now / H - 6); if (now % (2 * H) == 0) toneFrame (now / (2 * H) - 4); checkOnset (now / h1 - 38); }
        }
    }

    // test access
    const float* template_ (int j) const { return w[j]; }

private:
    static constexpr int RF = 1024, TF = 512, FF = 256;
    struct Cents { float c[64]; int64_t at[64]; int n = 0; };

    static float dot (const float* a, const float* b, int n)
    {
        float s[8] = {}; int i = 0; for (; i + 8 <= n; i += 8) for (int j = 0; j < 8; ++j) s[j] += a[i + j] * b[i + j];
        float t = 0.0f; for (; i < n; ++i) t += a[i] * b[i]; return t + s[0] + s[1] + s[2] + s[3] + s[4] + s[5] + s[6] + s[7];
    }

    void buildTemplates()
    {
        std::memset (w, 0, sizeof w); const float hz = sr / (float) N;
        for (int j = 0; j < nn; ++j)
        {
            a0[j] = K; a1_[j] = 0;
            for (int m = 1; m <= 14; ++m)
            {
                const float f = hzOf ((float) (j + lo)) * (float) m; if (f > K * hz) break;
                const float wd = 2.0f * sr / (float) W + f * 0.012f;
                for (int k = std::max (0, (int) ((f - wd) / hz)); k <= std::min (K - 1, (int) ((f + wd) / hz) + 1); ++k)
                { const float d = std::abs ((float) k * hz - f) / wd; if (d < 1.0f) { w[j][k] = std::max (w[j][k], std::pow ((float) m, -1.1f) * (0.5f + 0.5f * std::cos (kPi * d))); a0[j] = std::min (a0[j], k); a1_[j] = std::max (a1_[j], k + 1); } }
            }
            float s = 1.0e-9f; for (int k = 0; k < K; ++k) s += w[j][k]; for (int k = 0; k < K; ++k) w[j][k] /= s;
        }
    }

    void ringFrame (int64_t t)
    {
        if (t < 0) return;
        float e = 0.0f;
        for (int i = 0; i < N; ++i) { const float v = i < W ? hist.at (t * H + i - W / 2) * hannW[(size_t) i] : 0.0f; a8[(size_t) i] = t * H + i - W / 2 >= 0 ? v : 0.0f; e += v * v; }
        float* out = &roll[(size_t) ((t & (RF - 1)) * nn)];
        if (e < 1.0e-7f) { for (int j = 0; j < nn; ++j) { out[j] = 0.0f; h[j] = 0.01f; } return; }
        f8.run (a8.data(), false);
        float v[K], m[K]; for (int k = 0; k < K; ++k) v[k] = std::abs (a8[(size_t) k]) * 4.0f / (float) W + 1.0e-7f;
        for (int j = 0; j < nn; ++j) h[j] = 0.5f * h[j] + 0.005f;
        for (int it = 0; it < 26; ++it)
        {
            for (float& q : m) q = 1.0e-9f;
            for (int j = 0; j < nn; ++j) if (h[j] > 1.0e-8f) { const float g = h[j]; const float* p = w[j]; for (int k = a0[j]; k < a1_[j]; ++k) m[k] += g * p[k]; }
            for (int k = 0; k < K; ++k) m[k] = v[k] / m[k];
            for (int j = 0; j < nn; ++j) h[j] *= dot (w[j] + a0[j], m + a0[j], a1_[j] - a0[j]) / 1.02f;
        }
        for (int j = 0; j < nn; ++j) out[j] = h[j];
    }

    void toneFrame (int64_t t)
    {
        if (t < 0) return;
        float* am = &tone[(size_t) ((t & (TF - 1)) * nTone)]; float* fr = &toneHz[(size_t) ((t & (TF - 1)) * nTone)];
        for (int k = 0; k < nTone; ++k) am[k] = fr[k] = 0.0f;
        for (int i = 0; i < N; ++i) { const int64_t p = t * 2 * H + i - N / 2; a8[(size_t) i] = p >= 0 ? hist.at (p) * hannN[(size_t) i] : 0.0f; }
        f8.run (a8.data(), false); float mx = 0.0f;
        for (int k = 12; k < 900; ++k)
        {
            const float m = std::abs (a8[(size_t) k]), p = std::abs (a8[(size_t) k - 1]), q = std::abs (a8[(size_t) k + 1]); if (m <= p || m < q || m < 1.0e-4f) continue;
            const float la = std::log (p + 1e-9f), lb = std::log (m + 1e-9f), lc = std::log (q + 1e-9f), f = ((float) k + 0.5f * (la - lc) / std::min (-1.0e-4f, la - 2 * lb + lc)) * sr / (float) N;
            const int s = (int) std::lround (69.0f + 12.0f * std::log2 (f / 440.0f)) - lo; if (s < 0 || s >= nTone) continue;
            const float g = m * 4.0f / (float) N; if (g > am[s]) { am[s] = g; fr[s] = f; } mx = std::max (mx, g);
        }
        for (int s = 0; s < nTone; ++s) if (am[s] < 0.0015f || am[s] < mx * 0.012f) am[s] = 0.0f;
        // how far is each note out of tune
        for (int k = 0; k < nn; ++k)
        {
            Cents& c = cents[k];
            if (am[k] > 0.003f && ring (k, t * 2) > 0.01f) { c.c[c.n & 63] = 1200.0f * std::log2 (fr[k] / hzOf ((float) (k + lo))); c.at[c.n & 63] = t; ++c.n; }
            float v[64]; int m = 0; const int have = std::min (c.n, 64); for (int i = 0; i < have; ++i) if (t - c.at[i] <= 33) v[m++] = c.c[i];
            if (m < 8) { m = 0; for (int i = 0; i < have; ++i) v[m++] = c.c[i]; }
            float d = 0.0f; if (m >= 5) { std::nth_element (v, v + m / 2, v + m); d = clampf (v[m / 2], -42.0f, 42.0f); }
            dev[k] = d;
        }
        float v[nn]; int m = 0; for (int k = 0; k < nn; ++k) if (cents[k].n >= 5) v[m++] = dev[k]; if (m > 2) { std::nth_element (v, v + m / 2, v + m); devAll = v[m / 2]; }
    }

    void fluxFrame (int64_t t)
    {
        if (t < 0) return;
        for (int i = 0; i < n1; ++i) a1[(size_t) i] = hist.at (t * h1 + i) * hann1[(size_t) i] / (levelRef * (float) S);
        f1.run (a1.data(), false); float* m = &logS[(size_t) ((t & 7) * 172)]; for (int k = 0; k < 172; ++k) m[k] = std::log (1.0f + 0.6f * std::abs (a1[(size_t) k]));
        float f = 0.0f; if (t >= 3) { const float* o = &logS[(size_t) (((t - 3) & 7) * 172)]; for (int k = 2; k < 170; ++k) f += std::max (0.0f, m[k] - std::max (o[k], std::max (o[k - 1], o[k + 1]))); }
        flux[(size_t) (t & (FF - 1))] = f; fluxHas = t;
    }
    float fl (int64_t t) const { return t < 0 || t > fluxHas ? 0.0f : flux[(size_t) (t & (FF - 1))]; }
    bool onset (int64_t t, float ta, float tb, float* clear) const
    {
        if (t < 4) return false; const float me = fl (t);
        for (int j = -6; j <= 6; ++j) if (fl (t + j) > me) return false;
        float v[81]; int m = 0; for (int j = -40; j <= 40; ++j) if (t + j >= 0 && t + j <= fluxHas) v[m++] = fl (t + j);
        std::nth_element (v, v + m / 2, v + m); const float md = v[m / 2]; if (clear) *clear = me / (5.0f + 2.0f * md);
        return me >= ta + tb * md;
    }

    void spectrum (int64_t st, int len, std::vector<float>& m)
    {
        for (int q = 0; q < Np; ++q) a16[(size_t) q] = q < len && st + q >= 0 ? hist.at (st + q) * (0.5f - 0.5f * std::cos (kTwoPi * (float) q / (float) len)) : 0.0f;
        f16.run (a16.data(), false); for (int k = 0; k < Np / 2; ++k) m[(size_t) k] = std::abs (a16[(size_t) k]) * 4.0f / (float) len;
    }

    void checkOnset (int64_t t)
    {
        if (t < 0) return;
        const float s = 1.0f / clampf (sensitivity, 0.4f, 2.5f); float clear = 0.0f;
        if (! onset (t, 3.5f * s, 1.0f + 0.7f * s, &clear)) return;
        const int64_t p = t * h1 + 128 * S; if (p - lastOn < (int64_t) (sr * (strumming ? 0.10f : 0.07f))) return;
        int room = 9000 * S; for (int64_t u = t + 14; u <= fluxHas - 6; ++u) if (onset (u, 3.5f * s, 1.0f + 0.7f * s, nullptr)) { room = (int) (u - t) * h1; break; }
        lastOn = p; Pluck e; e.at = p; e.clear = clear;
        if (strumming) findChord (e, room); else findNotes (e, room);
        if (e.count > 0 || e.strings > 0) { queue[qTail] = e; qTail = (qTail + 1) & 63; }
    }

    // Which notes are new? Two independent witnesses have to agree: the sound just after the pluck compared with just before
    // (with all overtones), and the running picture of all strings. A body thump has no overtones, so it scores next to nothing.
    void findNotes (Pluck& e, int room)
    {
        const int len = std::max (5000 * S, std::min (8400 * S, room));
        spectrum (e.at + 240 * S, len, A); spectrum (e.at - len - 192 * S, len, B);
        const int half = Np / 2, nb = 3; for (int k = 0; k < half; ++k) D[(size_t) k] = 0.0f;
        for (int k = nb; k + nb < half; ++k) { float m = 0.0f; for (int j = -nb; j <= nb; ++j) m = std::max (m, B[(size_t) (k + j)] * (1.0f - 0.1f * (float) std::abs (j))); D[(size_t) k] = std::max (0.0f, A[(size_t) k] - m); }
        const int64_t t = e.at / H, end = room < 9000 * S ? std::min<int64_t> (t + 11, (e.at + room) / H + 3) : t + 11;
        float rise[nn], rm = 1.0e-9f; for (int k = 0; k < nn; ++k) { const float q0 = (ring (k, t - 5) + ring (k, t - 6) + ring (k, t - 7)) / 3.0f; float m = 0.0f; for (int64_t q = t + 4; q <= std::max (end, t + 6); ++q) m = std::max (m, ring (k, q)); rise[k] = std::max (0.0f, m - 0.85f * q0); rm = std::max (rm, rise[k]); }
        // what was played in the last seconds is more likely
        float ctx[nn]; { float c[nn] = {}, mc = 1.0e-9f; int seen = 0; for (int i = 0; i < std::min (nPast, 128); ++i) if ((float) (e.at - past[i].at) < sr * 6.0f) { c[past[i].note - lo] += 1.0f; ++seen; } for (float q : c) mc = std::max (mc, q); const float trust = std::min (1.0f, (float) seen / 14.0f); for (int k = 0; k < nn; ++k) ctx[k] = 1.0f - trust * 0.8f * (1.0f - std::min (1.0f, 2.2f * c[k] / mc)); }
        int many = 0; for (int k = 0; k < nn; ++k) many += rise[k] > 0.3f * rm; const bool str = many >= 5; float first = 0.0f;
        for (int pass = 0; pass < 6; ++pass)
        {
            float bestS = 0.0f, bestP = 0.0f; int bk = -1;
            for (int k = 0; k < nn - 1; ++k)
            {
                const float f = hzOf ((float) (k + lo)); float q[9] = {}, g = 1.0f, mx = 0.0f;
                for (int m = 1; m <= 8; ++m) { const float c = f * (float) m * (float) Np / sr, wd = std::max (1.6f, c * 0.016f); if (c + wd + 2 >= (float) half) break; int at = -1; for (int j = (int) std::ceil (c - wd); j <= (int) std::floor (c + wd); ++j) if (D[(size_t) j] > q[m]) { q[m] = D[(size_t) j]; at = j; } if (at > 0 && (A[(size_t) at] < A[(size_t) at - 1] || A[(size_t) at] < A[(size_t) at + 1])) q[m] *= 0.3f; mx = std::max (mx, q[m]); }
                const float over = std::max (std::max (q[2], q[3]), std::max (q[4], q[5])), p1 = std::min (q[1], (k + lo < 62 ? 3.0f : 12.0f) * over); if (q[1] < (k + lo < 52 ? 0.04f : 0.12f) * mx) continue;
                float sc = p1; for (int m = 2; m <= 8; ++m) { g *= 0.84f; sc += g * std::min (q[m], 4.0f * p1 + 1.0e-9f); }
                const float c = sc * std::pow (rise[k] / rm + 0.02f, 0.7f) * ctx[k]; if (c > bestS) { bestS = c; bestP = p1; bk = k; }
            }
            if (bk < 0) break; if (pass == 0) first = bestS; else if (bestS < (str ? 0.33f : 0.6f) * first) break;
            bool bad = false; for (int i = 0; i < e.count; ++i) if (std::abs (e.note[i] - bk - lo) < 3) bad = true;
            if (! bad) { e.note[e.count] = bk + lo; e.amp[e.count] = bestS; ++e.count; } (void) bestP;
            const float f = hzOf ((float) (bk + lo)); for (int m = 1; m <= 16; ++m) { const float c = f * (float) m * (float) Np / sr, wd = std::max (7.0f, c * 0.02f); for (int j = std::max (0, (int) (c - wd)); j <= std::min (half - 1, (int) (c + wd)); ++j) D[(size_t) j] *= 0.1f; } rise[bk] *= 0.1f;
        }
        float loudest = 0.0f; for (int i = 0; i < std::min (ampN, 9); ++i) loudest = std::max (loudest, amps[i]);
        const float top = e.count ? e.amp[0] : 0.0f; amps[ampN++ % 9] = top; loudest = std::max (loudest, top);
        if (! e.count || top < 0.03f * loudest)
        { // a clear pluck always gets an answer: the loudest note that is sounding
            e.count = 0; if (e.clear < 1.0f) return; const int64_t q = t + 7; int bk = 13; for (int k = 13; k < nn; ++k) if (ring (k, q) > ring (bk, q)) bk = k; if (ring (bk, q) <= 0.002f) return;
            e.count = 1; e.note[0] = bk + lo; e.amp[0] = 0.12f * loudest; return;
        }
        for (int i = 0; i < e.count; ++i) { past[nPast & 127] = { e.at, e.note[i], e.amp[i] }; ++nPast; if (nPast > 1000000) nPast = 128 + (nPast & 127); }
        strictCheck (e);
    }

    // second opinion from the slower, more exact picture: the note has to ring clearly stronger than its neighbours and fit what was played before
    void strictCheck (Pluck& e)
    {
        const int k = e.note[0] - lo; const int64_t t = e.at / (2 * H) + 2; auto avg = [&] (int q) { float s = 0.0f; for (int j = 0; j < 3; ++j) s += level (q, t + j); return s / 3.0f; };
        const float me = avg (k); float mx = 0.0f; for (int q = 0; q <= 84 - lo; ++q) mx = std::max (mx, avg (q)); const float loose = clampf (boxSensitivity, 0.4f, 2.5f);
        if (me < 0.22f / loose * mx || me < (1.0f + 0.6f / loose) * std::max (avg (k - 1), avg (k + 1))) return;
        float all = 0.0f, same = 0.0f; int seen = 0; for (int i = 0; i < std::min (nPast, 128); ++i) if ((float) (e.at - past[i].at) < sr * 10.0f) { const float g = std::sqrt (past[i].amp); all += g; ++seen; if (past[i].note % 12 == e.note[0] % 12) same += g; }
        if (seen > 12 && same < 0.05f / loose * all) return; float loudest = 0.0f; for (float q : amps) loudest = std::max (loudest, q); if (e.amp[0] < 0.10f / loose * loudest) return;
        e.sure = true; e.sureNote = e.note[0]; e.sureAmp = e.amp[0];
    }

    void chordPicture (int64_t at, int64_t next, float* s, float* p) const
    {
        const int64_t a = at / H + 8, have = (now - W / 2) / H; int64_t end = next > 0 ? next / H - 2 : a + 50; end = std::min (std::max (a + 3, std::min (end, a + 50)), have + 1);
        for (int k = 0; k < 12; ++k) p[k] = 0.0f; int c = 0; for (int k = 0; k < nn; ++k) s[k] = 0.0f;
        for (int64_t t = a; t < end; ++t, ++c) for (int k = 0; k < nn; ++k) s[k] += ring (k, t);
        for (int k = 0; k < nn; ++k) { s[k] /= (float) std::max (1, c); p[(k + lo) % 12] += std::pow (s[k] + 1.0e-9f, 0.7f); }
    }

    // strumming: which chord, how hard, how much bass. Strums of the same chord just before help.
    void findChord (Pluck& e, int room)
    {
        float S0[nn], P0[12], s[nn], p[12]; chordPicture (e.at, room < 9000 * S ? e.at + room : 0, S0, P0); for (int k = 0; k < nn; ++k) s[k] = S0[k]; for (int k = 0; k < 12; ++k) p[k] = P0[k];
        auto like = [] (const float* a, const float* b) { float q = 0.0f, u = 1e-9f, v = 1e-9f; for (int k = 0; k < 12; ++k) { q += a[k] * b[k]; u += a[k] * a[k]; v += b[k] * b[k]; } return q / std::sqrt (u * v); };
        int64_t next = e.at; for (int i = 1; i <= 4 && i <= nStr; ++i) { const int64_t at = strAt[(nStr - i) & 7]; if ((float) (e.at - at) > sr * 4.0f) break; float s1[nn], p1[12]; chordPicture (at, next, s1, p1); next = at; const float l = like (P0, p1); if (l < 0.90f) break; for (int k = 0; k < 12; ++k) p[k] += l * p1[k]; for (int k = 0; k < nn; ++k) s[k] += l * s1[k]; }
        strAt[nStr & 7] = e.at; ++nStr; if (nStr > 100000) nStr = 8 + (nStr & 7);
        float mp = 0.0f, ms = 0.0f; for (float q : p) mp = std::max (mp, q); for (float q : s) ms = std::max (ms, q); if (ms < 1.0e-5f) return;
        int ord[12]; for (int k = 0; k < 12; ++k) ord[k] = k; std::sort (ord, ord + 12, [&] (int a, int b) { return p[a] > p[b]; });
        int pc[4], np = 0; for (int c : ord) { if (np >= 4 || p[c] < (np < 3 ? 0.20f : 0.42f) * mp) break; bool bad = false; for (int i = 0; i < np; ++i) { int d = std::abs (pc[i] - c); d = std::min (d, 12 - d); if (d == 1 && p[c] < 0.6f * mp) bad = true; } if (! bad) pc[np++] = c; }
        auto in = [&] (int n) { for (int i = 0; i < np; ++i) if (pc[i] == n % 12) return true; return false; }; int low = -1; for (int k = 0; k < nn; ++k) if (s[k] > 0.12f * ms && in (k + lo)) { low = k + lo; break; } if (low < 0) return;
        const int64_t t0 = e.at / H; float rl = 0.0f, ra = 1e-9f, tl = 1e-9f; for (int k = 0; k < nn; ++k) { float a1 = 0.0f, b1 = 0.0f; int na = 0; for (int64_t t = t0 + 8; t <= t0 + 12; ++t) { a1 += ring (k, t); ++na; } a1 /= (float) na; for (int j = 5; j < 8; ++j) b1 += ring (k, t0 - j) / 3.0f; const float rs = std::max (0.0f, a1 - 0.9f * b1); ra += rs; tl += a1; if (k + lo <= low + 8) rl += rs; }
        float q = 0.0f; const int m = (int) (sr * 0.08f); for (int j = 0; j < m; ++j) { const float v = hist.at (e.at + j); q += v * v; }
        e.strum = true; e.bass = rl / ra; e.strumAmp = std::sqrt (q / (float) m) * std::min (1.0f, ra / (0.35f * tl));
        for (int n = low; n <= low + 26 && e.strings < 6; ++n) if (in (n) && (! e.strings || n - e.string[e.strings - 1] >= 3) && (n == low || n >= low + 5)) e.string[e.strings++] = n;
    }

    float sr = 48000.0f;
    int S = 1, H = 512, W = 5200, N = 8192, h1 = 256, n1 = 1024, Np = 16384;
    static constexpr float levelRef = 0.085f;
    History hist; Fft f8, f1, f16;
    std::vector<Cf> a8, a1, a16;
    std::vector<float> hannW, hannN, hann1, A, B, D, tmp, roll, tone, toneHz, logS, flux;
    float w[nn][K]; int a0[nn] {}, a1_[nn] {};
    float h[nn] {}, dev[nn] {}, devAll = 0.0f;
    Cents cents[nn];
    int64_t now = 0, lastOn = 0, lastStrum = 0, fluxHas = -1;
    struct Past { int64_t at; int note; float amp; }; Past past[128]; int nPast = 0;
    float amps[9] {}; int ampN = 0;
    int64_t strAt[8] {}; int nStr = 0;
    Pluck queue[64]; int qHead = 0, qTail = 0;
    float en[256] {}; float eAcc = 0.0f; int eCnt = 0; int64_t eIdx = 0;
};
} // namespace gz
