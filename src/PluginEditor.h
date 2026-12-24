#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include "Strings.h"

// ---------------------------------------------------------------------------------------
// Flat 2D look. All colours live here.
namespace w3gcol
{
    const juce::Colour bg      { 0xff1e1e22 };
    const juce::Colour panel   { 0xff17171b };
    const juce::Colour line    { 0xff3a3a42 };
    const juce::Colour text    { 0xffe6e6ea };
    const juce::Colour textDim { 0xff8e8e98 };
    const juce::Colour accent  { 0xfff5b82e };
    const juce::Colour wave    { 0xffc9ccd2 };
    const juce::Colour ink     { 0xff111111 };   // dark engraved text on the metal
}

class WAV3GLookAndFeel : public juce::LookAndFeel_V4
{
public:
    WAV3GLookAndFeel();
    // the slider and the buttons are painted by the editor from the 3D-rendered sprites
    void drawLinearSlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider::SliderStyle, juce::Slider&) override {}
    int  getSliderThumbRadius (juce::Slider&) override { return thumbRadius; }
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override {}
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool, bool) override {}
    void drawTooltip (juce::Graphics&, const juce::String& text, int width, int height) override;
    juce::Rectangle<int> getTooltipBounds (const juce::String& tipText, juce::Point<int> screenPos, juce::Rectangle<int> parentArea) override;

    static juce::Font boldFont (float height);
    static juce::Font monoFont (float height);
    int thumbRadius = 40;
};

// invisible hit area over the "?" badge of the artwork: shows a tooltip, faint ring on hover
class HelpIcon : public juce::Component, public juce::SettableTooltipClient
{
public:
    void paint (juce::Graphics&) override;
    void mouseEnter (const juce::MouseEvent&) override { hover = true; repaint(); }
    void mouseExit  (const juce::MouseEvent&) override { hover = false; repaint(); }
    juce::Rectangle<float> ring;     // exact circle around the badge, in this component's coordinates
private:
    bool hover = false;
};

// ---------------------------------------------------------------------------------------
class WAV3GEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit WAV3GEditor (WAV3GProcessor&);
    ~WAV3GEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void parentHierarchyChanged() override;

private:
    void timerCallback() override;
    void forceSoftwareRenderer();
    w3g::Lang lang() const;
    void applyLanguage();
    void paintWaveform (juce::Graphics&, juce::Rectangle<float>);
    void paintReadout (juce::Graphics&, juce::Rectangle<float>);
    void paintButton (juce::Graphics&, const juce::TextButton&, const juce::Image& off, const juce::Image& on);
    void rebuildCache (float physicalScale);
    juce::Rectangle<int> frameRect (float x, float y, float w, float h) const;   // artwork pixels -> editor pixels

    WAV3GProcessor& proc;
    WAV3GLookAndFeel laf;

    juce::Image imgBg, imgCap, imgListenOff, imgListenOn, imgBypassOff, imgBypassOn;      // originals
    juce::Image cBg, cCap, cListenOff, cListenOn, cBypassOff, cBypassOn;                  // pre-scaled to the screen pixels
    bool capWasActive = false;
    float cachePs = 0.0f;
    int cacheW = 0;
    juce::ComponentBoundsConstrainer constrainer;

    juce::Slider sens;
    juce::TextButton listenButton, bypassButton;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> sensAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> listenAtt, bypassAtt;
    HelpIcon helpSens, helpListen, helpBypass;

    juce::Rectangle<int> screenRect, readoutRect, faderRect, capSize;
    float scale = 1.0f;
    float displayPeak = 0.25f;
    w3g::Lang shownLang = w3g::Lang::English;

    juce::TooltipWindow tooltipWindow { this, 350 };   // keep last: parent must be constructed

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WAV3GEditor)
};
