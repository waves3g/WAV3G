#include "PluginEditor.h"
#include "BinaryData.h"
#include "Fonts.h"

using namespace w3g;
using namespace w3gcol;

// Artwork coordinates: the background sprite is 1596 x 1037 px, everything below is in those pixels.
namespace art
{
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
    setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff1b1c20));
    setColour (juce::PopupMenu::textColourId, text);
    setColour (juce::PopupMenu::headerTextColourId, textDim);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, juce::Colour (0xff3a4048));
    setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
}

juce::Font WAV3GLookAndFeel::boldFont (float h) { return w3g::font (h, w3g::Weight::bold); }
juce::Font WAV3GLookAndFeel::monoFont (float h) { return w3g::font (h, w3g::Weight::regular); }   // About text; name kept for the old call sites

static void layoutTip (const juce::String& t, juce::TextLayout& tl)
{
    juce::AttributedString s;
    s.setJustification (juce::Justification::topLeft);
    s.append (t, w3g::font (14.5f, w3g::Weight::regular), text);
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

static juce::Image prescaleTo (const juce::Image& src, int w, int h, const juce::Component& c)
{
    if (! src.isValid() || w < 1 || h < 1) return {};
    const float ps = displayScaleFor (c) * juce::Component::getApproximateScaleFactorForComponent (&c);
    return src.rescaled (juce::jmax (1, juce::roundToInt ((float) w * ps)),
                         juce::jmax (1, juce::roundToInt ((float) h * ps)), juce::Graphics::highResamplingQuality);
}

static juce::Image prescale (const juce::Image& src, const juce::Component& c) { return prescaleTo (src, c.getWidth(), c.getHeight(), c); }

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
    return juce::Rectangle<float> (x * scale, y * scale + (float) barPx(), w * scale, h * scale).toNearestInt();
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
    constrainer.setFixedAspectRatio ((double) art::W / (double) (art::H + art::barH));
    constrainer.setSizeLimits (480, 328, 1300, 889);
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

    // preset bar and overlays (the overlays are added last so that they sit on top)
    logoImg = loadImg (BinaryData::logo_png, BinaryData::logo_pngSize);
    bar.setLogo (logoImg);
    about.setLogo (logoImg);
    addAndMakeVisible (bar);
    addChildComponent (saveDlg);
    addChildComponent (about);
    bar.onAbout = [this] { about.setVisible (true); about.toFront (false); about.grabKeyboardFocus(); };
    bar.prev.onClick = [this] { stepPreset (-1); };
    bar.next.onClick = [this] { stepPreset (+1); };
    bar.field.onClick = [this] { showPresetMenu(); };
    bar.save.onClick = [this] { openSaveDialog(); };
    bar.menu.onClick = [this] { showMainMenu(); };
    saveDlg.onSave = [this] (const juce::String& name) -> juce::String
    {
        const auto err = w3g::saveUserPreset (name, sens.getValue());
        if (err.isEmpty()) { proc.setPresetName (name.trim().substring (0, 40)); cachedName = {}; refreshBar(); }
        return err;
    };

    sens.onValueChange = [this] { readout.value = sens.getValue(); readout.repaint(); placeCap(); };
    // while the fader is held the cursor is hidden; it is never moved by the plugin, so on release
    // it simply stays where the hand left it
    sens.onDragStart = [this] { sens.setMouseCursor (juce::MouseCursor::NoCursor);     sens.updateMouseCursor(); capView.hot = true;  capView.repaint(); };
    sens.onDragEnd   = [this] { sens.setMouseCursor (juce::MouseCursor::NormalCursor); sens.updateMouseCursor(); capView.hot = false; capView.repaint(); };

    setSize (700, (int) std::lround (700.0 * (art::H + art::barH) / art::W));
    readout.value = sens.getValue();
    applyLanguage();
    refreshBar();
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
    if (++barTick % 60 == 0) cachedName = {};      // pick up preset files changed outside every 2 s
    refreshBar();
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
    bar.setBounds (0, 0, getWidth(), barPx());
    for (auto* o : { (juce::Component*) &saveDlg, (juce::Component*) &about }) o->setBounds (getLocalBounds());
    screen.setBounds (frameRect (art::screen.getX(), art::screen.getY(), art::screen.getWidth(), art::screen.getHeight()));
    readout.setBounds (frameRect (art::readout.getX(), art::readout.getY(), art::readout.getWidth(), art::readout.getHeight()));
    listenButton.setBounds (frameRect (art::listen.getX(), art::listen.getY(), art::listen.getWidth(), art::listen.getHeight()));
    bypassButton.setBounds (frameRect (art::bypass.getX(), art::bypass.getY(), art::bypass.getWidth(), art::bypass.getHeight()));

    // help hit areas: the "?" badge of the artwork (SENSITIVITY) and the badge of each button sprite
    auto hb = [this] (HelpIcon& c, float cx, float cy, float diameter)
    {
        const float d = diameter * scale, x = cx * scale, y = cy * scale + (float) barPx();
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
    const int yTop = juce::roundToInt (art::faderY100 * scale) + barPx(), yBot = juce::roundToInt (art::faderY0 * scale) + barPx();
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
    const int bp = barPx(), bw = getWidth(), bh = getHeight() - bp;
    if (! scaledBg.isValid() || scaledBgW != bw)
    {
        scaledBg = prescaleTo (imgBg, bw, bh, *this);
        scaledBgW = bw;
    }
    g.fillAll (juce::Colour (0xff3a3d42));
    if (scaledBg.isValid())
        g.drawImage (scaledBg, 0, bp, bw, bh, 0, 0, scaledBg.getWidth(), scaledBg.getHeight());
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


// ======================================================================= preset bar and overlays
static juce::Font plainFont (float h) { return w3g::font (h, w3g::Weight::regular); }

static juce::Font barFont (float h, bool bold)
{
    return w3g::font (h, bold ? w3g::Weight::semibold : w3g::Weight::regular);
}

static const juce::Colour barBorder (0xff565c64), barBorderHot (0xff8a919a);

void BarButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    const float cr = juce::jmax (2.0f, r.getHeight() * 0.1f);
    const auto top    = juce::Colour (down ? 0xff23262b : (over ? 0xff4d525a : 0xff41464d));
    const auto bottom = juce::Colour (down ? 0xff2b2f35 : (over ? 0xff353a41 : 0xff2a2e33));
    g.setGradientFill (juce::ColourGradient (top, 0.0f, r.getY(), bottom, 0.0f, r.getBottom(), false));
    g.fillRoundedRectangle (r, cr);
    g.setColour (emphasised ? juce::Colours::white.withAlpha (over ? 1.0f : 0.85f) : (over ? barBorderHot : barBorder));
    g.drawRoundedRectangle (r, cr, 1.0f);

    const auto c = r.getCentre();
    const float u = r.getHeight() * 0.2f;
    g.setColour (juce::Colours::white);
    if (kind == Text)
    {
        g.setFont (barFont (r.getHeight() * 0.5f, true));
        g.drawText (getButtonText(), r.toNearestInt(), juce::Justification::centred, false);
    }
    else if (kind == Prev || kind == Next)
    {
        const float d = kind == Prev ? -1.0f : 1.0f;
        juce::Path p;
        p.addTriangle (c.x + d * u, c.y, c.x - d * u * 0.9f, c.y - u * 1.15f, c.x - d * u * 0.9f, c.y + u * 1.15f);
        g.fillPath (p);
    }
    else   // Menu: three bars
    {
        for (int i = -1; i <= 1; ++i)
            g.fillRect (c.x - u * 1.25f, c.y + (float) i * u * 0.8f - u * 0.17f, u * 2.5f, u * 0.34f);
    }
}

void PresetField::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    const float cr = juce::jmax (2.0f, r.getHeight() * 0.1f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1a1d21), 0.0f, r.getY(), juce::Colour (0xff24282d), 0.0f, r.getBottom(), false));
    g.fillRoundedRectangle (r, cr);
    g.setColour (hover ? barBorderHot : barBorder);
    g.drawRoundedRectangle (r, cr, 1.0f);

    const float seg = r.getHeight() * 1.05f;                       // right part with the drop-down triangle
    g.setColour (barBorder);
    g.fillRect (r.getRight() - seg, r.getY() + 1.0f, 1.0f, r.getHeight() - 2.0f);
    const float u = r.getHeight() * 0.17f;
    juce::Path tri;
    const float tx = r.getRight() - seg * 0.5f;
    tri.addTriangle (tx - u, r.getCentreY() - u * 0.5f, tx + u, r.getCentreY() - u * 0.5f, tx, r.getCentreY() + u * 0.7f);
    g.setColour (juce::Colours::white);
    g.fillPath (tri);

    g.setColour (juce::Colour (0xfff2f2f4));
    g.setFont (barFont (r.getHeight() * 0.52f, false));
    g.drawText (text, r.withTrimmedRight (seg).reduced (r.getHeight() * 0.4f, 0.0f).toNearestInt(), juce::Justification::centred, true);
}

TopBar::TopBar()
{
    save.emphasised = true;
    for (auto* c : { (juce::Component*) &prev, (juce::Component*) &next, (juce::Component*) &save, (juce::Component*) &menu, (juce::Component*) &field })
        addAndMakeVisible (*c);
    setOpaque (true);
}

void TopBar::resized()
{
    const float s = (float) getWidth() / art::W;
    const int h = getHeight(), bh = juce::roundToInt (34.0f * s), y = (h - bh) / 2;
    auto px = [s] (float v) { return juce::roundToInt (v * s); };
    field.setBounds (px (96.0f), y, px (1150.0f), bh);
    prev.setBounds (px (1254.0f), y, px (58.0f), bh);
    next.setBounds (px (1318.0f), y, px (58.0f), bh);
    save.setBounds (px (1384.0f), y, px (124.0f), bh);
    menu.setBounds (px (1516.0f), y, px (68.0f), bh);
    logoArea = { px (6.0f), 0, px (84.0f), h };
}

void TopBar::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    const float s = (float) getWidth() / art::W;
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff202328), 0.0f, 0.0f, juce::Colour (0xff15171a), 0.0f, r.getBottom(), false));
    g.fillRect (r);
    g.setColour (juce::Colours::white.withAlpha (0.06f));
    g.fillRect (r.getX(), 0.0f, r.getWidth(), 1.0f);
    g.setColour (juce::Colour (0xff0b0b0d));
    g.fillRect (r.getX(), r.getBottom() - 2.0f, r.getWidth(), 2.0f);

    // only the logo on the left, then a thin divider
    const float ih = r.getHeight() - 14.0f * s;
    if (logo.isValid())
        g.drawImage (logo, juce::Rectangle<float> (16.0f * s, (r.getHeight() - ih) * 0.5f, ih, ih), juce::RectanglePlacement::centred);
    g.setColour (juce::Colour (0xff2e3238));
    g.fillRect (82.0f * s, 8.0f * s, 1.0f, r.getHeight() - 16.0f * s);
}

// ---- save dialog
SaveDialog::SaveDialog()
{
    ok.emphasised = true;
    addAndMakeVisible (ok);
    addAndMakeVisible (cancel);
    addAndMakeVisible (nameEd);
    nameEd.setMultiLine (false);
    nameEd.setReturnKeyStartsNewLine (false);
    nameEd.setSelectAllWhenFocused (true);
    nameEd.setInputRestrictions (40);
    nameEd.setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff0f1013));
    nameEd.setColour (juce::TextEditor::textColourId, text);
    nameEd.setColour (juce::TextEditor::outlineColourId, line);
    nameEd.setColour (juce::TextEditor::focusedOutlineColourId, juce::Colour (0xffd8dbe0));
    nameEd.setColour (juce::TextEditor::highlightColourId, juce::Colour (0xff5a6a80).withAlpha (0.6f));
    nameEd.setColour (juce::TextEditor::highlightedTextColourId, text);
    nameEd.setColour (juce::CaretComponent::caretColourId, juce::Colours::white);
    nameEd.onReturnKey = [this] { commit(); };
    nameEd.onEscapeKey = [this] { setVisible (false); };
    nameEd.onTextChange = [this] { if (error.isNotEmpty()) { error = {}; repaint(); } };
    ok.onClick = [this] { commit(); };
    cancel.onClick = [this] { setVisible (false); };
    setWantsKeyboardFocus (true);
}

juce::Rectangle<int> SaveDialog::panel() const
{
    const float s = (float) getWidth() / art::W;
    return juce::Rectangle<int> (juce::roundToInt (820.0f * s), juce::roundToInt (330.0f * s)).withCentre (getLocalBounds().getCentre());
}

void SaveDialog::open (const juce::String& suggestion)
{
    error = {};
    nameEd.setText (suggestion, false);
    setVisible (true);
    toFront (false);
    nameEd.grabKeyboardFocus();
    nameEd.selectAll();
}

void SaveDialog::commit()
{
    if (! onSave) return;
    error = onSave (nameEd.getText());
    if (error.isEmpty()) setVisible (false); else repaint();
}

bool SaveDialog::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::escapeKey) { setVisible (false); return true; }
    if (k == juce::KeyPress::returnKey) { commit(); return true; }
    return true;
}

void SaveDialog::resized()
{
    const float s = (float) getWidth() / art::W;
    auto p = panel();
    auto px = [s] (float v) { return juce::roundToInt (v * s); };
    nameEd.setFont (plainFont (34.0f * s));
    nameEd.applyFontToAllText (plainFont (34.0f * s));
    nameEd.setIndents (px (16.0f), px (10.0f));
    nameEd.setBounds (p.getX() + px (36.0f), p.getY() + px (118.0f), p.getWidth() - px (72.0f), px (66.0f));
    const int bw = px (170.0f), bh = px (58.0f), by = p.getBottom() - px (36.0f) - bh;
    ok.setBounds (p.getRight() - px (36.0f) - bw, by, bw, bh);
    cancel.setBounds (ok.getX() - px (14.0f) - bw, by, bw, bh);
}

void SaveDialog::paint (juce::Graphics& g)
{
    const float s = (float) getWidth() / art::W;
    g.fillAll (juce::Colours::black.withAlpha (0.6f));
    const auto p = panel().toFloat();
    g.setColour (juce::Colour (0xff1b1c20));
    g.fillRoundedRectangle (p, 14.0f * s);
    g.setColour (juce::Colour (0xff8a919a));
    g.drawRoundedRectangle (p.reduced (1.0f), 14.0f * s, 1.5f);
    g.setColour (text);
    g.setFont (barFont (44.0f * s, true));
    g.drawText ("Save preset", juce::Rectangle<float> (p.getX() + 36.0f * s, p.getY() + 26.0f * s, p.getWidth() - 72.0f * s, 56.0f * s).toNearestInt(), juce::Justification::centredLeft, false);
    g.setColour (textDim);
    g.setFont (plainFont (26.0f * s));
    g.drawText ("Name", juce::Rectangle<float> (p.getX() + 38.0f * s, p.getY() + 84.0f * s, 300.0f * s, 30.0f * s).toNearestInt(), juce::Justification::centredLeft, false);
    if (error.isNotEmpty())
    {
        g.setColour (juce::Colour (0xffff7a6b));
        g.setFont (plainFont (28.0f * s));
        g.drawText (error, juce::Rectangle<float> (p.getX() + 38.0f * s, p.getY() + 196.0f * s, p.getWidth() * 0.6f, 36.0f * s).toNearestInt(), juce::Justification::centredLeft, true);
    }
}

// ---- About
void AboutPanel::paint (juce::Graphics& g)
{
    const float s = (float) getWidth() / art::W;
    g.fillAll (juce::Colours::black.withAlpha (0.6f));
    const float extra = 46.0f * (float) links.size();
    const auto p = juce::Rectangle<float> (980.0f * s, (700.0f + extra) * s).withCentre (getLocalBounds().toFloat().getCentre());
    const float cr = 14.0f * s;
    g.setColour (juce::Colour (0xff1f2024));
    g.fillRoundedRectangle (p, cr);
    // lower information box, light like the "About" boxes of other plugins
    const auto box = juce::Rectangle<float> (p.getX() + 2.0f, p.getY() + 300.0f * s, p.getWidth() - 4.0f, p.getHeight() - 300.0f * s - 2.0f);
    juce::Path lower; lower.addRoundedRectangle (box.getX(), box.getY(), box.getWidth(), box.getHeight(), cr, cr, false, false, true, true);
    g.setColour (juce::Colour (0xffe9e9ec));
    g.fillPath (lower);
    g.setColour (juce::Colour (0xff8a919a));
    g.drawRoundedRectangle (p, cr, 1.5f);

    const float ls = 150.0f * s;
    if (logo.isValid())
        g.drawImage (logo, juce::Rectangle<float> (p.getCentreX() - ls * 0.5f, p.getY() + 14.0f * s, ls, ls), juce::RectanglePlacement::centred);
    g.setColour (w3gcol::text);
    g.setFont (barFont (74.0f * s, true));
    g.drawText ("WAV3G", juce::Rectangle<float> (p.getX(), p.getY() + 168.0f * s, p.getWidth(), 80.0f * s).toNearestInt(), juce::Justification::centred, false);
    g.setColour (textDim);
    g.setFont (barFont (30.0f * s, false));
    g.drawText ("Mouth De-click", juce::Rectangle<float> (p.getX(), p.getY() + 255.0f * s, p.getWidth(), 36.0f * s).toNearestInt(), juce::Justification::centred, false);

    g.setColour (juce::Colour (0xff17171b));
    g.setFont (WAV3GLookAndFeel::monoFont (29.0f * s));
    const juce::String lines[] = { "WAV3G  Mouth De-click",
                                   juce::String ("Version: ") + w3g::kVersion + "  (VST3, 64-bit)",
                                   juce::String ("Made by ") + w3g::kAuthor,
                                   "Removes mouth clicks, saliva and crackle.",
                                   "Built with JUCE." };
    float y = box.getY() + 24.0f * s;
    for (const auto& l : lines)
    {
        g.drawText (l, juce::Rectangle<float> (box.getX() + 44.0f * s, y, box.getWidth() - 88.0f * s, 38.0f * s).toNearestInt(), juce::Justification::centredLeft, true);
        y += 46.0f * s;
    }
    // links (clickable)
    linkRects.clear();
    for (const auto& l : links)
    {
        const auto row = juce::Rectangle<float> (box.getX() + 44.0f * s, y, box.getWidth() - 88.0f * s, 38.0f * s);
        const juce::String label (l.label);
        g.setColour (juce::Colour (0xff1a56b8));
        const float tw = juce::jmin (row.getWidth(), juce::GlyphArrangement::getStringWidth (WAV3GLookAndFeel::monoFont (29.0f * s), label));
        g.drawText (label, row.toNearestInt(), juce::Justification::centredLeft, true);
        g.fillRect (row.getX(), row.getBottom() - 4.0f * s, tw, juce::jmax (1.0f, 1.5f * s));
        linkRects.push_back (row.withWidth (tw).toNearestInt());
        y += 46.0f * s;
    }
    g.setColour (juce::Colour (0xff6c6c76));
    g.setFont (barFont (24.0f * s, false));
    g.drawText ("Click anywhere to close", box.withTrimmedBottom (14.0f * s).toNearestInt(), juce::Justification::centredBottom, false);
}

int AboutPanel::linkAt (juce::Point<int> p) const
{
    for (int i = 0; i < (int) linkRects.size() && i < (int) links.size(); ++i)
        if (linkRects[(size_t) i].contains (p)) return i;
    return -1;
}

void AboutPanel::mouseMove (const juce::MouseEvent& e)
{
    setMouseCursor (linkAt (e.getPosition()) >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
}

void AboutPanel::mouseDown (const juce::MouseEvent& e)
{
    const int i = linkAt (e.getPosition());
    if (i >= 0) juce::URL (links[(size_t) i].url).launchInDefaultBrowser();
    else setVisible (false);
}

// ======================================================================= editor: presets and menus
void WAV3GEditor::refreshBar()
{
    const auto name = proc.getPresetName();
    if (name != cachedName)
    {
        cachedName = name; cachedFound = false; cachedSens = -1.0;
        for (const auto& p : w3g::allPresets())
            if (p.name.equalsIgnoreCase (name)) { cachedFound = true; cachedSens = p.sensitivity; break; }
    }
    const bool modified = cachedFound && std::abs (sens.getValue() - cachedSens) > 0.05;
    bar.field.setText (name + (modified ? " *" : ""));
}

void WAV3GEditor::stepPreset (int dir)
{
    const auto list = w3g::allPresets();
    if (list.empty()) return;
    const auto cur = proc.getPresetName();
    int idx = -1;
    for (int i = 0; i < (int) list.size(); ++i)
        if (list[(size_t) i].name.equalsIgnoreCase (cur)) { idx = i; break; }
    const int n = (int) list.size();
    idx = idx < 0 ? (dir > 0 ? 0 : n - 1) : (idx + dir + n) % n;
    proc.loadPreset (list[(size_t) idx]);
    cachedName = {};
    refreshBar();
}

void WAV3GEditor::openSaveDialog()
{
    const auto cur = proc.getPresetName();
    saveDlg.open (w3g::isFactoryName (cur) ? w3g::suggestName() : cur);
}

void WAV3GEditor::showPresetMenu()
{
    const auto list = w3g::allPresets();
    const auto cur = proc.getPresetName();
    juce::PopupMenu m;
    bool haveUser = false, curIsUser = false;
    m.addSectionHeader ("Factory");
    for (int i = 0; i < (int) list.size(); ++i)
    {
        const auto& p = list[(size_t) i];
        if (! p.factory && ! haveUser) { m.addSeparator(); m.addSectionHeader ("User"); haveUser = true; }
        const bool isCur = p.name.equalsIgnoreCase (cur);
        if (isCur && ! p.factory) curIsUser = true;
        m.addItem (100 + i, p.name, true, isCur);
    }
    m.addSeparator();
    m.addItem (1, "Save as...");
    if (curIsUser) m.addItem (2, "Delete \"" + cur + "\"");
    m.addItem (3, "Show presets folder");

    juce::Component::SafePointer<WAV3GEditor> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&bar.field).withMinimumWidth (bar.field.getWidth()),
                     [safe, list, cur] (int r)
    {
        if (safe == nullptr || r == 0) return;
        if (r >= 100) { safe->proc.loadPreset (list[(size_t) (r - 100)]); safe->cachedName = {}; safe->refreshBar(); }
        else if (r == 1) safe->openSaveDialog();
        else if (r == 2) { w3g::deleteUserPreset (cur); safe->proc.setPresetName (""); safe->cachedName = {}; safe->refreshBar(); }
        else if (r == 3) { w3g::presetFolder().createDirectory(); w3g::presetFolder().revealToUser(); }
    });
}

void WAV3GEditor::setWidthPercent (int pct)
{
    const int w = juce::roundToInt (700.0f * (float) pct / 100.0f);
    setSize (w, (int) std::lround ((double) w * (art::H + art::barH) / art::W));
}

void WAV3GEditor::showMainMenu()
{
    const int curPct = juce::roundToInt ((float) getWidth() / 700.0f * 100.0f);
    juce::PopupMenu m;
    m.addSectionHeader ("Window size");
    for (int i = 0; i < 4; ++i)
    {
        static const int pcts[4] = { 75, 100, 125, 150 };
        m.addItem (200 + i, juce::String (pcts[i]) + "%", true, std::abs (curPct - pcts[i]) <= 6);
    }
    m.addSeparator();
    m.addItem (1, "Save preset as...");
    m.addItem (3, "Show presets folder");
    m.addSeparator();
    m.addItem (10, "About WAV3G...");

    juce::Component::SafePointer<WAV3GEditor> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&bar.menu), [safe] (int r)
    {
        if (safe == nullptr || r == 0) return;
        static const int pcts[4] = { 75, 100, 125, 150 };
        if (r >= 200 && r < 204) safe->setWidthPercent (pcts[r - 200]);
        else if (r == 1) safe->openSaveDialog();
        else if (r == 3) { w3g::presetFolder().createDirectory(); w3g::presetFolder().revealToUser(); }
        else if (r == 10) { safe->about.setVisible (true); safe->about.toFront (false); safe->about.grabKeyboardFocus(); }
    });
}
