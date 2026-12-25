// Console test: runs the real WAV3GProcessor (the plugin's audio code) on a file and checks it.
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "../src/PluginProcessor.h"
#include "../src/PluginEditor.h"
#include <cstdio>

static int failures = 0;
#define CHECK(cond, msg) do { if (! (cond)) { printf ("FAIL: %s\n", msg); ++failures; } else printf ("ok:   %s\n", msg); } while (0)

static juce::AudioBuffer<float> readFile (const juce::File& f, double& sr)
{
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
    juce::AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples);
    r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
    sr = r->sampleRate;
    return b;
}

static void setParam (WAV3GProcessor& p, const char* id, float plain)
{
    auto* prm = p.apvts.getParameter (id);
    prm->setValueNotifyingHost (prm->convertTo0to1 (plain));
}

// feeds the whole signal through the processor with random block sizes; returns output without latency
static juce::AudioBuffer<float> run (WAV3GProcessor& p, const juce::AudioBuffer<float>& in, int latency, juce::Random& rng,
                                     const std::function<void (int)>& atSample = {})
{
    const int n = in.getNumSamples(), ch = in.getNumChannels();
    juce::AudioBuffer<float> padded (ch, n + latency + 64); padded.clear();
    for (int c = 0; c < ch; ++c) padded.copyFrom (c, 0, in, c, 0, n);
    juce::AudioBuffer<float> out (ch, padded.getNumSamples());
    int pos = 0; juce::MidiBuffer midi;
    while (pos < padded.getNumSamples())
    {
        const int blk = juce::jmin (padded.getNumSamples() - pos, 1 + rng.nextInt (2047));
        if (atSample) atSample (pos);
        juce::AudioBuffer<float> tmp (ch, blk);
        for (int c = 0; c < ch; ++c) tmp.copyFrom (c, 0, padded, c, pos, blk);
        p.processBlock (tmp, midi);
        for (int c = 0; c < ch; ++c) out.copyFrom (c, pos, tmp, c, 0, blk);
        pos += blk;
    }
    juce::AudioBuffer<float> res (ch, n);
    for (int c = 0; c < ch; ++c) res.copyFrom (c, 0, out, c, latency, n);
    return res;
}

static float maxDiff (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
{
    float m = 0.0f;
    for (int c = 0; c < a.getNumChannels(); ++c)
        for (int i = 0; i < a.getNumSamples(); ++i) m = juce::jmax (m, std::abs (a.getSample (c, i) - b.getSample (c, i)));
    return m;
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    if (argc < 3) { printf ("usage: ProcessorTest in.wav offline_reference.wav\n"); return 2; }
    double sr = 0, sr2 = 0;
    auto in  = readFile (juce::File (argv[1]), sr);
    auto ref = readFile (juce::File (argv[2]), sr2);   // produced by tools/offline with WAV3G_PCT=50
    juce::Random rng (1234);

    // ---- 1. processed signal equals the reference engine output, for any host block sizes
    {
        WAV3GProcessor p;
        p.setPlayConfigDetails (in.getNumChannels(), in.getNumChannels(), sr, 512);
        p.prepareToPlay (sr, 512);
        const int lat = p.getLatencySamples();
        CHECK (lat > 0, "latency is reported to the host");
        auto out = run (p, in, lat, rng);
        const float d = maxDiff (out, ref);
        printf ("      max difference to reference engine: %g\n", d);
        CHECK (d < 1e-5f, "plugin output matches the engine");
        CHECK (p.repairedCount.load() > 0, "repair counter counts");
        {
            const uint64_t head = p.waveHead.load();
            int flagged = 0, nonEmpty = 0;
            for (int i = 0; i < WAV3GProcessor::kWaveBins; ++i)
            {
                flagged += p.waveBins[i].repaired.load();
                nonEmpty += (p.waveBins[i].hi.load() - p.waveBins[i].lo.load()) > 1e-4f;
            }
            printf ("      waveform bins: head %llu, with signal %d, highlighted %d\n", (unsigned long long) head, nonEmpty, flagged);
            CHECK (head > 1000 && nonEmpty > 100, "waveform feed is filled");
            CHECK (flagged > 0, "repaired clicks are flagged on the waveform");
        }
    }
    // ---- 2. bypass gives the delayed input
    {
        WAV3GProcessor p;
        p.setPlayConfigDetails (in.getNumChannels(), in.getNumChannels(), sr, 512);
        setParam (p, "bypass", 1.0f);
        p.prepareToPlay (sr, 512);
        auto out = run (p, in, p.getLatencySamples(), rng);
        const float d = maxDiff (out, in);
        printf ("      max difference bypass vs input: %g\n", d);
        CHECK (d < 1e-6f, "bypass is a bit-exact delayed copy");
    }
    // ---- 3. toggling bypass and parameters while playing never produces garbage
    {
        WAV3GProcessor p;
        p.setPlayConfigDetails (in.getNumChannels(), in.getNumChannels(), sr, 512);
        p.prepareToPlay (sr, 512);
        float inPeak = in.getMagnitude (0, in.getNumSamples());
        bool toggled = false;
        auto out = run (p, in, p.getLatencySamples(), rng, [&] (int pos)
        {
            if (pos > 20000 && ! toggled) { setParam (p, "bypass", 1.0f); toggled = true; }
            if (pos > 60000) { setParam (p, "bypass", 0.0f); setParam (p, "sensitivity", 100.0f); }
        });
        bool finite = true;
        for (int c = 0; c < out.getNumChannels(); ++c) for (int i = 0; i < out.getNumSamples(); ++i) finite &= std::isfinite (out.getSample (c, i));
        CHECK (finite, "output stays finite while parameters move");
        CHECK (out.getMagnitude (0, out.getNumSamples()) <= inPeak * 1.5f, "output level stays sane");
    }
    // ---- 4. listen mode returns what was removed (input minus processed)
    {
        WAV3GProcessor p;
        p.setPlayConfigDetails (in.getNumChannels(), in.getNumChannels(), sr, 512);
        setParam (p, "listen", 1.0f);
        p.prepareToPlay (sr, 512);
        auto out = run (p, in, p.getLatencySamples(), rng);
        float maxd = 0;
        for (int c = 0; c < in.getNumChannels(); ++c) for (int i = 0; i < in.getNumSamples(); ++i)
            maxd = juce::jmax (maxd, std::abs ((in.getSample (c, i) - ref.getSample (c, i)) - out.getSample (c, i)));
        printf ("      listen vs (input - reference): %g\n", maxd);
        CHECK (maxd < 1e-5f, "listen mode outputs exactly the removed part");
    }
    // ---- 5. state save / restore
    {
        WAV3GProcessor a, b;
        setParam (a, "sensitivity", 73.0f);
        juce::MemoryBlock mb; a.getStateInformation (mb);
        b.setStateInformation (mb.getData(), (int) mb.getSize());
        CHECK (std::abs (b.apvts.getRawParameterValue ("sensitivity")->load() - 73.0f) < 0.2f, "state restores sensitivity");
    }
    // ---- 6. optional: screenshots of the editor (argv[3] = output prefix)
    if (argc > 3)
    {
        for (int lang = 0; lang < 2; ++lang)
        {
            WAV3GProcessor p;
            setParam (p, "sensitivity", 62.0f);
            setParam (p, "listen", lang == 1 ? 1.0f : 0.0f);
            p.setPlayConfigDetails (in.getNumChannels(), in.getNumChannels(), sr, 512);
            p.prepareToPlay (sr, 512);
            run (p, in, p.getLatencySamples(), rng);
            std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
            ed->setVisible (true);
            auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.5f);
            juce::File out (juce::String (argv[3]) + (lang == 0 ? "_en.png" : "_ru.png"));
            out.deleteFile();
            juce::FileOutputStream fos (out);
            juce::PNGImageFormat png;
            png.writeImageToStream (img, fos);
        }
    }
    if (argc > 3)   // fader end positions
    {
        for (float v : { 0.0f, 100.0f })
        {
            WAV3GProcessor p;
            setParam (p, "sensitivity", v);
            p.setPlayConfigDetails (2, 2, 48000.0, 512);
            p.prepareToPlay (48000.0, 512);
            std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
            ed->setVisible (true);
            auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.5f);
            juce::File out (juce::String (argv[3]) + "_v" + juce::String ((int) v) + ".png");
            out.deleteFile();
            juce::FileOutputStream fos (out);
            juce::PNGImageFormat png;
            png.writeImageToStream (img, fos);
        }
    }
    if (argc > 3)   // rings of the "?" badges on hover
    {
        WAV3GProcessor p;
        setParam (p, "sensitivity", 40.0f);
        p.setPlayConfigDetails (2, 2, 48000.0, 512);
        p.prepareToPlay (48000.0, 512);
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        ed->setVisible (true);
        ed->setSize (1000, (int) (1000.0 * 1037.0 / 1596.0));
        static_cast<WAV3GEditor*> (ed.get())->debugForceHover (true);
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        juce::File out (juce::String (argv[3]) + "_rings.png");
        out.deleteFile();
        juce::FileOutputStream fos (out);
        juce::PNGImageFormat png;
        png.writeImageToStream (img, fos);
    }
    if (argc > 3)   // tooltip look
    {
        WAV3GLookAndFeel laf;
        const auto txt = w3g::tr (w3g::Str::HintSensitivity, w3g::Lang::English);
        auto bnd = laf.getTooltipBounds (txt, { 300, 200 }, { 0, 0, 900, 585 });
        juce::Image img (juce::Image::ARGB, bnd.getWidth() * 2, bnd.getHeight() * 2, true);
        { juce::Graphics g (img); g.addTransform (juce::AffineTransform::scale (2.0f)); laf.drawTooltip (g, txt, bnd.getWidth(), bnd.getHeight()); }
        juce::File out (juce::String (argv[3]) + "_tip.png"); out.deleteFile();
        juce::FileOutputStream fos (out); juce::PNGImageFormat png; png.writeImageToStream (img, fos);
    }
    printf (failures ? "\n%d TEST(S) FAILED\n" : "\nALL TESTS PASSED\n", failures);
    return failures ? 1 : 0;
}
