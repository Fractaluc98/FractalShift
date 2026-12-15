#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "ShiftEngine.h"
#include "StepEngine.h"
#include "Presets.h"

class FractalShiftProcessor : public juce::AudioProcessor, private juce::AsyncUpdater
{
public:
    FractalShiftProcessor();
    ~FractalShiftProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "FractalShift"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    // Host program list = factory presets
    int getNumPrograms() override;
    int getCurrentProgram() override { return juce::jmax (0, currentFactory); }
    void setCurrentProgram (int index) override { loadFactory (index); }
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // ---- presets
    void loadFactory (int index);
    bool loadUserPreset (const juce::File& f);
    bool saveUserPreset (const juce::String& name);
    void initPreset();
    static juce::File userPresetFolder();
    juce::Array<juce::File> getUserPresets() const;
    juce::String getPresetName() const { return presetName; }
    void stepPreset (int delta);   // walks factory then user presets

    // ---- A/B compare
    void switchAB();
    bool isB() const { return abIsB; }

    // ---- shared
    juce::UndoManager undo;
    juce::AudioProcessorValueTreeState apvts;
    fs::ShiftEngine engine;
    fs::StepEngine stepEngine;
    bool isStepMode() const { return (int) p[pMode]->load() == 2; }
    bool isRollMode() const { return (int) p[pMode]->load() == 3; }
    float peakL() const { return isStepMode() ? stepEngine.uiPeakL.load() : engine.uiPeakL.load(); }
    float peakR() const { return isStepMode() ? stepEngine.uiPeakR.load() : engine.uiPeakR.load(); }
    std::atomic<int> presetVersion { 0 };

    fs::Settings currentSettings() const;
    double getEngineSampleRate() const { return engine.getSampleRate(); }

    static constexpr int stateVersion = 1;

private:
    void applyValues (const std::map<juce::String, float>& real, const juce::String& name);
    std::map<juce::String, float> defaults() const;
    void notifyPreset();

    juce::String presetName { "Init" };
    int currentFactory = -1;
    juce::File currentUserFile;
    juce::ValueTree abOther;
    bool abIsB = false;

    void handleAsyncUpdate() override { setLatencySamples (wantedLatency.load()); }
    std::atomic<int> wantedLatency { 0 };
    int lastMode = -1;

    static constexpr int numParams = 27;
    std::atomic<float>* p[numParams] {};
    enum { pGrid, pPitch, pFine, pChunks, pFade, pMode, pScale, pRange, pRangeMode,
           pDecay, pDrift, pSpread, pTrigger, pChance, pHold, pMix, pOut, pSens, pLoop, pReset,
           pRollLen, pRollFrom, pRollTo, pRollShape, pRollPitch, pRollBuild, pDetect };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FractalShiftProcessor)
};
