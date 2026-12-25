#include "PluginEditor.h"
#include "BinaryData.h"

using namespace w3g;
using namespace w3gcol;

// Artwork coordinates: the background sprite is 1596 x 1037 px, everything below is in those pixels.
namespace art
{
    constexpr float W = 1596.0f, H = 1037.0f;
    const juce::Rectangle<float> screen   { 204.0f, 161.0f, 727.0f, 446.0f };   // black window of the display
    const juce::Rectangle<float> listen   { 145.0f, 701.0f, 402.0f, 69.0f };
    const juce::Rectangle<float> bypass   { 587.0f, 701.0f, 402.0f, 69.0f };
    constexpr float faderX = 1299.0f, faderY100 = 234.0f, faderY0 = 795.0f;           // slot centre; cap centre at 100 / at 0 (cap stays fully inside the slot)
    constexpr float capW = 63.0f, capH = 128.0f;   // small enough to stay inside the slot at 0 and 100
    const juce::Rectangle<float> readout  { 1243.0f, 899.0f, 114.0f, 88.0f };
    const juce::Point<float>     helpSens { 1445.5f, 107.5f };
    constexpr float helpD = 52.0f;
}

static juce::Image loadImg (const void* d, int n) { return juce::ImageFileFormat::loadFrom (d, (size_t) n); }

// ======================================================================= look and feel
WAV3GLookAndFeel::WAV3GLookAndFeel()
{
    setColour (juce::TooltipWindow::textColourId, text);
}

juce::Font WAV3GLookAndFeel::boldFont (float h) { return juce::Font (juce::FontOptions {}.withHeight (h).withStyle ("Bold")); }
juce::Font WAV3GLookAndFeel::monoFont (float h) { return juce::Font (juce::FontOptions { juce::Font::getDefaultMonospacedFontName(), h, juce::Font::plain }); }

static void layoutTip (const juce::String& t, juce::TextLayout& tl)
{
    juce::AttributedString s;
    s.setJustification (juce::Justification::topLeft);
    s.append (t, juce::Font (juce::FontOptions {}.withHeight (13.5f)), text);
    tl.createLayout (s, 250.0f);
}

void WAV3GLookAndFeel::drawTooltip (juce::Graphics& g, const juce::String& t, int w, int h)
{
    auto r = juce::Rectangle<float> ((float) w, (float) h).reduced (0.5f);
    g.setColour (juce::Colour (0xf2121215));
    g.fillRoundedRectangle (r, 7.0f);
    g.setColour (accent);
    g.drawRoundedRectangle (r, 7.0f, 1.0f);
    juce::TextLayout tl; layoutTip (t, tl);
    tl.draw (g, juce::Rectangle<float> (12.0f, 9.0f, (float) w - 24.0f, (float) h - 18.0f));
}

juce::Rectangle<int> WAV3GLookAndFeel::getTooltipBounds (const juce::String& t, juce::Point<int> pos, juce::Rectangle<int> area)
{
    juce::TextLayout tl; layoutTip (t, tl);
    const int w = (int) std::ceil (tl.getWidth()) + 24, h = (int) std::ceil (tl.getHeight()) + 18;
    return juce::Rectangle<int> (pos.x > area.getCentreX() ? pos.x - (w + 12) : pos.x + 18,
                                 pos.y > area.getCentreY() ? pos.y - (h + 6)  : pos.y + 20, w, h)
           .constrainedWithin (area.reduced (4));
}

void HelpIcon::paint (juce::Graphics& g)
{
    if (! hover) return;
    g.setColour (juce::Colour (0xfff5b82e));
    g.drawEllipse (ring, 2.0f);
}

// ======================================================================= sprites
static float displayScaleFor (const juce::Component& c)
{
    if (auto* d = juce::Desktop::getInstance().getDisplays().getDisplayForRect (c.getScreenBounds()))
        return juce::jmax (1.0f, (float) d->scale);
    return 1.0f;
}

static juce::Image prescale (const juce::Image& src, const juce::Component& c)
{
    if (! src.isValid() || c.getWidth() < 1 || c.getHeight() < 1) return {};
    const float ps = displayScaleFor (c) * juce::Component::getApproximateScaleFactorForComponent (&c);
    return src.rescaled (juce::jmax (1, juce::roundToInt ((float) c.getWidth() * ps)),
                         juce::jmax (1, juce::roundToInt ((float) c.getHeight() * ps)), juce::Graphics::highResamplingQuality);
}

const juce::Image& SpriteView::pixels()
{
    if (! scaled.isValid()) scaled = prescale (src, *this);
    return scaled;
}

void SpriteView::paint (juce::Graphics& g)
{
    const auto& im = pixels();
    if (im.isValid()) g.drawImage (im, 0, 0, getWidth(), getHeight(), 0, 0, im.getWidth(), im.getHeight());
}

void CapView::paint (juce::Graphics& g)
{
    SpriteView::paint (g);
    if (hot)    // plain amber outline, like the cap of the NS1
    {
        g.setColour (juce::Colour (0xfff5b82e));
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (1.2f), 2.0f, 2.2f);
    }
}

void SpriteButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    const bool isOn = getToggleState();
    auto& cache = isOn ? sOn : sOff;
    if (! cache.isValid()) cache = prescale (isOn ? on : off, *this);
    const int dy = (down && ! isOn) ? 1 : 0;
    if (cache.isValid()) g.drawImage (cache, 0, dy, getWidth(), getHeight(), 0, 0, cache.getWidth(), cache.getHeight());
    if (over && ! isOn)
    {
        g.setColour (juce::Colours::white.withAlpha (0.06f));
        g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (2.0f), 6.0f);
    }
}

// ======================================================================= editor
juce::Rectangle<int> WAV3GEditor::frameRect (float x, float y, float w, float h) const
{
    return juce::Rectangle<float> (x * scale, y * scale, w * scale, h * scale).toNearestInt();
}

WAV3GEditor::WAV3GEditor (WAV3GProcessor& p) : juce::AudioProcessorEditor (&p), proc (p), screen (p)
{
    setLookAndFeel (&laf);
    imgBg = loadImg (BinaryData::background_png, BinaryData::background_pngSize);
    capView.setSource (loadImg (BinaryData::fader_cap_png, BinaryData::fader_cap_pngSize));
    listenButton.setSources (loadImg (BinaryData::btn_listen_off_png, BinaryData::btn_listen_off_pngSize),
                             loadImg (BinaryData::btn_listen_on_png,  BinaryData::btn_listen_on_pngSize));
    bypassButton.setSources (loadImg (BinaryData::btn_bypass_off_png, BinaryData::btn_bypass_off_pngSize),
                             loadImg (BinaryData::btn_bypass_on_png,  BinaryData::btn_bypass_on_pngSize));

    setOpaque (true);
    constrainer.setFixedAspectRatio ((double) art::W / (double) art::H);
    constrainer.setSizeLimits (480, 312, 1300, 845);
    setConstrainer (&constrainer);
    setResizable (true, true);

    addAndMakeVisible (screen);
    addAndMakeVisible (readout);
    addAndMakeVisible (listenButton);
    addAndMakeVisible (bypassButton);

    sens.setSliderStyle (juce::Slider::LinearVertical);
    sens.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
    sens.setSliderSnapsToMousePosition (false);      // grab the cap and move it; clicking on the scale does nothing
    sens.setDoubleClickReturnValue (true, 50.0);
    addAndMakeVisible (sens);
    addAndMakeVisible (capView);
    sensAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "sensitivity", sens);
    listenAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "listen", listenButton);
    bypassAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "bypass", bypassButton);

    for (auto* h : { &helpSens, &helpListen, &helpBypass }) addAndMakeVisible (*h);

    sens.onValueChange = [this] { readout.value = sens.getValue(); readout.repaint(); placeCap(); };
    // while the fader is held the cursor is hidden; it is never moved by the plugin, so on release
    // it simply stays where the hand left it
    sens.onDragStart = [this] { sens.setMouseCursor (juce::MouseCursor::NoCursor);     sens.updateMouseCursor(); capView.hot = true;  capView.repaint(); };
    sens.onDragEnd   = [this] { sens.setMouseCursor (juce::MouseCursor::NormalCursor); sens.updateMouseCursor(); capView.hot = false; capView.repaint(); };

    setSize (700, (int) std::lround (700.0 * art::H / art::W));
    readout.value = sens.getValue();
    applyLanguage();
    startTimerHz (30);
}

WAV3GEditor::~WAV3GEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void WAV3GEditor::applyLanguage()
{
    helpSens.setTooltip (tr (Str::HintSensitivity, Lang::English));
    helpListen.setTooltip (tr (Str::HintListen, Lang::English));
    helpBypass.setTooltip (tr (Str::HintBypass, Lang::English));
}

void WAV3GEditor::forceSoftwareRenderer()
{
    // JUCE 8's Direct2D renderer drops sprites on partial repaints inside some hosts; the plain software renderer is solid
    if (auto* peer = getPeer())
        if (peer->getCurrentRenderingEngine() != 0)
            peer->setCurrentRenderingEngine (0);
}

void WAV3GEditor::parentHierarchyChanged() { forceSoftwareRenderer(); }

void WAV3GEditor::timerCallback()
{
    forceSoftwareRenderer();
    screen.repaint();
    const bool hot = sens.isMouseOverOrDragging();
    if (hot != capView.hot) { capView.hot = hot; capView.repaint(); }
}

void WAV3GEditor::placeCap()
{
    const float cy = (float) sens.getY() + (float) sens.getPositionOfValue (sens.getValue());
    const int x = juce::roundToInt (capCx - (float) capW * 0.5f), y = juce::roundToInt (cy - (float) capH * 0.5f);
    capView.setBounds (x, y, capW, capH);
    sens.cap = capView.getBounds() - sens.getPosition();     // the only place where the slider reacts to the mouse
}

void WAV3GEditor::resized()
{
    scale = (float) getWidth() / art::W;
    screen.setBounds (frameRect (art::screen.getX(), art::screen.getY(), art::screen.getWidth(), art::screen.getHeight()));
    readout.setBounds (frameRect (art::readout.getX(), art::readout.getY(), art::readout.getWidth(), art::readout.getHeight()));
    listenButton.setBounds (frameRect (art::listen.getX(), art::listen.getY(), art::listen.getWidth(), art::listen.getHeight()));
    bypassButton.setBounds (frameRect (art::bypass.getX(), art::bypass.getY(), art::bypass.getWidth(), art::bypass.getHeight()));

    // help hit areas: the "?" badge of the artwork (SENSITIVITY) and the badge of each button sprite
    auto hb = [this] (HelpIcon& c, float cx, float cy, float diameter)
    {
        const float d = diameter * scale, x = cx * scale, y = cy * scale;
        const auto outer = juce::Rectangle<float> (d + 8.0f, d + 8.0f).withCentre ({ x, y }).getSmallestIntegerContainer();
        c.setBounds (outer);
        c.ring = juce::Rectangle<float> (d, d).withCentre ({ x - (float) outer.getX(), y - (float) outer.getY() });
    };
    hb (helpSens, art::helpSens.x, art::helpSens.y, art::helpD);
    hb (helpListen, art::listen.getX() + art::listen.getWidth() * 0.8833f, art::listen.getY() + art::listen.getHeight() * 0.4605f, 44.0f);
    hb (helpBypass, art::bypass.getX() + art::bypass.getWidth() * 0.8844f, art::bypass.getY() + art::bypass.getHeight() * 0.4605f, 44.0f);

    // fader: bounds chosen so that value 100 lands exactly on the top end of the travel and 0 on the bottom end
    // whatever inset JUCE applies at the ends (measured, not assumed)
    capW = juce::roundToInt (art::capW * scale);
    capH = juce::roundToInt (art::capH * scale);
    const int r = capH / 2;
    laf.thumbRadius = r;
    const int x0 = juce::roundToInt ((art::faderX - 40.0f) * scale), w = juce::roundToInt (80.0f * scale);
    const int yTop = juce::roundToInt (art::faderY100 * scale), yBot = juce::roundToInt (art::faderY0 * scale);
    capCx = art::faderX * scale;
    int inset = r;
    for (int k = 0; k < 3; ++k)
    {
        sens.setBounds (x0, yTop - inset, w, (yBot - yTop) + 2 * inset);
        inset = juce::jlimit (0, r * 2, juce::roundToInt (sens.getPositionOfValue (sens.getMaximum())));
    }
    sens.setBounds (x0, yTop - inset, w, (yBot - yTop) + 2 * inset);
    sens.setMouseDragSensitivity (juce::jmax (50, yBot - yTop));    // the cap follows the mouse 1:1, only up and down
    placeCap();

    scaledBg = {};
}

void WAV3GEditor::paint (juce::Graphics& g)
{
    if (! scaledBg.isValid() || scaledBgW != getWidth())
    {
        scaledBg = prescale (imgBg, *this);
        scaledBgW = getWidth();
    }
    g.fillAll (juce::Colour (0xff3a3d42));
    if (scaledBg.isValid())
        g.drawImage (scaledBg, 0, 0, getWidth(), getHeight(), 0, 0, scaledBg.getWidth(), scaledBg.getHeight());
}

void ScreenView::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0xff05070a));
    g.fillRect (r);

    auto inner = r.reduced (1.0f, 8.0f);
    const float midY = inner.getCentreY(), half = inner.getHeight() * 0.5f;
    g.setColour (juce::Colour (0xff3a4048).withAlpha (0.8f));
    g.drawHorizontalLine ((int) midY, inner.getX() + 6.0f, inner.getRight() - 6.0f);

    constexpr int N = WAV3GProcessor::kWaveBins;
    const uint64_t head = proc.waveHead.load (std::memory_order_acquire);
    const float x0 = inner.getX() + 6.0f, w = inner.getWidth() - 12.0f, step = w / (float) N;

    // auto-scaling: follow the loudest bin in view, slowly
    float peak = 0.0f;
    for (int i = 0; i < N; ++i)
    {
        if (head < (uint64_t) (N - i)) continue;
        const auto& b = proc.waveBins[(head - (uint64_t) (N - i)) % N];
        peak = juce::jmax (peak, std::abs (b.lo.load()), std::abs (b.hi.load()));
    }
    displayPeak += (juce::jmax (0.12f, peak) - displayPeak) * 0.08f;
    const float gain = 0.92f / displayPeak;

    const bool bypassed = proc.apvts.getRawParameterValue ("bypass")->load() > 0.5f;
    for (int i = 0; i < N; ++i)
    {
        if (head < (uint64_t) (N - i)) continue;           // not written yet
        const auto& b = proc.waveBins[(head - (uint64_t) (N - i)) % N];
        const float x = x0 + (float) i * step;
        const float top = midY - juce::jlimit (-1.0f, 1.0f, b.hi.load() * gain) * half;
        const float bot = midY - juce::jlimit (-1.0f, 1.0f, b.lo.load() * gain) * half;
        const bool rep = b.repaired.load() != 0 && ! bypassed;
        if (rep)
        {
            g.setColour (accent.withAlpha (0.16f));
            g.fillRect (x - 1.5f, inner.getY(), step + 3.0f, inner.getHeight());
        }
        g.setColour (rep ? accent : wave);
        g.fillRect (x, top, juce::jmax (1.0f, step), juce::jmax (1.5f, bot - top));
    }
    // fade the oldest part on the left
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff05070a), r.getX(), 0.0f, juce::Colour (0x0005070a), r.getX() + 60.0f, 0.0f, false));
    g.fillRect (r.getX() + 1.0f, r.getY() + 1.0f, 60.0f, r.getHeight() - 2.0f);
}

// 7-segment digits for the numeric readout
static void drawSegDigit (juce::Graphics& g, juce::Rectangle<float> c, int d, juce::Colour on)
{
    static const int mask[10] = { 0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f };   // a b c d e f g
    const float t = c.getWidth() * 0.17f, w = c.getWidth(), h = c.getHeight();
    auto hseg = [&] (float y) { juce::Path p; const float x0 = c.getX() + t * 0.6f, x1 = c.getRight() - t * 0.6f;
        p.startNewSubPath (x0, y); p.lineTo (x0 + t * 0.6f, y - t * 0.5f); p.lineTo (x1 - t * 0.6f, y - t * 0.5f);
        p.lineTo (x1, y); p.lineTo (x1 - t * 0.6f, y + t * 0.5f); p.lineTo (x0 + t * 0.6f, y + t * 0.5f); p.closeSubPath(); return p; };
    auto vseg = [&] (float x, float ya, float yb) { juce::Path p;
        p.startNewSubPath (x, ya); p.lineTo (x + t * 0.5f, ya + t * 0.6f); p.lineTo (x + t * 0.5f, yb - t * 0.6f);
        p.lineTo (x, yb); p.lineTo (x - t * 0.5f, yb - t * 0.6f); p.lineTo (x - t * 0.5f, ya + t * 0.6f); p.closeSubPath(); return p; };
    const float yt = c.getY() + t * 0.5f, ym = c.getY() + h * 0.5f, yb = c.getBottom() - t * 0.5f;
    const float xl = c.getX() + t * 0.5f, xr = c.getRight() - t * 0.5f;
    (void) w;
    const juce::Path segs[7] = { hseg (yt), vseg (xr, yt + t * 0.3f, ym - t * 0.3f), vseg (xr, ym + t * 0.3f, yb - t * 0.3f),
                                 hseg (yb), vseg (xl, ym + t * 0.3f, yb - t * 0.3f), vseg (xl, yt + t * 0.3f, ym - t * 0.3f), hseg (ym) };
    for (int i = 0; i < 7; ++i)
        if (mask[d] & (1 << i)) { g.setColour (on.withAlpha (0.28f)); g.strokePath (segs[i], juce::PathStrokeType (t * 1.1f)); g.setColour (on); g.fillPath (segs[i]); }
}

void ReadoutView::paint (juce::Graphics& g)
{
    const auto box = getLocalBounds().toFloat();
    const double v = value;
    const juce::String s = v >= 99.95 ? juce::String ("100") : juce::String (v, 1);
    const juce::Colour on (0xffff8a1e);
    const float ch = box.getHeight() * 0.44f, cw = ch * 0.52f, gap = cw * 0.28f, dotW = cw * 0.38f;
    float total = 0.0f;
    for (auto c : s) total += (c == '.' ? dotW : cw) + gap;
    total -= gap;
    float x = box.getCentreX() - total * 0.5f;
    const float y = box.getCentreY() - ch * 0.5f;
    for (auto c : s)
    {
        if (c == '.')
        {
            g.setColour (on);
            g.fillEllipse (x + dotW * 0.5f - cw * 0.09f, y + ch - cw * 0.17f, cw * 0.18f, cw * 0.18f);
            x += dotW + gap;
        }
        else { drawSegDigit (g, { x, y, cw, ch }, c - '0', on); x += cw + gap; }
    }
}

