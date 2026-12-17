#pragma once
// STRINGS: the extra steel strings of the 12-string and the steel teeth of the music box.
// Every tone is built from its own overtones and always in tune; a new neighbour stops the old one, so nothing smears.
#include "Dsp.h"

namespace gz
{
class StringBank
{
public:
    static constexpr int maxVoices = 40, P = 40;

    struct Voice
    {
        bool on = false; int parts = 0, wait = 0, stopIn = 0, age = 0, life = 0, burst = 0, burstLen = 0; float attack = 1.0f, env = 1.0f, gL = 0.7f, gR = 0.7f, click = 0.0f, note = 0.0f, peak = 0.0f; int heard = 0; Biquad ck;
        float re[P], im[P], wr[P], wi[P];
    };

    void prepare (float sampleRate) { sr = sampleRate; clear(); }
    void clear() { for (auto& v : voice) v.on = false; }
    int active() const { int n = 0; for (auto& v : voice) n += v.on; return n; }

    // steel string: bright when plucked, the highs die first
    Voice& pluck (float hz, float amp, float note, int wait, float pan, float bright)
    {
        Voice& v = take (note, wait, pan); v.attack = 0.0006f * sr; v.life = (int) (sr * 2.4f); v.click = 0.12f * amp; v.burstLen = (int) (sr * 0.002f); v.ck.bandPass (4500.0f, 0.7f, sr); v.ck.reset();
        for (int m = 1; m < 36; ++m)
        {
            const float f = hz * (float) m * std::sqrt ((1.0f + 0.00006f * (float) (m * m)) / 1.00006f); if (f > 10000.0f || f > sr * 0.45f) break;
            const float am = amp * (std::abs (std::sin (kPi * (float) m * 0.14f)) + 0.04f) / std::pow ((float) m, 0.85f - 0.3f * bright), tau = 1.5f / (1.0f + 0.16f * (float) m + f * f / 2.2e7f) * std::pow (330.0f / hz, 0.3f);
            add (v, f, am, tau, -1.57f + 0.02f * (float) m);
        }
        pad (v); return v;
    }
    // small steel tooth: hard little pluck and a bell-like second tone that dies at once
    Voice& tooth (float hz, float amp, float note, int wait, float pan, float ring)
    {
        Voice& v = take (note, wait, pan); v.attack = 0.0012f * sr; v.life = (int) (sr * std::min (6.0f, 2.4f * std::max (1.0f, ring))); v.click = 0.30f * amp; v.burstLen = (int) (sr * 0.004f); v.ck.bandPass (3400.0f, 1.2f, sr); v.ck.reset();
        const float tau = 0.62f * ring * std::sqrt (1200.0f / hz); add (v, hz, 0.72f * amp, tau, -1.5708f); add (v, hz, 0.28f * amp, 1.0f / (1.0f / tau + 20.0f), -1.5708f);
        if (hz * 6.27f < std::min (14000.0f, sr * 0.45f)) add (v, hz * 6.27f, 0.11f * amp, 0.03f, -1.5708f);
        add (v, hz * 2.0f, 0.07f * amp, 0.22f, -1.5708f); pad (v); return v;
    }
    // a new note stops what is too close to it. most > 0: at most that many notes may ring
    void quiet (float note, int wait, float nearBy, bool anyOctave, int most)
    {
        for (auto& v : voice) if (v.on && (v.wait <= 0 ? v.age > (int) (sr * 0.02f) : v.wait < wait - (int) (sr * 0.02f)))
        { float d = std::abs (v.note - note); if (anyOctave) { d = std::fmod (d, 12.0f); d = std::min (d, 12.0f - d); } bool stop = d < nearBy; if (! stop && most > 0) { int newer = 0; for (auto& u : voice) if (&u != &v && u.on && u.note != v.note && start (u) > start (v)) ++newer; stop = newer + 1 >= most; } if (stop) v.stopIn = v.stopIn > 0 ? std::min (v.stopIn, std::max (1, wait)) : std::max (1, wait); }
    }

    void render (float* L, float* R, int n, float fade, Rng& rng)
    {
        const float c = std::exp (-1.0f / (fade * sr));
        for (auto& v : voice)
        {
            if (! v.on) continue;
            for (int i = 0; i < n; ++i)
            {
                if (v.wait > 0) { --v.wait; if (v.stopIn > 1) --v.stopIn; continue; }
                float s[8] = {}; for (int p = 0; p < v.parts; p += 8) for (int j = 0; j < 8; ++j) { const int q = p + j; s[j] += v.re[q]; const float a = v.re[q] * v.wr[q] - v.im[q] * v.wi[q]; v.im[q] = v.re[q] * v.wi[q] + v.im[q] * v.wr[q]; v.re[q] = a; }
                float y = (s[0] + s[1] + s[2] + s[3] + s[4] + s[5] + s[6] + s[7]) * std::min (1.0f, (float) v.age / v.attack);
                if (v.age < v.burstLen * 8) y += v.click * v.ck.process (v.age < v.burstLen ? rng.bi() * (1.0f - 0.5f * (float) v.age / (float) v.burstLen) : 0.0f);
                y *= std::min (1.0f, (float) (v.life - v.age) / (0.2f * sr));
                if (v.stopIn > 0 && --v.stopIn == 0) v.stopIn = -1; if (v.stopIn < 0) { v.env *= c; if (v.env < 1.0e-4f) { v.on = false; break; } }
                y *= v.env; L[i] += y * v.gL; R[i] += y * v.gR; if (++v.age >= v.life) { v.on = false; break; }
            }
            while (v.parts > 8) { float e = 0.0f; for (int j = v.parts - 8; j < v.parts; ++j) e += std::abs (v.re[j]) + std::abs (v.im[j]); if (e > 1.0e-6f) break; v.parts -= 8; }
        }
    }
    Voice voice[maxVoices];

private:
    static int start (const Voice& v) { return v.wait > 0 ? v.wait : -v.age; }
    Voice& take (float note, int wait, float pan)
    {
        Voice* b = nullptr; for (auto& v : voice) if (! v.on) { b = &v; break; }
        if (! b) { float q = 1.0e9f; for (auto& v : voice) { const float e = v.env * std::exp (-(float) v.age / (0.6f * sr)); if (v.wait <= 0 && e < q) { q = e; b = &v; } } if (! b) b = &voice[0]; }
        b->on = true; b->parts = 0; b->wait = std::max (0, wait); b->stopIn = 0; b->age = 0; b->env = 1.0f; b->note = note; b->gL = std::cos (pan * 1.5708f); b->gR = std::sin (pan * 1.5708f); b->peak = 0.0f; b->heard = -1; return *b;
    }
    void add (Voice& v, float f, float amp, float tau, float phase) { if (v.parts >= P) return; const int i = v.parts++; v.re[i] = amp * std::cos (phase); v.im[i] = amp * std::sin (phase); const float d = std::exp (-1.0f / (tau * sr)), w = kTwoPi * f / sr; v.wr[i] = d * std::cos (w); v.wi[i] = d * std::sin (w); }
    static void pad (Voice& v) { while (v.parts & 7) { const int i = v.parts++; v.re[i] = v.im[i] = v.wr[i] = v.wi[i] = 0.0f; } }
    float sr = 48000.0f;
};
} // namespace gz
