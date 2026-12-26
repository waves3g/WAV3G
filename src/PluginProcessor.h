#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>
#include <memory>
#include "Wav3gEngine.h"
#include "Presets.h"

class WAV3GProcessor : public juce::AudioProcessor
{
public:
    WAV3GProcessor();
    ~WAV3GProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "WAV3G"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override;

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;

    // ---- presets: the name of the current preset is saved with the project
    juce::String getPresetName() const;
    void setPresetName (const juce::String&);
    void loadPreset (const w3g::Preset&);

    // ---- live waveform feed for the editor (written by the audio thread, read by the GUI)
    static constexpr int kWaveBins = 512;
    static constexpr double kBinSeconds = 0.008;                // 512 bins = ~4.1 s of scrolling history
    struct WaveBin { std::atomic<float> lo { 0.0f }, hi { 0.0f }; std::atomic<uint8_t> repaired { 0 }; };
    WaveBin waveBins[kWaveBins];
    std::atomic<uint64_t> waveHead { 0 };                       // number of completed bins
    std::atomic<uint64_t> repairedCount { 0 };

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    wav3g::Engine engine;
    int preparedChannels = 0;
    int maxBlock = 0;
    int binSamples = 384;
    int binFill = 0;
    float binLo = 0.0f, binHi = 0.0f;
    long long inputCount = 0;                 // samples fed to the engine since prepare
    double currentRate = 0.0;

    // dry path for bypass (delayed by the engine latency)
    std::vector<std::vector<float>> dryRing;
    int dryPos = 0;
    juce::AudioBuffer<float> dryBlock;
    juce::SmoothedValue<float> bypassMix;      // 0 = processed, 1 = dry

    std::atomic<float>* pSens = nullptr;
    std::atomic<float>* pListen = nullptr;
    std::atomic<float>* pBypass = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WAV3GProcessor)
};
