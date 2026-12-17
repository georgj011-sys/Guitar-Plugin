#include "PluginEditor.h"
#include <BinaryData.h>

using namespace gz;

//============================================================================== look
HollowLook::HollowLook()
{
    setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff211d19)); setColour (juce::PopupMenu::textColourId, Pal::ink); setColour (juce::PopupMenu::headerTextColourId, Pal::amber);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, Pal::cream); setColour (juce::PopupMenu::highlightedTextColourId, Pal::creamInk);
    setColour (juce::AlertWindow::backgroundColourId, juce::Colour (0xff211d19)); setColour (juce::AlertWindow::textColourId, Pal::ink); setColour (juce::AlertWindow::outlineColourId, Pal::line);
    setColour (juce::TextEditor::backgroundColourId, Pal::dark); setColour (juce::TextEditor::textColourId, Pal::ink); setColour (juce::TextEditor::outlineColourId, Pal::line); setColour (juce::TextEditor::focusedOutlineColourId, Pal::amber);
    setColour (juce::TextButton::buttonColourId, Pal::key); setColour (juce::TextButton::textColourOffId, Pal::ink);
}

void HollowLook::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float, juce::Slider& s)
{
    const float size = (float) juce::jmin (w, h), c = size * 0.5f, cx = (float) x + (float) w * 0.5f, cy = (float) y + (float) h * 0.5f, a0 = -2.36f, sweep = 4.72f, a = a0 + pos * sweep, r = c - 11.0f; const bool big = size > 120.0f; const int n = big ? 41 : 21;
    auto at = [&] (float radius, float angle) { return juce::Point<float> (cx + radius * std::sin (angle), cy - radius * std::cos (angle)); };
    for (int i = 0; i < n; ++i) { const float u = (float) i / (float) (n - 1), q = a0 + u * sweep; g.setColour (u <= pos + 0.001f ? Pal::amber : Pal::tickOff); g.drawLine ({ at (c - 7.0f, q), at (c - 1.0f, q) }, 1.5f); }
    g.setColour (juce::Colours::black.withAlpha (0.45f)); g.fillEllipse (cx - r, cy - r + 2.5f, 2 * r, 2 * r);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff6a5d4c), cx, cy - r * 0.8f, juce::Colour (0xff12100d), cx, cy + r, true)); g.fillEllipse (cx - r, cy - r, 2 * r, 2 * r); g.setColour (juce::Colour (0xff060504)); g.drawEllipse (cx - r, cy - r, 2 * r, 2 * r, 1.0f);
    const float k = r * 0.72f; g.setGradientFill (juce::ColourGradient (juce::Colour (0xffd9bd80), cx, cy - k, juce::Colour (0xff8a6c3b), cx, cy + k, false)); g.fillEllipse (cx - k, cy - k, 2 * k, 2 * k); g.setColour (juce::Colour (0xff8c7346)); g.drawEllipse (cx - k, cy - k, 2 * k, 2 * k, 0.8f);
    g.setColour (juce::Colour (0xfffff4dc)); g.drawLine ({ at (r * 0.4f, a), at (r - 2.0f, a) }, big ? 3.6f : 2.4f);
    if (s.hasKeyboardFocus (false)) { g.setColour (Pal::amber.withAlpha (0.6f)); g.drawEllipse (cx - r, cy - r, 2 * r, 2 * r, 1.5f); }
}

//============================================================================== knob
Knob::Knob (HollowProcessor& p, int i, int diameter, float nameSize) : info (control (i)), size (diameter), nameHeight (nameSize)
{
    slider.setSliderStyle (juce::Slider::RotaryVerticalDrag); slider.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0); slider.setMouseDragSensitivity (220); slider.setDoubleClickReturnValue (true, info.def); slider.setTitle (info.name);
    addAndMakeVisible (slider); link = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (p.apvts, info.id, slider);
    slider.onValueChange = [this] { repaint(); }; getProperties().set ("help", juce::String (info.help));
    const int w = diameter < 64 ? 96 : juce::jmax (diameter, 76); setSize (w, diameter + (int) (nameSize * 1.25f) + 18);
}
void Knob::resized() { slider.setBounds ((getWidth() - size) / 2, 0, size, size); }
void Knob::paint (juce::Graphics& g)
{
    const int nh = (int) (nameHeight * 1.25f); g.setColour (Pal::ink); g.setFont (uiFont (nameHeight)); g.drawText (info.name, 0, size, getWidth(), nh, juce::Justification::centred, false);
    g.setColour (Pal::faint); g.setFont (uiFont (14.0f)); g.drawText (juce::String (juce::roundToInt (slider.getValue())), 0, size + nh - 1, getWidth(), 16, juce::Justification::centred, false);
}

//============================================================================== buttons
void FlatButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    const auto b = getLocalBounds().toFloat(); const bool on = getToggleState();
    if (style == Key)
    {
        g.setColour (on ? Pal::cream : Pal::key.brighter (over ? 0.12f : 0.0f)); g.fillRoundedRectangle (b.reduced (0.5f), 4.0f);
        if (progress > 0.0f && progress < 1.0f) { g.setColour (Pal::amber.withAlpha (0.45f)); g.fillRoundedRectangle (b.reduced (0.5f).withWidth (b.getWidth() * progress), 4.0f); }
        if (! on) { g.setColour (Pal::keyEdge); g.drawLine (4.0f, 1.0f, b.getRight() - 4.0f, 1.0f, 1.0f); }
    }
    if (style == Segment && on) { g.setColour (Pal::cream); g.fillRoundedRectangle (b, 3.0f); }
    g.setColour (on && style != Plain ? Pal::creamInk : (over ? Pal::ink.brighter (0.3f) : Pal::ink)); g.setFont (uiFont (style == Segment ? 16.0f : 15.0f)); g.drawText (getButtonText(), getLocalBounds().translated (0, down ? 1 : 0), juce::Justification::centred, true);
    if (hasKeyboardFocus (false)) { g.setColour (Pal::amber); g.drawRoundedRectangle (b.reduced (1.0f), 3.0f, 1.2f); }
}

Chooser::Chooser (HollowProcessor& p, const juce::String& id)
    : prm (*dynamic_cast<juce::AudioParameterChoice*> (p.apvts.getParameter (id))), link (*p.apvts.getParameter (id), [this] (float v) { current = juce::roundToInt (v); repaint(); if (onChange) onChange (current); })
{
    addAndMakeVisible (prev); addAndMakeVisible (next); prev.onClick = [this] { set (current - 1); }; next.onClick = [this] { set (current + 1); }; setMouseCursor (juce::MouseCursor::PointingHandCursor); link.sendInitialUpdate();
}
void Chooser::set (int i) { const int n = prm.choices.size(); link.setValueAsCompleteGesture ((float) ((i + n) % n)); }
void Chooser::resized() { prev.setBounds (3, 3, 38, getHeight() - 6); next.setBounds (getWidth() - 41, 3, 38, getHeight() - 6); }
void Chooser::paint (juce::Graphics& g) { g.setColour (Pal::dark); g.fillRoundedRectangle (getLocalBounds().toFloat(), 4.0f); g.setColour (Pal::ink); g.setFont (uiFont (16.0f)); g.drawText (prm.choices[current], getLocalBounds().reduced (38, 0), juce::Justification::centred, true); }
void Chooser::mouseUp (const juce::MouseEvent& e)
{
    if (! getLocalBounds().contains (e.getPosition())) return; juce::PopupMenu m; m.setLookAndFeel (&getLookAndFeel()); for (int i = 0; i < prm.choices.size(); ++i) m.addItem (i + 1, prm.choices[i], true, i == current);
    juce::Component::SafePointer<Chooser> safe (this); m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [safe] (int r) { if (safe != nullptr && r > 0) safe->set (r - 1); });
}

//============================================================================== logo
LogoGlow::LogoGlow()
{
    setInterceptsMouseClicks (false, false); const auto src = juce::ImageFileFormat::loadFrom (BinaryData::logo_png, (size_t) BinaryData::logo_pngSize); if (! src.isValid()) return;
    // the bright parts of the picture become the shape
    const int n = 760; const auto scaled = src.convertedToFormat (juce::Image::ARGB).rescaled (n, n, juce::Graphics::highResamplingQuality); juce::Image mask (juce::Image::ARGB, n, n, true);
    { juce::Image::BitmapData a (scaled, juce::Image::BitmapData::readOnly), b (mask, juce::Image::BitmapData::writeOnly); for (int y = 0; y < n; ++y) for (int x = 0; x < n; ++x) b.setPixelColour (x, y, juce::Colours::white.withAlpha (a.getPixelColour (x, y).getBrightness())); }
    auto tint = [&] (juce::Graphics& g, juce::Colour c) { g.setColour (c); g.drawImageAt (mask, 0, 0, true); };
    burnt = juce::Image (juce::Image::ARGB, n, n, true); { juce::Graphics g (burnt); tint (g, Pal::burnt); }
    // soft light around the shape
    const int q = n / 4; auto tiny = mask.rescaled (q, q, juce::Graphics::highResamplingQuality); juce::Image halo (juce::Image::ARGB, q, q, true); juce::ImageConvolutionKernel kernel (11); kernel.createGaussianBlur (3.2f); kernel.applyToImage (halo, tiny, halo.getBounds());
    lit = juce::Image (juce::Image::ARGB, n, n, true); { juce::Graphics g (lit); g.setColour (juce::Colour (0xffd9782a)); g.drawImage (halo, 0, 0, n, n, 0, 0, q, q, true); g.setColour (Pal::glow); g.drawImageAt (mask, 0, 0, true); }
}
void LogoGlow::paint (juce::Graphics& g)
{
    g.reduceClipRegion (0, 101, getWidth(), getHeight() - 101);   // stay on the front panel, not on the wood
    const auto c = getLocalBounds().toFloat().getCentre(); const float r = 225.0f, a = juce::jlimit (0.0f, 1.0f, glow);
    juce::ColourGradient lamp (juce::Colour (0xffc4692c).withAlpha (0.5f * a), c.x + 13.0f, c.y - 8.0f, juce::Colours::transparentBlack, c.x + 13.0f + r * 0.72f, c.y - 8.0f, true); lamp.addColour (0.65, juce::Colour (0xff8a431c).withAlpha (0.18f * a)); g.setGradientFill (lamp); g.fillEllipse (c.x - r, c.y - r, 2 * r, 2 * r);
    g.setOpacity (1.0f); g.drawImageAt (burnt, 0, 0); g.setOpacity (0.85f * a); g.drawImageAt (lit, 0, 0);
}

//============================================================================== panel
HollowPanel::HollowPanel (HollowProcessor& p) : proc (p), body (p, "body_type"), effect (p, "fx_type"), helpText (idleHelp)
{
    setLookAndFeel (&look); setSize (W, H); byControl.assign ((size_t) cCount, nullptr);
    // wood, drawn once
    wood = juce::Image (juce::Image::RGB, W, H, false); { juce::Graphics g (wood); g.fillAll (juce::Colour (0xff553620)); juce::Random r (7); for (int i = 0; i < 130; ++i) { const float y = r.nextFloat() * H, d = (r.nextFloat() - 0.5f) * 16.0f; juce::Path q; q.startNewSubPath (0, y); q.quadraticTo (300, y + d, 540, y); q.quadraticTo (780, y - d, (float) W, y + d * 0.5f); g.setColour ((r.nextBool() ? juce::Colour (0xff3a2212) : juce::Colour (0xff6f4a2c)).withAlpha (0.5f)); g.strokePath (q, juce::PathStrokeType (0.5f + r.nextFloat() * 2.0f)); } }
    addAndMakeVisible (logo); logo.setBounds (147, -48, 760, 760);

    auto btn = [this] (juce::Component& c, int x, int y, int w, int h, const juce::String& text) { addAndMakeVisible (c); c.setBounds (x, y, w, h); help (c, text); };
    btn (prev, 408, 11, 30, 30, "Previous preset"); btn (presetName, 440, 11, 220, 30, "All presets: the built-in ones and your own"); btn (next, 662, 11, 30, 30, "Next preset"); btn (save, 698, 11, 50, 30, "Save these settings as your own preset");
    btn (learn, 764, 10, 92, 32, "Press it and play the guitar for 10 seconds: the plugin then fits itself to it. Press again to forget."); btn (compare, 864, 10, 84, 32, "Switches between before and after at the same volume");
    prev.onClick = [this] { proc.stepPreset (-1); }; next.onClick = [this] { proc.stepPreset (1); }; presetName.onClick = [this] { presetMenu(); }; save.onClick = [this] { savePreset(); }; learn.onClick = [this] { proc.toggleLearn(); };

    // 12-string
    for (int i = 0; i < 3; ++i) { btn (modes[i], 51 + i * 65, 109, 64, 32, i == 0 ? "No extra strings" : i == 1 ? "Follows every note you pluck" : "Finds the chord and strums along"); modes[i].onClick = [this, i] { modeLink->setValueAsCompleteGesture ((float) i); }; }
    add (cTwAmount, 104, 15, 148, 152);
    const int left[2] = { 99, 197 }, rows[2] = { 298, 400 }; add (cSparkle, 62, 15, left[0], rows[0]); add (cDetune, 62, 15, left[1], rows[0]); add (cLoose, 62, 15, left[0], rows[1]); add (cSense, 62, 15, left[1], rows[1]); add (cSpeed, 62, 15, left[0], rows[1]); add (cBass, 62, 15, left[1], rows[1]);

    // middle
    add (cWarmth, 146, 21, 540, 114); btn (body, 430, 436, 220, 38, "Makes it sound like another kind of guitar");

    // effect
    btn (effect, 832, 106, 200, 38, "One effect at a time. For two, put the plugin on the track twice."); add (cFxAmount, 104, 15, 932, 152); const int right[2] = { 883, 981 }; for (int f = 0; f < fxCount - 1; ++f) for (int k = 0; k < 4; ++k) add (cFx0 + f * 4 + k, 62, 15, right[k & 1], rows[k >> 1]);

    // bottom
    const int strip[12] = { cSmooth, cTouch, cSqueak, cBoom, cBody, cRound, cAir, cTune, cMakeRoom, cDistance, cWidth, cOutput }; const int groupX[12] = { 88, 165, 242, 319, 424, 501, 578, 683, 760, 837, 914, 991 }; for (int i = 0; i < 12; ++i) add (strip[i], 66, 15, groupX[i], 620);

    effect.onChange = [this] (int) { showKnobs(); };
    modeLink = std::make_unique<juce::ParameterAttachment> (*proc.apvts.getParameter ("tw_mode"), [this] (float v) { modeShown = juce::roundToInt (v); for (int i = 0; i < 3; ++i) modes[i].setToggleState (i == modeShown, juce::dontSendNotification); showKnobs(); }); modeLink->sendInitialUpdate();
    compareLink = std::make_unique<juce::ParameterAttachment> (*proc.apvts.getParameter ("compare"), [this] (float v) { compare.setToggleState (v > 0.5f, juce::dontSendNotification); compare.setButtonText (v > 0.5f ? "Before" : "Compare"); }); compareLink->sendInitialUpdate(); compare.onClick = [this] { compareLink->setValueAsCompleteGesture (compare.getToggleState() ? 0.0f : 1.0f); };
    addMouseListener (this, true); startTimerHz (24); showKnobs(); timerCallback();
}

HollowPanel::~HollowPanel() { stopTimer(); removeMouseListener (this); setLookAndFeel (nullptr); }

Knob& HollowPanel::add (int c, int diameter, float nameSize, int cx, int top) { auto k = std::make_unique<Knob> (proc, c, diameter, nameSize); auto& r = *k; addAndMakeVisible (r); r.setTopLeftPosition (cx - r.getWidth() / 2, top); byControl[(size_t) c] = &r; knobs.push_back (std::move (k)); return r; }

void HollowPanel::showKnobs()
{
    if (byControl.empty()) return; auto show = [this] (int c, bool on, float alpha) { if (auto* k = byControl[(size_t) c]) { k->setVisible (on); k->setAlpha (alpha); } };
    const float a = modeShown == 0 ? 0.35f : 1.0f; for (int c : { (int) cTwAmount, (int) cSparkle, (int) cDetune }) show (c, true, a); for (int c : { (int) cLoose, (int) cSense }) show (c, modeShown != 2, a); for (int c : { (int) cSpeed, (int) cBass }) show (c, modeShown == 2, a);
    const int f = effect.index(); show (cFxAmount, true, f == 0 ? 0.35f : 1.0f); for (int e = 0; e < fxCount - 1; ++e) for (int k = 0; k < 4; ++k) show (cFx0 + e * 4 + k, e + 1 == f, 1.0f);
}

void HollowPanel::paint (juce::Graphics& g)
{
    g.drawImageAt (wood, 0, 0); const juce::Rectangle<float> face (26, 52, W - 52, H - 78);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff211d19), 0, face.getY(), juce::Colour (0xff161310), 0, face.getBottom(), false)); g.fillRoundedRectangle (face, 5.0f); g.setColour (juce::Colours::black.withAlpha (0.8f)); g.drawRoundedRectangle (face.reduced (1.0f), 5.0f, 2.0f); g.setColour (juce::Colour (0xff7b5434)); g.drawLine (face.getX() + 4, face.getBottom() + 1, face.getRight() - 4, face.getBottom() + 1, 1.0f);
    g.setColour (Pal::ink); g.setFont (uiFont (21.0f, true)); g.drawText ("Glizzarine Hollow", 30, 0, 300, 52, juce::Justification::centredLeft); g.setFont (uiFont (13.0f)); g.setColour (Pal::ink.withAlpha (0.8f)); g.drawText (juce::String (GZH_VERSION), 956, 10, 98, 16, juce::Justification::centredRight); g.drawText (GZH_BUILD_DATE, 956, 26, 98, 16, juce::Justification::centredRight);
    g.setColour (Pal::ink); g.setFont (uiFont (19.0f, true)); g.drawText ("12-string", 48, 72, 200, 28, juce::Justification::centred); g.drawText ("Effect", 832, 72, 200, 28, juce::Justification::centred); g.setColour (Pal::dark); g.fillRoundedRectangle (48.0f, 106.0f, 200.0f, 38.0f, 4.0f);
    g.setColour (Pal::ink); g.setFont (uiFont (15.0f)); g.drawText ("Guitar body", 430, 410, 220, 22, juce::Justification::centred);
    // bottom strip
    g.setColour (Pal::strip); g.fillRect (27.0f, 582.0f, (float) W - 54.0f, 161.0f); g.setColour (Pal::line); g.drawLine (27.0f, 582.0f, (float) W - 27.0f, 582.0f, 1.0f); g.setColour (juce::Colour (0xff3d342b)); g.drawLine (371.0f, 594.0f, 371.0f, 734.0f, 1.0f); g.drawLine (630.0f, 594.0f, 630.0f, 734.0f, 1.0f);
    g.setColour (Pal::ink); g.setFont (uiFont (16.0f, true)); g.drawText ("Clean up", 60, 591, 200, 24, juce::Justification::centredLeft); g.drawText ("Tone", 393, 591, 200, 24, juce::Justification::centredLeft); g.drawText ("In the mix", 652, 591, 200, 24, juce::Justification::centredLeft);
    g.setFont (uiFont (15.0f)); g.drawText (helpText, 30, H - 26, W - 60, 26, juce::Justification::centredLeft);
}

void HollowPanel::mouseMove (const juce::MouseEvent& e)
{
    juce::String t = idleHelp; const auto pos = e.getEventRelativeTo (this).getPosition(); if (getLocalBounds().contains (pos)) for (auto* c = getComponentAt (pos); c != nullptr && c != this; c = c->getParentComponent()) if (c->getProperties().contains ("help")) { t = c->getProperties()["help"].toString(); break; }
    if (t != helpText) { helpText = t; repaint (0, H - 26, W, 26); }
}

void HollowPanel::timerCallback()
{
    smoothPulse = juce::jmax (proc.pulse.load(), smoothPulse * 0.86f); const float w = proc.apvts.getRawParameterValue ("warmth")->load() * 0.01f; logo.setGlow (w * (0.78f + 0.5f * smoothPulse));
    if (presetName.getButtonText() != proc.currentPresetName()) presetName.setButtonText (proc.currentPresetName());
    const bool listening = proc.isLearning(); const float q = proc.learnProgress(); const juce::String t = listening ? "Listening" : (q >= 1.0f ? "Learned" : "Learn"); if (t != learn.getButtonText() || std::abs (learn.progress - (listening ? juce::jmax (0.02f, q) : 0.0f)) > 0.01f) { learn.progress = listening ? juce::jmax (0.02f, q) : 0.0f; learn.setButtonText (t); learn.setToggleState (! listening && q >= 1.0f, juce::dontSendNotification); learn.repaint(); }
}

void HollowPanel::presetMenu()
{
    juce::PopupMenu m, del; m.setLookAndFeel (&look); int id = 1; m.addSectionHeader ("Built in"); for (auto& p : presets()) m.addItem (id++, p.name, true, proc.currentPresetName() == p.name);
    const auto mine = HollowProcessor::userPresetNames(); if (! mine.isEmpty()) { m.addSectionHeader ("Yours"); for (int i = 0; i < mine.size(); ++i) { m.addItem (1000 + i, mine[i], true, proc.currentPresetName() == mine[i]); del.addItem (5000 + i, mine[i]); } m.addSeparator(); m.addSubMenu ("Delete", del); }
    juce::Component::SafePointer<HollowPanel> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetName), [safe, mine] (int r) { if (safe == nullptr || r <= 0) return; if (r >= 5000) safe->proc.deleteUserPreset (mine[r - 5000]); else if (r >= 1000) safe->proc.loadPreset (mine[r - 1000]); else safe->proc.loadPreset (presets()[(size_t) (r - 1)].name); });
}

void HollowPanel::savePreset()
{
    auto* w = new juce::AlertWindow ("Save preset", "Name of your preset:", juce::MessageBoxIconType::NoIcon, this); w->setLookAndFeel (&look); w->addTextEditor ("name", proc.currentPresetName()); w->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey)); w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<HollowPanel> safe (this);
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w] (int result) { const auto name = w->getTextEditorContents ("name").trim(); w->setLookAndFeel (nullptr); if (safe == nullptr || result != 1) return; if (! safe->proc.saveUserPreset (name)) juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Not saved", "Please choose another name. The names of the built-in presets are taken."); }), true);
}

//============================================================================== window
HollowEditor::HollowEditor (HollowProcessor& p) : AudioProcessorEditor (p), panel (p)
{
    addAndMakeVisible (panel); setResizable (true, true); setResizeLimits (HollowPanel::W * 6 / 10, HollowPanel::H * 6 / 10, HollowPanel::W * 18 / 10, HollowPanel::H * 18 / 10); if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) HollowPanel::W / HollowPanel::H);
    setSize (HollowPanel::W, HollowPanel::H);
}
void HollowEditor::resized() { const float s = juce::jmin ((float) getWidth() / HollowPanel::W, (float) getHeight() / HollowPanel::H); panel.setTransform (juce::AffineTransform::scale (s).translated (((float) getWidth() - s * HollowPanel::W) * 0.5f, ((float) getHeight() - s * HollowPanel::H) * 0.5f)); }
