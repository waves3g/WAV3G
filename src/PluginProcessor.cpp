#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Strings.h"
#include <BinaryData.h>

using juce::ParameterID;

juce::AudioProcessorValueTreeState::ParameterLayout WAV3GProcessor::createLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;

    p.push_back (std::make_unique<juce::AudioParameterFloat> (
        ParameterID { "sensitivity", 2 }, "Sensitivity",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 50.0f,
        juce::AudioParameterFloatAttributes().withLabel ("%")));

    p.push_back (std::make_unique<juce::AudioParameterBool> (ParameterID { "listen", 1 }, "Listen (clicks only)", false));
    p.push_back (std::make_unique<juce::AudioParameterBool> (ParameterID { "bypass", 1 }, "Bypass", false));

    return { p.begin(), p.end() };
}

WAV3GProcessor::WAV3GProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "WAV3G", createLayout())
{
    pSens   = apvts.getRawParameterValue ("sensitivity");
    pListen = apvts.getRawParameterValue ("listen");
    pBypass = apvts.getRawParameterValue ("bypass");
}

bool WAV3GProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    if (in != out) return false;
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void WAV3GProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentRate = sampleRate;
    preparedChannels = juce::jlimit (1, 2, getTotalNumInputChannels());
    maxBlock = juce::jmax (64, samplesPerBlock);

    engine.prepare (sampleRate, preparedChannels);
    const int latency = engine.latencySamples();
    setLatencySamples (latency);

    dryRing.assign ((size_t) preparedChannels, std::vector<float> ((size_t) latency, 0.0f));
    dryPos = 0;
    dryBlock.setSize (preparedChannels, maxBlock, false, true, false);
    bypassMix.reset (sampleRate, 0.006);
    bypassMix.setCurrentAndTargetValue (pBypass->load() > 0.5f ? 1.0f : 0.0f);
    repairedCount.store (0);
    binSamples = juce::jmax (16, (int) std::lround (sampleRate * kBinSeconds));
    binFill = 0; binLo = binHi = 0.0f; inputCount = 0;
    for (auto& b : waveBins) { b.lo.store (0.0f); b.hi.store (0.0f); b.repaired.store (0); }
    waveHead.store (0);
}

double WAV3GProcessor::getTailLengthSeconds() const
{
    return currentRate > 0.0 ? (double) engine.latencySamples() / currentRate : 0.0;
}

void WAV3GProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numCh = juce::jmin (buffer.getNumChannels(), preparedChannels);
    const int total = buffer.getNumSamples();
    if (numCh <= 0 || total <= 0) return;
    for (int c = numCh; c < buffer.getNumChannels(); ++c) buffer.clear (c, 0, total);

    engine.setSensitivityPercent (pSens->load());
    engine.setListen      (pListen->load() > 0.5f);
    bypassMix.setTargetValue (pBypass->load() > 0.5f ? 1.0f : 0.0f);

    const int ringLen = (int) dryRing[0].size();

    for (int start = 0; start < total; start += maxBlock)
    {
        const int n = juce::jmin (maxBlock, total - start);

        // 1) dry copy, delayed by the latency of the engine
        for (int c = 0; c < numCh; ++c)
        {
            float* data = buffer.getWritePointer (c) + start;
            float* dry = dryBlock.getWritePointer (c);
            auto& ring = dryRing[(size_t) c];
            int pos = dryPos;
            for (int i = 0; i < n; ++i)
            {
                dry[i] = ring[(size_t) pos];
                ring[(size_t) pos] = data[i];
                if (++pos >= ringLen) pos = 0;
            }
        }
        dryPos = (dryPos + n) % ringLen;

        // 2) the engine works in place
        const float* inPtrs[2]  = { nullptr, nullptr };
        float*       outPtrs[2] = { nullptr, nullptr };
        for (int c = 0; c < numCh; ++c)
        {
            outPtrs[c] = buffer.getWritePointer (c) + start;
            inPtrs[c]  = outPtrs[c];
        }
        // live waveform of the incoming audio (before the engine overwrites it)
        for (int i = 0; i < n; ++i)
        {
            float v = outPtrs[0][i];
            for (int c = 1; c < numCh; ++c) if (std::abs (outPtrs[c][i]) > std::abs (v)) v = outPtrs[c][i];
            binLo = juce::jmin (binLo, v); binHi = juce::jmax (binHi, v);
            if (++binFill >= binSamples)
            {
                const uint64_t head = waveHead.load (std::memory_order_relaxed);
                auto& b = waveBins[head % kWaveBins];
                b.lo.store (binLo); b.hi.store (binHi); b.repaired.store (0);
                waveHead.store (head + 1, std::memory_order_release);
                binFill = 0; binLo = binHi = 0.0f;
            }
        }

        engine.process (inPtrs, outPtrs, n);
        inputCount += n;

        // mark repaired spots on the waveform (event positions are on the input timeline)
        {
            const uint64_t head = waveHead.load (std::memory_order_relaxed);
            for (const auto& ev : engine.lastEvents())
            {
                const long long b0 = ev.first / binSamples, b1 = juce::jmax (ev.first, ev.second - 1) / binSamples;
                for (long long bi = b0; bi <= b1; ++bi)
                    if (bi >= 0 && (uint64_t) bi < head && head - (uint64_t) bi < (uint64_t) kWaveBins)
                        waveBins[(uint64_t) bi % kWaveBins].repaired.store (1);
            }
        }

        // 3) bypass cross-fade
        if (bypassMix.isSmoothing() || bypassMix.getTargetValue() > 0.5f)
        {
            for (int i = 0; i < n; ++i)
            {
                const float m = bypassMix.getNextValue();
                for (int c = 0; c < numCh; ++c)
                {
                    float& o = outPtrs[c][i];
                    o += (dryBlock.getReadPointer (c)[i] - o) * m;
                }
            }
        }
    }
    repairedCount.store (engine.repairCounter());
}

juce::String WAV3GProcessor::getPresetName() const
{
    const auto n = apvts.state.getProperty ("preset").toString();
    return n.isEmpty() ? juce::String ("Default") : n;
}

void WAV3GProcessor::setPresetName (const juce::String& n) { apvts.state.setProperty ("preset", n, nullptr); }

void WAV3GProcessor::loadPreset (const w3g::Preset& p)
{
    if (auto* par = apvts.getParameter ("sensitivity"))
    {
        par->beginChangeGesture();
        par->setValueNotifyingHost (par->convertTo0to1 ((float) p.sensitivity));
        par->endChangeGesture();
    }
    setPresetName (p.name);
}

juce::AudioProcessorEditor* WAV3GProcessor::createEditor() { return new WAV3GEditor (*this); }

void WAV3GProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void WAV3GProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new WAV3GProcessor(); }
