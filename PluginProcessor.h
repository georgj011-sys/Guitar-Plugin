#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>
#include <array>
#include "Controls.h"

#define GZH_VERSION "v1.0 test 1"
#ifndef GZH_BUILD_DATE
 #define GZH_BUILD_DATE __DATE__
#endif

class HollowProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    HollowProcessor();
    ~HollowProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;
    juce::AudioProcessorParameter* getBypassParameter() const override { return bypassPrm; }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Glizzarine Hollow"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 6.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    juce::AudioProcessorValueTreeState apvts;

    // ---------- presets (message thread)
    static juce::File presetFolder();                // Documents\Glizzarine Hollow\Presets
    static juce::StringArray userPresetNames();
    juce::StringArray allPresetNames() const;        // built-in first, then your own
    void loadPreset (const juce::String& name);
    void stepPreset (int direction);
    bool saveUserPreset (const juce::String& name);
    bool deleteUserPreset (const juce::String& name);
    juce::String currentPresetName() const { return presetName; }

    // ---------- learn (message thread)
    void toggleLearn();                              // start, or forget what was learned
    float learnProgress() const { return learnShown.load(); }    // 0 = adapts by itself, 0..1 = listening, 1 = learned
    bool isLearning() const { return learningShown.load(); }

    std::atomic<float> pulse { 0.0f }, duck { 0.0f };

private:
    void timerCallback() override;
    gz::Params readParams() const;
    void setParam (const juce::String& id, float plainValue);
    void applyParams (const gz::Params& p);
    int wantedLatency() const;

    gz::Engine engine;
    std::array<std::atomic<float>*, gz::cCount> raw {};
    std::atomic<float>* rawMode = nullptr; std::atomic<float>* rawFx = nullptr; std::atomic<float>* rawBody = nullptr; std::atomic<float>* rawCompare = nullptr; std::atomic<float>* rawBypass = nullptr;
    juce::AudioParameterBool* bypassPrm = nullptr;
    juce::AudioBuffer<float> work;
    bool wasPlaying = false;

    // what the plugin knows about the guitar travels between the threads through these
    juce::SpinLock profileLock;
    gz::Profile sharedProfile, incomingProfile;
    bool hasIncoming = false;
    std::atomic<int> learnCommand { 0 };             // 1 = start, 2 = forget
    std::atomic<float> learnShown { 0.0f };
    std::atomic<bool> learningShown { false };
    juce::String presetName { "Warm Guitar" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HollowProcessor)
};
