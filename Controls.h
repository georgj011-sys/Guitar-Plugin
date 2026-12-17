#pragma once
// One list of every knob, used by the sound, the window, the presets and the tests. Never change an id: songs remember them.
#include "Engine.h"

namespace gz
{
struct Control { const char* id; const char* name; const char* help; float def; };

enum { cWarmth, cSmooth, cTouch, cSqueak, cBoom, cBody, cRound, cAir, cTune, cMakeRoom, cDistance, cWidth, cOutput,
       cTwAmount, cSparkle, cDetune, cLoose, cSense, cSpeed, cBass, cFxAmount, cFx0, cCount = cFx0 + 7 * 4 };

inline const Control& control (int i)
{
    static const Control c[cCount] = {
        { "warmth", "Warmth", "The main control: from your raw recording (0) to soft and warm", 60 },
        { "smooth", "Smooth", "Turns down harsh ringing only when it jumps out", 50 },
        { "touch", "Touch", "Softens the click of nails and picks", 50 },
        { "squeak", "Squeak", "Turns down finger squeaks on the strings", 0 },
        { "boom", "Boom", "Holds back the low thump of the guitar body", 50 },
        { "body", "Body", "Fills the thin middle without adding boom", 50 },
        { "round", "Round", "Gentle tape and tube warmth", 50 },
        { "air", "Air", "Brings back some open highs", 0 },
        { "tune", "Tune", "Pulls notes that are slightly off into tune", 100 },
        { "room", "Make room", "Dips the guitar while the side input plays (send your piano to it)", 0 },
        { "distance", "Distance", "Moves the guitar further back in the room", 0 },
        { "width", "Width", "Spreads the guitar to the sides", 50 },
        { "output", "Output", "Overall volume, 50 = unchanged", 50 },
        { "tw_amount", "Amount", "How loud the extra strings are", 55 },
        { "tw_sparkle", "Sparkle", "How bright and silvery the extra strings are", 40 },
        { "tw_detune", "Detune", "0 is perfectly in tune, higher lets the string pairs drift apart", 0 },
        { "tw_loose", "Looseness", "How exactly the extra strings follow your pluck", 25 },
        { "tw_sense", "Sensitivity", "Higher catches quieter plucks", 50 },
        { "tw_speed", "Speed", "How quickly the extra strings follow each other", 60 },
        { "tw_bass", "Bass strings", "How loud the low octave strings are", 45 },
        { "fx_amount", "Amount", "How loud the effect is behind the guitar", 50 },
        { "box_sense", "Sensitivity", "Higher plays more notes, but also more unsure ones", 50 }, { "box_ring", "Ring", "How long each note rings", 50 }, { "box_octave", "Octave", "Lower or higher music box", 50 }, { "box_tone", "Tone", "Dark to bright", 50 },
        { "mem_size", "Memory", "How many of your notes it remembers", 38 }, { "mem_speed", "Speed", "How fast it plays them back", 45 }, { "mem_ring", "Ring", "How long each note rings", 50 }, { "mem_tone", "Tone", "Dark to bright", 50 },
        { "halo_swell", "Swell", "How slowly the notes fade in", 40 }, { "halo_length", "Length", "How long they ring on", 60 }, { "halo_tone", "Tone", "Dark to bright", 50 }, { "halo_spread", "Spread", "From the middle to the sides", 50 },
        { "rum_growl", "Growl", "How rough it gets", 45 }, { "rum_depth", "Depth", "How much lower octave is in it", 55 }, { "rum_move", "Movement", "How much it swells with your playing", 35 }, { "rum_tone", "Tone", "Dark to bright", 50 },
        { "air_breath", "Breath", "More tone or more breath", 40 }, { "air_swell", "Swell", "How slowly the notes fade in", 40 }, { "air_length", "Length", "How long they ring on", 65 }, { "air_tone", "Tone", "Dark to bright", 50 },
        { "back_length", "Length", "How long the reversed note is", 55 }, { "back_often", "How often", "Every phrase or only now and then", 40 }, { "back_tone", "Tone", "Dark to bright", 50 }, { "back_spread", "Spread", "From the middle to the sides", 50 },
        { "tape_wobble", "Wobble", "Slow drift in pitch", 35 }, { "tape_flutter", "Flutter", "Fast shimmer", 20 }, { "tape_wear", "Wear", "Lost highs and small dropouts", 30 }, { "tape_tone", "Tone", "Dark to bright", 50 } };
    return c[i];
}

inline float& value (Params& p, int i)
{
    float* const a[cFx0] = { &p.warmth, &p.smooth, &p.touch, &p.squeak, &p.boom, &p.body, &p.round, &p.air, &p.tune, &p.makeRoom, &p.distance, &p.width, &p.output, &p.twAmount, &p.sparkle, &p.detune, &p.loose, &p.sense, &p.speed, &p.bass, &p.fxAmount };
    return i < cFx0 ? *a[i] : p.k[(i - cFx0) / 4 + 1][(i - cFx0) % 4];
}

static const char* const kFxNames[fxCount] = { "Off", "Music box", "Memory box", "Halo", "Rumble", "Air", "Backwards breath", "Worn tape" };
static const char* const kBodyNames[4] = { "As recorded", "Small parlour", "Big dreadnought", "Soft nylon" };
static const char* const kModeNames[3] = { "Off", "Pick", "Strum" };

// a preset only says what is different from the basic warm guitar
struct Change { int what; float to; };
struct Preset { const char* name; int twelve, fx, guitarBody; std::vector<Change> changes; };

inline const std::vector<Preset>& presets()
{
    static const std::vector<Preset> p = {
        { "Warm Guitar", 0, fxOff, 0, {} },
        { "Soft Background Guitar", 0, fxOff, 0, { { cWarmth, 72 }, { cTouch, 65 }, { cMakeRoom, 45 }, { cDistance, 22 }, { cSqueak, 45 }, { cWidth, 60 } } },
        { "Just Take The Edge Off", 0, fxOff, 0, { { cWarmth, 35 }, { cWidth, 20 } } },
        { "Honey", 0, fxOff, 1, { { cWarmth, 75 }, { cRound, 75 }, { cDistance, 12 } } },
        { "Twelve Strings", 1, fxOff, 0, {} },
        { "Silver Twelve", 1, fxOff, 0, { { cTwAmount, 62 }, { cSparkle, 68 }, { cWidth, 70 } } },
        { "Twelve Strings, Strummed", 2, fxOff, 0, {} },
        { "Campfire Strum", 2, fxOff, 2, { { cWarmth, 70 }, { cTwAmount, 46 }, { cSpeed, 48 }, { cLoose, 40 }, { cDistance, 18 } } },
        { "Music Box", 0, fxMusicBox, 0, {} },
        { "Attic Music Box", 0, fxMusicBox, 0, { { cWarmth, 70 }, { cFx0 + 3, 30 }, { cFx0 + 1, 62 }, { cDistance, 35 } } },
        { "Remembering", 0, fxMemory, 0, { { cDistance, 25 }, { cFxAmount, 46 } } },
        { "Halo", 0, fxHalo, 0, {} },
        { "Slow Cathedral", 1, fxHalo, 0, { { cFxAmount, 55 }, { cFx0 + 9, 78 }, { cTwAmount, 42 }, { cWidth, 70 } } },
        { "Rumble Underneath", 0, fxRumble, 2, { { cFxAmount, 46 } } },
        { "Wooden Air", 0, fxAir, 1, {} },
        { "Backwards Breath", 0, fxBackwards, 0, { { cDistance, 15 } } },
        { "Old Cassette", 0, fxTape, 0, { { cWarmth, 70 }, { cFx0 + 24, 45 }, { cFx0 + 26, 45 } } },
        { "Nylon Evening", 0, fxOff, 3, { { cWarmth, 65 }, { cDistance, 20 } } } };
    return p;
}
inline Params presetParams (int i) { Params p; for (int c = 0; c < cCount; ++c) value (p, c) = control (c).def; const Preset& q = presets()[(size_t) i]; p.twelve = q.twelve; p.fx = q.fx; p.guitarBody = q.guitarBody; for (auto& c : q.changes) value (p, c.what) = c.to; return p; }
} // namespace gz
