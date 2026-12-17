// Tests the whole sound without a window: broken numbers, clicks, loudness, timing, tuning and note finding.
#include "Controls.h"
#include <cstdio>
#include <memory>
using namespace gz;
typedef std::vector<float> Sig;
static int fails = 0;
static void check (bool ok, const char* what, double value) { std::printf ("%s  %-62s %.3f\n", ok ? "ok    " : "FAILED", what, value); if (! ok) ++fails; }
struct Stereo { Sig l, r; };

// a synthetic guitar: plucked strings with a wooden thump, every note can be out of tune
struct Note { double at; float note; float amp; float secs; };
static Sig guitar (float sr, double secs, const std::vector<Note>& notes, float level)
{
    Sig x ((size_t) (sr * secs), 0.0f); Rng r (5);
    for (auto& n : notes)
    {
        const float hz = hzOf (n.note); const size_t s0 = (size_t) (n.at * sr);
        for (int m = 1; m < 24; ++m) { const float f = hz * m * std::sqrt (1 + 0.0001f * m * m); if (f > 7000) break; const float a = n.amp * std::abs (std::sin (kPi * m * 0.19f)) / std::pow ((float) m, 1.1f), tau = 1.2f / (1 + 0.2f * m); for (size_t i = 0; i < (size_t) (sr * n.secs) && s0 + i < x.size(); ++i) { const float t = i / sr; x[s0 + i] += a * std::exp (-t / tau) * std::sin (kTwoPi * f * t) * std::min (1.0f, t / 0.001f) * std::min (1.0f, (n.secs - t) / 0.03f); } }
        for (size_t i = 0; i < (size_t) (sr * 0.3f) && s0 + i < x.size(); ++i) { const float t = i / sr; x[s0 + i] += n.amp * (0.4f * std::exp (-t / 0.12f) * std::sin (kTwoPi * 108 * t) + (t < 0.004f ? 0.25f * r.bi() : 0.0f)); }
    }
    float pk = 1e-9f; for (float v : x) pk = std::max (pk, std::abs (v)); for (float& v : x) v *= level / pk; return x;
}
static std::vector<Note> picking (double secs, float gap, float offCents)
{
    static const int ch[4][6] = { { 45, 52, 57, 60, 64, 69 }, { 41, 48, 53, 57, 60, 65 }, { 48, 52, 55, 60, 64, 67 }, { 43, 50, 55, 59, 62, 67 } }, pat[8] = { 0, 3, 4, 5, 2, 4, 3, 5 };
    Rng r (9); float off[128]; for (float& o : off) o = r.bi() * offCents / 100.0f; std::vector<Note> o; int i = 0; for (double t = 0.4; t < secs - 1.5; t += gap * (0.85 + 0.3 * r.uni()), ++i) { const int n = ch[(i / 8) % 4][pat[i % 8]]; o.push_back ({ t, n + off[n], 0.6f + 0.4f * r.uni(), 1.3f }); } return o;
}
static Stereo run (Engine& e, const Sig& l, const Sig& r, const Params& p, int block, const Sig* side = nullptr)
{
    e.restart(); const int lat = e.latency (p.fx == fxBackwards); const size_t N = l.size() + (size_t) lat; Sig a = l, b = r, s = side ? *side : Sig(); a.resize (N); b.resize (N); s.resize (N); Stereo o { Sig (N), Sig (N) };
    for (size_t i = 0; i < N;) { const int m = (int) std::min<size_t> ((size_t) block, N - i); e.process (&a[i], &b[i], side ? &s[i] : nullptr, side ? &s[i] : nullptr, &o.l[i], &o.r[i], m, p); i += (size_t) m; }
    o.l.erase (o.l.begin(), o.l.begin() + lat); o.r.erase (o.r.begin(), o.r.begin() + lat); return o;
}
static bool broken (float v) { uint32_t u; std::memcpy (&u, &v, 4); return (u & 0x7f800000u) == 0x7f800000u; }
static float peak (const Stereo& s) { float p = 0; for (auto* c : { &s.l, &s.r }) for (float v : *c) { if (broken (v)) return 999.0f; p = std::max (p, std::abs (v)); } return p; }
static float rms (const Stereo& s, size_t a = 0, size_t b = 0) { if (! b) b = s.l.size(); double q = 0; for (size_t i = a; i < b; ++i) q += s.l[i] * s.l[i] + s.r[i] * s.r[i]; return (float) std::sqrt (q / (2.0 * (double) (b - a))); }
static float edge (const Stereo& s) { float m = 0; for (size_t i = 3; i < s.l.size(); ++i) m = std::max (m, std::abs (s.l[i] - 3 * s.l[i - 1] + 3 * s.l[i - 2] - s.l[i - 3])); return m; }
static float strength (const Sig& x, float sr, float hz, size_t a, size_t n) { double c = 0, s = 0; for (size_t i = 0; i < n; ++i) { const double w = 0.5 - 0.5 * std::cos (6.283185307 * i / n), q = 6.283185307 * hz * i / sr; c += x[a + i] * w * std::cos (q); s += x[a + i] * w * std::sin (q); } return (float) (4 * std::sqrt (c * c + s * s) / n); }

int main()
{
    auto e = std::make_unique<Engine>(); char name[200];
    for (float sr : { 44100.0f, 48000.0f, 96000.0f })
    {
        std::printf ("\n--- %.0f Hz\n", sr); e->prepare (sr, 512); e->warm.profile = Profile(); const double len = 14; const Sig g = guitar (sr, len, picking (len, 0.26f, 12), 0.25f);
        Params raw = presetParams (0); raw.warmth = 0; raw.tune = 0; raw.width = 0; const Stereo r0 = run (*e, g, g, raw, 256); double d = 0, t = 0; for (size_t i = 0; i < g.size(); ++i) { d += (r0.l[i] - g[i]) * (r0.l[i] - g[i]); t += g[i] * g[i]; } const double diff = 10 * std::log10 (d / t + 1e-20); check (diff < -50, "Warmth 0 is exactly the recording, on time (difference in dB)", diff);
        Params by = presetParams (4); by.bypass = true; const Stereo b0 = run (*e, g, g, by, 256); d = 0; for (size_t i = (size_t) sr; i < g.size(); ++i) d += (b0.l[i] - g[i]) * (b0.l[i] - g[i]); check (10 * std::log10 (d / t + 1e-20) < -60, "bypass is exactly the recording, on time", 10 * std::log10 (d / t + 1e-20));
        const float in = rms (r0);
        for (size_t k = 0; k < presets().size(); ++k) { const Stereo o = run (*e, g, g, presetParams ((int) k), 333); const float pk = peak (o), db = gainToDb (rms (o) / in); std::snprintf (name, sizeof name, "preset %-26s loudness against the recording", presets()[k].name); check (pk < 1.0f && db > -5.5f && db < 4.5f, name, db); }
        { Params p = presetParams (4); p.fx = fxHalo; e->warm.profile.learned = true; const Stereo a = run (*e, g, g, p, 64), b = run (*e, g, g, p, 1024); float m = 0; for (size_t i = 0; i < a.l.size(); ++i) m = std::max (m, std::abs (a.l[i] - b.l[i])); check (m < 0.02f, "same result for small and large buffers", m); }
    }

    const float sr = 48000; e->prepare (sr, 512); const double len = 24; const Sig g = guitar (sr, len, picking (len, 0.26f, 0), 0.25f), z ((size_t) (sr * 6), 0.0f);
    std::printf ("\n--- robustness\n");
    for (int f = 0; f < fxCount; ++f) for (int m = 0; m < 3; ++m) { Params p = presetParams (0); p.fx = f; p.twelve = m; e->warm.profile = Profile(); const float pk = peak (run (*e, z, z, p, 512)); if (pk > 1.0e-5f) { std::snprintf (name, sizeof name, "silence stays silent: %s / %s", kFxNames[f], kModeNames[m]); check (false, name, pk); } } check (true, "silence stays silent in every mode", 0);
    { Sig bad = guitar (sr, 8, picking (8, 0.26f, 0), 0.25f); for (int i = 0; i < 50; ++i) bad[(size_t) (sr * 2) + (size_t) i * 37] = i % 3 ? NAN : (i % 2 ? INFINITY : 1.0e30f); Params p = presetParams (4); p.fx = fxRumble; const Stereo o = run (*e, bad, bad, p, 256); check (peak (o) < 1.0f && rms (o, (size_t) (sr * 5), (size_t) (sr * 7)) > 0.001f, "broken numbers in the input do no lasting harm", peak (o)); }
    for (float lv : { 0.003f, 0.02f, 0.99f }) { e->warm.profile = Profile(); const Sig q = guitar (sr, 16, picking (16, 0.26f, 0), lv); const Stereo o = run (*e, q, q, presetParams (0), 256), tw = run (*e, q, q, presetParams (4), 256); std::snprintf (name, sizeof name, "recording with peak %.3f: loudness change", lv); const float db = gainToDb (rms (o) / rms ({ q, q })); check (peak (o) < 1.0f && peak (tw) < 1.0f && std::abs (db) < 4.5f, name, db); }
    { // random knobs that jump all the time
        Rng r (3); float worst = 0; for (int k = 0; k < 10; ++k) { e->restart(); Params p; std::vector<float> a (512), b (512); for (size_t i = 0; i + 512 < g.size() / 2; i += 512) { if (r.uni() < 0.06f) { for (int c = 0; c < cCount; ++c) value (p, c) = r.uni() * 100; p.twelve = r.range (3); p.fx = r.range (fxCount); p.guitarBody = r.range (4); p.compare = r.uni() < 0.2f; } e->process (&g[i], &g[i], &g[i], &g[i], a.data(), b.data(), 512, p); worst = std::max (worst, peak ({ a, b })); } } check (worst <= 1.0f, "wild knob changes: highest peak", worst); }
    { // playing starts again: exactly the same
        e->warm.profile = Profile(); e->warm.profile.learned = true; Params p = presetParams (4); p.fx = fxMemory; run (*e, g, g, p, 256); const Stereo a = run (*e, g, g, p, 256), b = run (*e, g, g, p, 256); float m = 0; for (size_t i = 0; i < a.l.size(); ++i) m = std::max (m, std::abs (a.l[i] - b.l[i])); check (m < 1.0e-3f, "every playback sounds the same", m); }
    { // switching must not click
        for (int which = 0; which < 4; ++which) { e->restart(); Params p = presetParams (which == 1 ? 8 : 4); Stereo o { Sig (g.size()), Sig (g.size()) }, q = o; for (int pass = 0; pass < 2; ++pass) { e->restart(); Params u = p; Stereo& w = pass ? o : q; int n = 0; for (size_t i = 0; i + 256 < g.size(); i += 256, ++n) { if (pass && n % 90 == 60) { if (which == 0) u.fx = u.fx == fxHalo ? fxOff : fxHalo; if (which == 1) u.fx = u.fx == fxMusicBox ? fxRumble : fxMusicBox; if (which == 2) u.twelve = u.twelve ? 0 : 1; if (which == 3) u.guitarBody = (u.guitarBody + 1) % 4; } e->process (&g[i], &g[i], nullptr, nullptr, &w.l[i], &w.r[i], 256, u); } } std::snprintf (name, sizeof name, "no clicks while switching (%s)", which == 0 ? "effect on/off" : which == 1 ? "between effects" : which == 2 ? "12-string on/off" : "guitar body"); check (edge (o) < 1.6f * edge (q) + 0.002f, name, edge (o) / edge (q)); } }

    std::printf ("\n--- does it do its job\n");
    { // tuning: one string 25 cents sharp
        std::vector<Note> n; for (double t = 0.5; t < 14; t += 0.7) n.push_back ({ t, 64.25f, 0.8f, 0.68f }); const Sig q = guitar (sr, 15, n, 0.2f); e->warm.profile = Profile(); const Stereo o = run (*e, q, q, presetParams (0), 256); float best = 0, at = 0; for (float c = -40; c <= 40; c += 1) { const float s = strength (o.l, sr, hzOf (64 + c / 100), (size_t) (sr * 10.62), 24000); if (s > best) { best = s; at = c; } } check (std::abs (at) <= 5, "a note 25 cents too high ends up in tune (cents left)", at); }
    { // 12-string answers
        e->warm.profile = Profile(); Listener& l = e->ear; l.clear(); int good = 0, notes = 0, seen = 0; const auto truth = picking (len, 0.26f, 0); Sig q = g; const float gl = dbToGain (17.0f) * 0.794f * 0.5f; l.strumming = false; for (float& v : q) v *= gl; for (size_t i = 0; i + 64 < q.size(); i += 64) { l.push (&q[i], 64); Pluck p; while (l.nextPluck (p)) { for (auto& t : truth) if (std::abs (t.at - p.at / sr) < 0.05) { ++seen; bool ok = false; for (int j = 0; j < p.count; ++j) if (p.note[j] == (int) std::lround (t.note)) ok = true; good += ok; break; } notes += p.count; } } check (seen > 0.93 * truth.size(), "plucks answered (share)", (double) seen / truth.size()); check (good > 0.75 * truth.size(), "with exactly the right note (share)", (double) good / truth.size()); }
    { // squeaks
        Sig q = g; Rng r (8); const auto pl = picking (len, 0.26f, 0); const size_t sq[] = { (size_t) (sr * (pl[30].at + 0.10)), (size_t) (sr * (pl[45].at + 0.10)), (size_t) (sr * (pl[60].at + 0.10)) }; Sig only (q.size(), 0.0f); for (size_t s : sq) { Biquad b; float ph = 0; for (int i = 0; i < sr * 0.11f; ++i) { const float t = i / sr, f = 1700 + 9000 * t; ph += kTwoPi * f / sr; const float v = 0.05f * hann (t / 0.11f) * (std::sin (ph) + 0.5f * r.bi()); only[s + (size_t) i] = v; q[s + (size_t) i] += v; } } Params p = presetParams (0); auto left = [&] (const Sig& src, float k) { p.squeak = k; const Stereo a = run (*e, src, src, p, 256); Biquad h1, h2; h1.highPass (1600, 0.7f, sr); h2.highPass (1600, 0.7f, sr); double s = 0; size_t z0 = 0; for (size_t i = 0; i < a.l.size(); ++i) { const float v = h2.process (h1.process (a.l[i])); for (size_t b : sq) if (i >= b && i < b + (size_t) (sr * 0.11f)) s += v * v; } (void) z0; return 10 * std::log10 (s + 1e-20); }; const double none = left (g, 0), off = left (q, 0), on = left (q, 70); std::printf ("        highs without squeak %.1f, with squeak %.1f, squeak turned down %.1f dB\n", none, off, on); check (on < off - 3 && on < none + 0.5, "Squeak knob turns squeaks down (dB)", on - off); p.squeak = 0; const float n0 = rms (run (*e, g, g, p, 256)); p.squeak = 70; const float n1 = rms (run (*e, g, g, p, 256)); check (std::abs (gainToDb (n1 / n0)) < 0.5, "and leaves the guitar alone (dB)", gainToDb (n1 / n0)); }
    { // make room
        Sig side (g.size(), 0.0f); for (size_t i = (size_t) (sr * 8); i < (size_t) (sr * 14); ++i) side[i] = 0.2f * std::sin (kTwoPi * 440 * (float) i / sr); Params p = presetParams (0); p.makeRoom = 100; const Stereo a = run (*e, g, g, p, 256, &side); p.makeRoom = 0; const Stereo b = run (*e, g, g, p, 256, &side); const size_t s = (size_t) sr; const float in = gainToDb (rms (a, 9 * s, 14 * s) / rms (b, 9 * s, 14 * s)), out = gainToDb (rms (a, 3 * s, 7 * s) / rms (b, 3 * s, 7 * s)); check (in < -4 && in > -14, "Make room: guitar dips while the piano plays (dB)", in); check (std::abs (out) < 0.5f, "and comes back (dB)", out); }
    { // compare has the same loudness
        Params p = presetParams (0); const Stereo a = run (*e, g, g, p, 256); p.compare = true; const Stereo b = run (*e, g, g, p, 256); const size_t s = (size_t) sr; const float d = gainToDb (rms (a, 8 * s, 22 * s) / rms (b, 8 * s, 22 * s)); check (std::abs (d) < 1.5f, "Compare: before and after equally loud (dB)", d); }
    { e->warm.forget(); e->warm.startLearning(); run (*e, g, g, presetParams (0), 256); check (e->profile().learned, "Learn finishes", e->profile().gainDb); }
    std::printf (fails ? "\n%d TESTS FAILED\n" : "\nALL PASSED (%d)\n", fails); return fails ? 1 : 0;
}
