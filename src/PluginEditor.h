#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include "Strings.h"
#include "Presets.h"
#include "Branding.h"

// artwork size: the background sprite is 1596 x 1037, the preset bar on top adds barH more rows
namespace art { constexpr float W = 1596.0f, H = 1037.0f, barH = 54.0f; }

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
// preset bar (top) and two overlays: save dialog and About
class BarButton : public juce::Button
{
public:
    enum Kind { Text, Prev, Next, Menu };
    explicit BarButton (Kind k, const juce::String& label = {}) : juce::Button (label), kind (k) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void paintButton (juce::Graphics&, bool over, bool down) override;
    bool emphasised = false;          // white outline (OK in the save dialog)
private:
    Kind kind;
};

class PresetField : public juce::Component
{
public:
    PresetField() { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void paint (juce::Graphics&) override;
    void mouseEnter (const juce::MouseEvent&) override { hover = true; repaint(); }
    void mouseExit  (const juce::MouseEvent&) override { hover = false; repaint(); }
    void mouseUp (const juce::MouseEvent& e) override { if (e.mouseWasClicked() && contains (e.getPosition())) { if (onClick) onClick(); } }
    void setText (const juce::String& t) { if (t != text) { text = t; repaint(); } }
    std::function<void()> onClick;
private:
    juce::String text;
    bool hover = false;
};

class TopBar : public juce::Component
{
public:
    TopBar();
    void setLogo (const juce::Image& i) { logo = i; }
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent& e) override { if (e.mouseWasClicked() && logoArea.contains (e.getPosition()) && onAbout) onAbout(); }

    BarButton prev { BarButton::Prev }, next { BarButton::Next }, save { BarButton::Text, "Save" }, menu { BarButton::Menu };
    PresetField field;
    std::function<void()> onAbout;
private:
    juce::Image logo;
    juce::Rectangle<int> logoArea;
};

class SaveDialog : public juce::Component
{
public:
    SaveDialog();
    void open (const juce::String& suggestion);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override {}          // swallow clicks: nothing behind the dialog reacts
    bool keyPressed (const juce::KeyPress&) override;
    std::function<juce::String (const juce::String&)> onSave;     // returns an error text, empty = saved
    juce::TextEditor nameEd;
private:
    void commit();
    juce::Rectangle<int> panel() const;
    BarButton ok { BarButton::Text, "Save" }, cancel { BarButton::Text, "Cancel" };
    juce::String error;
};

class AboutPanel : public juce::Component
{
public:
    AboutPanel() { links = w3g::links(); setMouseCursor (juce::MouseCursor::NormalCursor); }
    void setLogo (const juce::Image& i) { logo = i; }
    void setLinks (std::vector<w3g::Link> l) { links = std::move (l); repaint(); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseMove (const juce::MouseEvent& e) override;
    bool keyPressed (const juce::KeyPress&) override { setVisible (false); return true; }
private:
    int linkAt (juce::Point<int> p) const;
    juce::Image logo;
    std::vector<w3g::Link> links;
    std::vector<juce::Rectangle<int>> linkRects;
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
    // for the snapshot tests
    void debugShowAbout() { about.setVisible (true); about.toFront (false); }
    void debugSetLinks (std::vector<w3g::Link> l) { about.setLinks (std::move (l)); }
    void debugShowSave() { openSaveDialog(); }
    void debugHideOverlays() { about.setVisible (false); saveDlg.setVisible (false); }
    void debugRefreshBar() { cachedName = {}; refreshBar(); }
    void debugStep (int d) { stepPreset (d); }
    juce::String debugSaveAs (const juce::String& name) { return saveDlg.onSave ? saveDlg.onSave (name) : juce::String(); }

private:
    void timerCallback() override;
    void forceSoftwareRenderer();
    void applyLanguage();
    void placeCap();
    void refreshBar();
    void showPresetMenu();
    void showMainMenu();
    void openSaveDialog();
    void stepPreset (int dir);
    void setWidthPercent (int pct);
    int barPx() const { return juce::roundToInt (art::barH * scale); }
    juce::Rectangle<int> frameRect (float x, float y, float w, float h) const;   // artwork pixels -> editor pixels

    WAV3GProcessor& proc;
    WAV3GLookAndFeel laf;

    juce::Image imgBg, scaledBg;
    int scaledBgW = 0;
    juce::String cachedName;           // preset shown in the bar and its stored value
    double cachedSens = -1.0;
    bool cachedFound = false;
    int barTick = 0;
    juce::ComponentBoundsConstrainer constrainer;

    ScreenView screen;
    ReadoutView readout;
    SpriteButton listenButton, bypassButton;
    FaderSlider sens;
    CapView capView;
    HelpIcon helpSens, helpListen, helpBypass;
    TopBar bar;
    SaveDialog saveDlg;
    AboutPanel about;
    juce::Image logoImg;

    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> sensAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> listenAtt, bypassAtt;

    float scale = 1.0f;
    float capCx = 0.0f;                // centre x of the cap, editor pixels
    int capW = 0, capH = 0;
    bool capWasActive = false;

    juce::TooltipWindow tooltipWindow { this, 350 };   // keep last: parent must be constructed

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WAV3GEditor)
};
