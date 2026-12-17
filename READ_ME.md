# Glizzarine Hollow - v1.0 test 1

Warmth, 12-string and effects for recorded acoustic guitar. A plugin of its own: it does not touch the two Transmitters.

## Build

1. Make a **new** GitHub repository, e.g. `GlizzarineHollow`.
2. Upload all files from this folder except `build.yml` (the picture `logo.png` too).
3. **Add file -> Create new file**. As the name type exactly `.github/workflows/build.yml`, paste in the content of `build.yml` and commit.
4. **Actions** tab: wait until the job **build** is green. Download `GlizzarineHollow-Windows` under **Artifacts**.
5. Copy `VST3/Glizzarine Hollow.vst3` to `C:\Program Files\Common Files\VST3\` and let Cakewalk scan for plugins.

If something is red, copy the log to Claude. The second job, **tests**, only checks the sound and never blocks the download.

## First steps

1. Put it in the FX rack of a recorded guitar track and press play. It starts with the preset **Warm Guitar**.
2. Press **Learn** and let the guitar play for 10 seconds. The plugin then fits itself to that guitar, and the song remembers it. Press it again to forget.
3. Turn **Warmth**. 0 is your raw recording. **Compare** switches between before and after at the same volume.

## Good to know

- **For recorded tracks, not for playing live.** The plugin listens about a fifth of a second ahead. Cakewalk lines the tracks up by itself.
- **Backwards breath** has to look 2.4 seconds ahead. After switching to it or away from it, press stop and play once.
- **12-string**: use Pick for fingerpicking and Strum for chords. Detune at 0 is perfectly in tune.
- **Make room** does nothing until another track is sent into the plugin. On the piano track, add a send and choose the side input of Glizzarine Hollow as its target. Then turn Make room up.
- One effect at a time. For two effects, put the plugin on the track twice. Set Warmth to 0 in the second one.
- Presets leave your Output volume alone. Your own presets are in `Documents\Glizzarine Hollow\Presets`.
- Double-click a knob to reset it. Drag the lower right corner to resize the window.

## New in this version and never heard before: please judge

Squeak, Boom, Air, Make room, Distance, Guitar body, and most of the small effect knobs.
