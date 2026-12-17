#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace gz;

HollowProcessor::HollowProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                          .withInput ("Make Room", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "HOLLOW", createLayout())
{
    for (int i = 0; i < cCount; ++i) raw[(size_t) i] = apvts.getRawParameterValue (control (i).id);
    rawMode = apvts.getRawParameterValue ("tw_mode"); rawFx = apvts.getRawParameterValue ("fx_type"); rawBody = apvts.getRawParameterValue ("body_type");
    rawCompare = apvts.getRawParameterValue ("compare"); rawBypass = apvts.getRawParameterValue ("bypass");
    bypassPrm = dynamic_cast<juce::AudioParameterBool*> (apvts.getParameter ("bypass"));
    startTimerHz (15);
}

HollowProcessor::~HollowProcessor() { stopTimer(); }

juce::AudioProcessorValueTreeState::ParameterLayout HollowProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    auto list = [] (const char* const* names, int n) { juce::StringArray a; for (int i = 0; i < n; ++i) a.add (names[i]); return a; };
    auto full = [] (int i)   // names as Cakewalk shows them
    {
        const juce::String n (control (i).name); if (i >= cTwAmount && i < cFxAmount) return "12-string " + n; if (i == cFxAmount) return "Effect " + n;
        if (i >= cFx0) return juce::String (kFxNames[(i - cFx0) / 4 + 1]) + " " + n; return n;
    };
    for (int i = 0; i < cTwAmount; ++i) layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { control (i).id, 1 }, full (i), juce::NormalisableRange<float> (0.0f, 100.0f), control (i).def));
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "body_type", 1 }, "Guitar body", list (kBodyNames, 4), 0));
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "tw_mode", 1 }, "12-string", list (kModeNames, 3), 0));
    for (int i = cTwAmount; i < cFxAmount; ++i) layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { control (i).id, 1 }, full (i), juce::NormalisableRange<float> (0.0f, 100.0f), control (i).def));
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "fx_type", 1 }, "Effect", list (kFxNames, fxCount), 0));
    for (int i = cFxAmount; i < cCount; ++i) layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { control (i).id, 1 }, full (i), juce::NormalisableRange<float> (0.0f, 100.0f), control (i).def));
    layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "compare", 1 }, "Compare", false));
    layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "bypass", 1 }, "Bypass", false));
    return layout;
}

bool HollowProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    if (out != stereo && out != mono) return false;
    if (in != stereo && in != mono) return false;
    if (in == stereo && out == mono) return false;
    if (layouts.inputBuses.size() > 1) { const auto side = layouts.getChannelSet (true, 1); if (! side.isDisabled() && side != mono && side != stereo) return false; }
    return true;
}

int HollowProcessor::wantedLatency() const { return engine.latency ((int) rawFx->load() == fxBackwards); }

void HollowProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    // everything that was learned stays
    { const juce::SpinLock::ScopedLockType sl (profileLock); if (! hasIncoming) { incomingProfile = sharedProfile; hasIncoming = true; } }
    engine.prepare ((float) sampleRate, samplesPerBlock);
    work.setSize (4, juce::jmax (64, samplesPerBlock), false, true, false);
    { const juce::SpinLock::ScopedLockType sl (profileLock); if (hasIncoming) { engine.setProfile (incomingProfile); hasIncoming = false; } }
    wasPlaying = false;
    setLatencySamples (wantedLatency());
}

Params HollowProcessor::readParams() const
{
    Params p; for (int i = 0; i < cCount; ++i) value (p, i) = raw[(size_t) i]->load();
    p.twelve = (int) rawMode->load(); p.fx = (int) rawFx->load(); p.guitarBody = (int) rawBody->load(); p.compare = rawCompare->load() > 0.5f; p.bypass = rawBypass->load() > 0.5f; return p;
}

void HollowProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples(); if (n <= 0 || work.getNumSamples() <= 0) return;
    const int mainIn = getMainBusNumInputChannels(), mainOut = getMainBusNumOutputChannels(); if (mainIn < 1 || mainOut < 1) { buffer.clear(); return; }

    // messages from the window
    const int cmd = learnCommand.exchange (0); if (cmd == 1) engine.warm.startLearning(); else if (cmd == 2) engine.warm.forget();
    { const juce::SpinLock::ScopedTryLockType sl (profileLock); if (sl.isLocked()) { if (hasIncoming) { engine.setProfile (incomingProfile); hasIncoming = false; } else sharedProfile = engine.snapshot(); } }

    // playback starts: begin from silence, so every playback sounds the same
    bool playing = false; if (auto* ph = getPlayHead()) if (auto pos = ph->getPosition()) playing = pos->getIsPlaying();
    if (playing && ! wasPlaying) engine.restart(); wasPlaying = playing;

    const Params p = readParams();
    const float* side[2] = { nullptr, nullptr };
    if (getBusCount (true) > 1) if (auto* b = getBus (true, 1)) if (b->isEnabled() && b->getNumberOfChannels() > 0) { const int first = getChannelIndexInProcessBlockBuffer (true, 1, 0); if (first < buffer.getNumChannels()) { side[0] = buffer.getReadPointer (first); side[1] = b->getNumberOfChannels() > 1 && first + 1 < buffer.getNumChannels() ? buffer.getReadPointer (first + 1) : side[0]; } }

    // the host may send bigger blocks than it promised
    int at = 0; const int most = work.getNumSamples();
    while (at < n)
    {
        const int m = juce::jmin (most, n - at); float* outL = work.getWritePointer (0); float* outR = work.getWritePointer (1); float* s0 = work.getWritePointer (2); float* s1 = work.getWritePointer (3);
        const float* inL = buffer.getReadPointer (0) + at; const float* inR = mainIn > 1 ? buffer.getReadPointer (1) + at : inL;
        if (side[0] != nullptr) { juce::FloatVectorOperations::copy (s0, side[0] + at, m); juce::FloatVectorOperations::copy (s1, side[1] + at, m); }
        engine.process (inL, inR, side[0] != nullptr ? s0 : nullptr, side[0] != nullptr ? s1 : nullptr, outL, outR, m, p);
        if (mainOut > 1) { buffer.copyFrom (0, at, outL, m); buffer.copyFrom (1, at, outR, m); } else { buffer.copyFrom (0, at, outL, m, 0.5f); buffer.addFrom (0, at, outR, m, 0.5f); }
        at += m;
    }
    for (int c = getTotalNumOutputChannels(); c < buffer.getNumChannels(); ++c) buffer.clear (c, 0, n);

    pulse = engine.pluckPulse(); duck = engine.duckAmount(); learnShown = engine.warm.learnProgress(); learningShown = engine.warm.isLearning();
}

void HollowProcessor::timerCallback()
{
    // Backwards breath has to know the future, so it needs a longer look-ahead than everything else
    if (getSampleRate() > 0.0 && wantedLatency() != getLatencySamples()) setLatencySamples (wantedLatency());
}

void HollowProcessor::toggleLearn() { learnCommand = (learningShown.load() || learnShown.load() >= 1.0f) ? 2 : 1; }

//============================================================================== presets
juce::File HollowProcessor::presetFolder() { return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Glizzarine Hollow").getChildFile ("Presets"); }

juce::StringArray HollowProcessor::userPresetNames()
{
    juce::StringArray a; for (const auto& f : presetFolder().findChildFiles (juce::File::findFiles, false, "*.xml")) a.add (f.getFileNameWithoutExtension()); a.sortNatural(); return a;
}

juce::StringArray HollowProcessor::allPresetNames() const { juce::StringArray a; for (auto& p : presets()) a.add (p.name); a.addArray (userPresetNames()); return a; }

void HollowProcessor::setParam (const juce::String& id, float v)
{
    if (auto* p = apvts.getParameter (id)) { const float x = p->convertTo0to1 (v); if (std::abs (x - p->getValue()) > 1.0e-6f) { p->beginChangeGesture(); p->setValueNotifyingHost (x); p->endChangeGesture(); } }
}

void HollowProcessor::applyParams (const Params& p0)
{
    Params p = p0; for (int i = 0; i < cCount; ++i) if (i != cOutput) setParam (control (i).id, value (p, i));   // your volume stays
    setParam ("tw_mode", (float) p.twelve); setParam ("fx_type", (float) p.fx); setParam ("body_type", (float) p.guitarBody); setParam ("compare", 0.0f);
}

void HollowProcessor::loadPreset (const juce::String& name)
{
    for (size_t i = 0; i < presets().size(); ++i) if (name == presets()[i].name) { applyParams (presetParams ((int) i)); presetName = name; return; }
    const auto file = presetFolder().getChildFile (juce::File::createLegalFileName (name) + ".xml"); std::unique_ptr<juce::XmlElement> xml (juce::parseXML (file)); if (xml == nullptr || ! xml->hasTagName ("HollowPreset")) return;
    Params p; for (int i = 0; i < cCount; ++i) value (p, i) = juce::jlimit (0.0f, 100.0f, (float) xml->getDoubleAttribute (control (i).id, control (i).def));
    p.twelve = juce::jlimit (0, 2, xml->getIntAttribute ("tw_mode")); p.fx = juce::jlimit (0, (int) fxCount - 1, xml->getIntAttribute ("fx_type")); p.guitarBody = juce::jlimit (0, 3, xml->getIntAttribute ("body_type")); applyParams (p); presetName = name;
}

void HollowProcessor::stepPreset (int direction)
{
    const auto a = allPresetNames(); if (a.isEmpty()) return; const int i = a.indexOf (presetName); loadPreset (a[((i < 0 ? 0 : i + direction) + a.size()) % a.size()]);
}

bool HollowProcessor::saveUserPreset (const juce::String& wanted)
{
    const auto name = juce::File::createLegalFileName (wanted.trim()); if (name.isEmpty()) return false; for (auto& q : presets()) if (name.equalsIgnoreCase (q.name)) return false;
    if (! presetFolder().createDirectory()) return false; juce::XmlElement xml ("HollowPreset"); Params p = readParams(); for (int i = 0; i < cCount; ++i) xml.setAttribute (control (i).id, (double) value (p, i));
    xml.setAttribute ("tw_mode", p.twelve); xml.setAttribute ("fx_type", p.fx); xml.setAttribute ("body_type", p.guitarBody); if (! xml.writeTo (presetFolder().getChildFile (name + ".xml"))) return false; presetName = name; return true;
}

bool HollowProcessor::deleteUserPreset (const juce::String& name) { return presetFolder().getChildFile (juce::File::createLegalFileName (name) + ".xml").moveToTrash(); }

//============================================================================== saving inside the song
void HollowProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    std::unique_ptr<juce::XmlElement> xml (apvts.copyState().createXml()); if (xml == nullptr) return;
    Profile q; { const juce::SpinLock::ScopedLockType sl (profileLock); q = hasIncoming ? incomingProfile : sharedProfile; }
    xml->setAttribute ("presetName", presetName); auto* g = xml->createNewChildElement ("GUITAR"); g->setAttribute ("learned", q.learned); g->setAttribute ("gain", (double) q.gainDb); g->setAttribute ("gate", (double) q.gate); g->setAttribute ("boom", (double) q.boom);
    for (int i = 0; i < Profile::bands; ++i) g->setAttribute ("b" + juce::String (i), (double) q.band[i]); for (int i = 0; i < Listener::nn; ++i) g->setAttribute ("c" + juce::String (i), (double) q.cents[i]);
    copyXmlToBinary (*xml, destData);
}

void HollowProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xml (getXmlFromBinary (data, sizeInBytes)); if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return;
    presetName = xml->getStringAttribute ("presetName", "Warm Guitar");
    if (auto* g = xml->getChildByName ("GUITAR"))
    {
        auto num = [g] (const juce::String& id, float def, float lo, float hi) { const auto v = (float) g->getDoubleAttribute (id, def); return std::isfinite (v) ? juce::jlimit (lo, hi, v) : def; };
        Profile q; q.learned = g->getBoolAttribute ("learned"); q.gainDb = num ("gain", q.gainDb, -24, 48); q.gate = num ("gate", q.gate, -60, 80); q.boom = num ("boom", q.boom, -90, 20);
        for (int i = 0; i < Profile::bands; ++i) q.band[i] = num ("b" + juce::String (i), q.band[i], -90, 80); for (int i = 0; i < Listener::nn; ++i) q.cents[i] = num ("c" + juce::String (i), 0, -42, 42);
        const juce::SpinLock::ScopedLockType sl (profileLock); incomingProfile = sharedProfile = q; hasIncoming = true;
    }
    if (auto* g = xml->getChildByName ("GUITAR")) xml->removeChildElement (g, true);
    xml->removeAttribute ("presetName"); apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* HollowProcessor::createEditor() { return new HollowEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new HollowProcessor(); }
