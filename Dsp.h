#pragma once
// Small building blocks shared by every effect. No JUCE dependency, no allocation while processing.
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>
#include <algorithm>

namespace gz
{
constexpr float kPi = 3.14159265358979f;
constexpr float kTwoPi = 6.28318530717959f;

inline float clampf (float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }
inline float dbToGain (float db) { return std::pow (10.0f, db * 0.05f); }
inline float gainToDb (float g) { return 20.0f * std::log10 (std::max (g, 1.0e-9f)); }
inline float semisToRatio (float s) { return std::exp2 (s / 12.0f); }
inline float onePoleCoef (float seconds, float sr) { return 1.0f - std::exp (-1.0f / std::max (1.0e-6f, seconds * sr)); }
inline float sanitize (float x) { uint32_t u; std::memcpy (&u, &x, 4); return (u & 0x7fffffffu) < 0x461c4000u ? x : 0.0f; }   // broken or absurd values become silence

// smooth saturation: slope 1 at zero, reaches exactly +-1 at +-3 and stays there (no hard edge)
inline float softClip (float x)
{
    if (x > 3.0f) return 1.0f;
    if (x < -3.0f) return -1.0f;
    const float x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}

inline int nextPow2 (int n) { int p = 1; while (p < n) p <<= 1; return p; }

// one-pole parameter smoother
struct Smooth
{
    float v = 0.0f, c = 0.01f;
    void setTime (float seconds, float sr) { c = onePoleCoef (seconds, sr); }
    void reset (float x) { v = x; }
    float next (float target) { v += c * (target - v); return v; }
};

// xorshift random numbers (deterministic, real-time safe)
struct Rng
{
    uint32_t s = 0x9E3779B9u;
    explicit Rng (uint32_t seed = 1u) : s (seed ? seed : 1u) {}
    uint32_t nextU() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float uni() { return (float) (nextU() >> 8) * (1.0f / 16777216.0f); }   // 0..1
    float bi() { return uni() * 2.0f - 1.0f; }                                // -1..1
    int range (int n) { return n <= 0 ? 0 : (int) (nextU() % (uint32_t) n); }
};

// one well mixed number out of two: the same song position + variation always gives the same "random" choice
inline uint32_t hash2 (uint32_t a, uint32_t b)
{
    uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u + (a << 6) + (a >> 2));
    h ^= h >> 16; h *= 0x85EBCA6Bu; h ^= h >> 13; h *= 0xC2B2AE35u; h ^= h >> 16;
    return h ? h : 1u;
}

// slowly wandering random value (-1..1), for tape drift and analog wobble
struct Drift
{
    float cur = 0.0f, target = 0.0f, phase = 1.0f, rate = 0.0f, c = 0.0f;
    void prepare (float sr, float hz, Rng& r) { rate = hz / sr; c = onePoleCoef (0.6f / std::max (0.01f, hz), sr); cur = target = r.bi() * 0.5f; }
    float next (Rng& r)
    {
        phase += rate;
        if (phase >= 1.0f) { phase -= 1.0f; target = r.bi(); }
        cur += c * (target - cur);
        return cur;
    }
};

// RBJ biquad, transposed direct form II
struct Biquad
{
    float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f, z1 = 0.0f, z2 = 0.0f;

    inline float process (float x)
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
    void reset() { z1 = z2 = 0.0f; }
    void copyCoefs (const Biquad& o) { b0 = o.b0; b1 = o.b1; b2 = o.b2; a1 = o.a1; a2 = o.a2; }   // keeps own state

    static float safeF (float f, float sr) { return clampf (f, 10.0f, sr * 0.45f); }

    void set (float nb0, float nb1, float nb2, float a0, float na1, float na2)
    {
        b0 = nb0 / a0; b1 = nb1 / a0; b2 = nb2 / a0; a1 = na1 / a0; a2 = na2 / a0;
    }
    void lowPass (float f, float q, float sr)
    {
        const float w = kTwoPi * safeF (f, sr) / sr, cw = std::cos (w), al = std::sin (w) / (2.0f * q);
        set ((1.0f - cw) * 0.5f, 1.0f - cw, (1.0f - cw) * 0.5f, 1.0f + al, -2.0f * cw, 1.0f - al);
    }
    void highPass (float f, float q, float sr)
    {
        const float w = kTwoPi * safeF (f, sr) / sr, cw = std::cos (w), al = std::sin (w) / (2.0f * q);
        set ((1.0f + cw) * 0.5f, -(1.0f + cw), (1.0f + cw) * 0.5f, 1.0f + al, -2.0f * cw, 1.0f - al);
    }
    void bandPass (float f, float q, float sr)   // 0 dB at the centre
    {
        const float w = kTwoPi * safeF (f, sr) / sr, cw = std::cos (w), al = std::sin (w) / (2.0f * q);
        set (al, 0.0f, -al, 1.0f + al, -2.0f * cw, 1.0f - al);
    }
    void peak (float f, float q, float db, float sr)
    {
        const float A = std::pow (10.0f, db / 40.0f);
        const float w = kTwoPi * safeF (f, sr) / sr, cw = std::cos (w), al = std::sin (w) / (2.0f * q);
        set (1.0f + al * A, -2.0f * cw, 1.0f - al * A, 1.0f + al / A, -2.0f * cw, 1.0f - al / A);
    }
    void highShelf (float f, float db, float sr)
    {
        const float A = std::pow (10.0f, db / 40.0f);
        const float w = kTwoPi * safeF (f, sr) / sr, cw = std::cos (w), sw = std::sin (w);
        const float al = sw / 2.0f * std::sqrt (2.0f), sa = 2.0f * std::sqrt (A) * al;
        set (A * ((A + 1.0f) + (A - 1.0f) * cw + sa), -2.0f * A * ((A - 1.0f) + (A + 1.0f) * cw),
             A * ((A + 1.0f) + (A - 1.0f) * cw - sa),
             (A + 1.0f) - (A - 1.0f) * cw + sa, 2.0f * ((A - 1.0f) - (A + 1.0f) * cw), (A + 1.0f) - (A - 1.0f) * cw - sa);
    }
};

// one-pole low pass / high pass
struct OnePole
{
    float c = 1.0f, z = 0.0f;
    void setLP (float f, float sr) { c = 1.0f - std::exp (-kTwoPi * clampf (f, 5.0f, sr * 0.49f) / sr); }
    float lp (float x) { z += c * (x - z); return z; }
    float hp (float x) { z += c * (x - z); return x - z; }
    void reset() { z = 0.0f; }
};

struct DcBlock
{
    float x1 = 0.0f, y1 = 0.0f, r = 0.9995f;
    void prepare (float sr) { r = 1.0f - kTwoPi * 12.0f / sr; }
    float process (float x) { const float y = x - x1 + r * y1; x1 = x; y1 = y; return y; }
    void reset() { x1 = y1 = 0.0f; }
};

// circular history buffer with an absolute (never wrapping) write counter and smooth cubic reads
struct History
{
    std::vector<float> buf;
    int64_t mask = 0;

    void prepare (int minSamples)
    {
        const int size = nextPow2 (std::max (64, minSamples));
        buf.assign ((size_t) size, 0.0f);
        mask = size - 1;
    }
    void clear() { std::fill (buf.begin(), buf.end(), 0.0f); }
    int size() const { return (int) buf.size(); }
    inline void write (int64_t pos, float x) { buf[(size_t) (pos & mask)] = x; }
    inline float at (int64_t pos) const { return buf[(size_t) (pos & mask)]; }

    // 4-point Hermite interpolation at an absolute position
    inline float read (double pos) const
    {
        const double fl = std::floor (pos);
        const int64_t i = (int64_t) fl;
        const float t = (float) (pos - fl);
        const float xm1 = at (i - 1), x0 = at (i), x1 = at (i + 1), x2 = at (i + 2);
        const float c1 = 0.5f * (x1 - xm1);
        const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
        const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
        return ((c3 * t + c2) * t + c1) * t + x0;
    }
};

// raised-cosine (Hann) window value for 0..1
inline float hann (float p) { const float s = std::sin (kPi * clampf (p, 0.0f, 1.0f)); return s * s; }

} // namespace gz
