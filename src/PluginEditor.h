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

// invisible hit area over a "?" badge: shows a tooltip, exact ring on hover
class HelpIcon : public juce::Component, public juce::SettableTooltipClient
{
public:
    void paint (juce::Graphics&) override;
    void mouseEnter (const juce::MouseEvent&) override { hover = true; repaint(); }
    void mouseExit  (const juce::MouseEvent&) override { hover = false; repaint(); }
    void forceHover (bool b) { hover = b; repaint(); }
    juce::Rectangle<float> ring;     // exact circle around the badge, in this component's coordinates
private:
    bool hover = false;
};

// a pre-scaled picture inside its own component: JUCE repaints each one independently of the others
class SpriteView : public juce::Component
{
public:
    void setSource (const juce::Image& i) { src = i; scaled = {}; }
    void resized() override { scaled = {}; }
    void paint (juce::Graphics&) override;
protected:
    const juce::Image& pixels();
    juce::Image src, scaled;
};

class CapView : public SpriteView          // the fader cap; never takes mouse events
{
public:
    CapView() { setInterceptsMouseClicks (false, false); }
    void paint (juce::Graphics&) override;
    bool hot = false;
};

class SpriteButton : public juce::Button   // LISTEN / BYPASS: toggle with an "off" and an "on" picture
{
public:
    SpriteButton() : juce::Button ({}) { setClickingTogglesState (true); }
    void setSources (const juce::Image& offImage, const juce::Image& onImage) { off = offImage; on = onImage; sOff = sOn = {}; }
    void resized() override { sOff = sOn = {}; }
    void paintButton (juce::Graphics&, bool over, bool down) override;
private:
    juce::Image off, on, sOff, sOn;
};

// the slider takes mouse events only on the cap itself; everywhere else on the scale it does nothing
class FaderSlider : public juce::Slider
{
public:
    bool hitTest (int x, int y) override { return cap.contains (x, y); }
    juce::Rectangle<int> cap;
};

class ScreenView : public juce::Component  // live waveform
{
public:
    explicit ScreenView (WAV3GProcessor& p) : proc (p) { setInterceptsMouseClicks (false, false); }
    void paint (juce::Graphics&) override;
private:
    WAV3GProcessor& proc;
    float displayPeak = 0.25f;
};

class ReadoutView : public juce::Component // 7-segment value display
{
public:
    ReadoutView() { setInterceptsMouseClicks (false, false); }
    void paint (juce::Graphics&) override;
    double value = 50.0;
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
    void debugForceHover (bool on) { helpSens.forceHover (on); helpListen.forceHover (on); helpBypass.forceHover (on); }

private:
    void timerCallback() override;
    void forceSoftwareRenderer();
    void applyLanguage();
    void placeCap();
    juce::Rectangle<int> frameRect (float x, float y, float w, float h) const;   // artwork pixels -> editor pixels

    WAV3GProcessor& proc;
    WAV3GLookAndFeel laf;

    juce::Image imgBg, scaledBg;
    int scaledBgW = 0;
    juce::ComponentBoundsConstrainer constrainer;

    ScreenView screen;
    ReadoutView readout;
    SpriteButton listenButton, bypassButton;
    FaderSlider sens;
    CapView capView;
    HelpIcon helpSens, helpListen, helpBypass;

    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> sensAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> listenAtt, bypassAtt;

    float scale = 1.0f;
    float capCx = 0.0f;                // centre x of the cap, editor pixels
    int capW = 0, capH = 0;
    bool capWasActive = false;

    juce::TooltipWindow tooltipWindow { this, 350 };   // keep last: parent must be constructed

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WAV3GEditor)
};
