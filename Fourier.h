#pragma once
// Fourier transform with ready-made tables, and a streaming frame-by-frame processor for two channels at once.
#include "Dsp.h"
#include <complex>

namespace gz
{
typedef std::complex<float> Cf;

class Fft
{
public:
    void prepare (int size)
    {
        n = size; tw.resize ((size_t) n); rev.resize ((size_t) n);
        size_t at = 0;
        for (int l = 2; l <= n; l <<= 1)
            for (int k = 0; k < l / 2; ++k) { const double a = -2.0 * 3.14159265358979323846 * k / l; tw[at++] = Cf ((float) std::cos (a), (float) std::sin (a)); }
        for (int i = 1, j = 0; i < n; ++i) { int b = n >> 1; for (; j & b; b >>= 1) j ^= b; j ^= b; rev[(size_t) i] = j; }
        rev[0] = 0;
    }
    int size() const { return n; }

    void run (Cf* a, bool inverse) const
    {
        for (int i = 1; i < n; ++i) if (i < rev[(size_t) i]) std::swap (a[i], a[rev[(size_t) i]]);
        const Cf* w = tw.data(); const float sg = inverse ? -1.0f : 1.0f;
        for (int l = 2; l <= n; l <<= 1)
        {
            const int h = l / 2;
            for (int i = 0; i < n; i += l)
            {
                float* p = reinterpret_cast<float*> (a + i); float* q = reinterpret_cast<float*> (a + i + h); const float* t = reinterpret_cast<const float*> (w);
                for (int k = 0; k < h; ++k)
                {
                    const float wr = t[2 * k], wi = sg * t[2 * k + 1], qr = q[2 * k], qi = q[2 * k + 1];
                    const float yr = qr * wr - qi * wi, yi = qr * wi + qi * wr, xr = p[2 * k], xi = p[2 * k + 1];
                    p[2 * k] = xr + yr; p[2 * k + 1] = xi + yi; q[2 * k] = xr - yr; q[2 * k + 1] = xi - yi;
                }
            }
            w += h;
        }
        if (inverse) { const float g = 1.0f / (float) n; for (int i = 0; i < n; ++i) a[i] *= g; }
    }

private:
    int n = 0;
    std::vector<Cf> tw;
    std::vector<int> rev;
};

// Two channels travel through one transform (left = real part, right = imaginary part).
// 'frame' gets the spectrum and changes it. Delay: exactly N samples.
class Stft
{
public:
    void prepare (int size, int hop, bool hannWindow)
    {
        N = size; H = hop; fft.prepare (N);
        win.resize ((size_t) N); in.assign ((size_t) N, Cf()); out.assign ((size_t) N, Cf()); a.resize ((size_t) N);
        double sum = 0.0;
        for (int i = 0; i < N; ++i) { win[(size_t) i] = hannWindow ? 0.5f - 0.5f * std::cos (kTwoPi * (float) i / (float) N) : std::sin (kPi * ((float) i + 0.5f) / (float) N); sum += win[(size_t) i] * win[(size_t) i]; }
        scale = (float) (H / sum); pos = 0; cnt = 0;
    }
    void clear() { std::fill (in.begin(), in.end(), Cf()); std::fill (out.begin(), out.end(), Cf()); pos = 0; cnt = 0; }
    int latency() const { return N; }

    template <class F> void process (float* L, float* R, int n, F&& frame)
    {
        const int mask = N - 1;
        for (int i = 0; i < n; ++i)
        {
            const Cf y = out[(size_t) pos]; out[(size_t) pos] = Cf();
            in[(size_t) pos] = Cf (L[i], R[i]); L[i] = y.real(); R[i] = y.imag();
            pos = (pos + 1) & mask;
            if (++cnt == H)
            {
                cnt = 0;
                for (int k = 0; k < N; ++k) a[(size_t) k] = in[(size_t) ((pos + k) & mask)] * win[(size_t) k];
                fft.run (a.data(), false);
                frame (a.data());
                fft.run (a.data(), true);
                for (int k = 0; k < N; ++k) out[(size_t) ((pos + k) & mask)] += a[(size_t) k] * (win[(size_t) k] * scale);
            }
        }
    }

private:
    int N = 0, H = 0, pos = 0, cnt = 0;
    float scale = 1.0f;
    Fft fft;
    std::vector<float> win;
    std::vector<Cf> in, out, a;
};
} // namespace gz
