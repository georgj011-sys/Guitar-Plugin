#pragma once

#include "PluginProcessor.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <memory>
#include <vector>

namespace Pal
{
    const juce::Colour ink (0xfff0e4cc), faint (0xffb5ab99), amber (0xfff0b860), tickOff (0xff6a5c4c), dark (0xff0c0a08), key (0xff2d2722), keyEdge (0xff51463b),
                       strip (0xff14110e), line (0xff54473a), cream (0xffe9d5a8), creamInk (0xff1b1713), burnt (0xff42362b), glow (0xffe29a4c);
}

inline juce::Font uiFont (float h, bool bold = false) { return juce::Font (juce::FontOptions ("Bahnschrift", h, bold ? juce::Font::bold : juce::Font::plain)); }

class HollowLook : public juce::LookAndFeel_V4
{
public:
    HollowLook();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    juce::Font getPopupMenuFont() override { return uiFont (16.0f); }
};

// one knob with its name and value
class Knob : public juce::Component
{
public:
    Knob (HollowProcessor& p, int controlIndex, int diameter, float nameSize);
    void resized() override;
    void paint (juce::Graphics&) override;
    juce::Slider slider;
private:
    const gz::Control& info; int size; float nameHeight;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> link;
};

class FlatButton : public juce::Button
{
public:
    enum Style { Plain, Key, Segment };
    FlatButton (const juce::String& text, Style s) : juce::Button (text), style (s) { setButtonText (text); setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void paintButton (juce::Graphics&, bool over, bool down) override;
    float progress = 0.0f;                            // Learn fills up while it listens
private:
    Style style;
};

// "<  Halo  >"
class Chooser : public juce::Component
{
public:
    Chooser (HollowProcessor& p, const juce::String& paramID);
    void resized() override;
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    std::function<void (int)> onChange;
    int index() const { return current; }
private:
    void set (int i);
    juce::AudioParameterChoice& prm; int current = 0; FlatButton prev { "<", FlatButton::Plain }, next { ">", FlatButton::Plain };
    juce::ParameterAttachment link;
};

// the logo, burned into the front panel. It glows with Warmth and with every pluck.
class LogoGlow : public juce::Component
{
public:
    LogoGlow();
    void paint (juce::Graphics&) override;
    void setGlow (float g) { if (std::abs (g - glow) > 0.012f) { glow = g; repaint(); } }
private:
    juce::Image burnt, lit; float glow = 0.5f;
};

class HollowPanel : public juce::Component, private juce::Timer
{
public:
    static constexpr int W = 1080, H = 770;
    explicit HollowPanel (HollowProcessor&);
    ~HollowPanel() override;
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent& e) override { mouseMove (e); }
    void mouseExit (const juce::MouseEvent& e) override { mouseMove (e); }
private:
    void timerCallback() override;
    void showKnobs();
    void presetMenu();
    void savePreset();
    Knob& add (int controlIndex, int diameter, float nameSize, int centreX, int top);
    void help (juce::Component& c, const juce::String& text) { c.getProperties().set ("help", text); }

    HollowProcessor& proc;
    HollowLook look;
    juce::Image wood;
    LogoGlow logo;
    std::vector<std::unique_ptr<Knob>> knobs; std::vector<Knob*> byControl;
    FlatButton prev { "<", FlatButton::Plain }, next { ">", FlatButton::Plain }, presetName { "", FlatButton::Plain }, save { "Save", FlatButton::Plain }, learn { "Learn", FlatButton::Key }, compare { "Compare", FlatButton::Key };
    FlatButton modes[3] { { "Off", FlatButton::Segment }, { "Pick", FlatButton::Segment }, { "Strum", FlatButton::Segment } };
    Chooser body, effect;
    std::unique_ptr<juce::ParameterAttachment> modeLink, compareLink;
    juce::String helpText; int modeShown = 0; float smoothPulse = 0.0f;
    static constexpr const char* idleHelp = "Point at a control to see what it does. Double-click a knob to reset it.";
};

class HollowEditor : public juce::AudioProcessorEditor
{
public:
    explicit HollowEditor (HollowProcessor&);
    void paint (juce::Graphics& g) override { g.fillAll (juce::Colour (0xff553620)); }
    void resized() override;
private:
    HollowPanel panel;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HollowEditor)
};
