// outSIDer – SID synthesizer
// Copyright (C) 2026  Frank "Xenox" Neumann / Particular Sound
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Widgets.h"
#include "BinaryData.h"
#include "Presets.h"

using namespace juce;

namespace { String U (const char* s) { return String (CharPointer_UTF8 (s)); } }

// ---------------------------------------------------------------------------

void drawProductName (Graphics& g, Rectangle<float> area, float height, Justification just, bool withVersion)
{
    const auto f = fonts::get (height, fonts::Weight::Bold, 0.06f);
    AttributedString a;
    a.append ("out", f, colours::text);
    a.append ("SID", f, colours::accent);
    a.append ("er",  f, colours::text);
   #ifdef JucePlugin_VersionString
    // version number: smaller and darker, so it stays in the background
    if (withVersion)
        a.append (String ("  v") + JucePlugin_VersionString,
                  fonts::get (height * 0.42f, fonts::Weight::SemiBold, 0.08f), colours::text.withAlpha (0.38f));
   #else
    ignoreUnused (withVersion);
   #endif
    a.setJustification (just);
    a.setWordWrap (AttributedString::none);
    a.draw (g, area);
}

// ---------------------------------------------------------------------------

namespace
{
    // dark brushed metal (anodised aluminium): horizontal brush strokes, tiles seamlessly.
    // Made at double resolution so it stays sharp on Retina displays.
    const Image& brushedTile()
    {
        static Image tile = []
        {
            constexpr int W = 1024, H = 512, blurR = 48;
            Image img (Image::ARGB, W, H, true);
            Random rnd (0xB125);
            std::vector<float> noise ((size_t) W), streak ((size_t) W);

            Image::BitmapData bd (img, Image::BitmapData::writeOnly);
            float rowDrift = 0.0f;
            for (int y = 0; y < H; ++y)
            {
                // brightness drifts slowly from row to row, plus a few stronger scratches
                rowDrift = rowDrift * 0.85f + (rnd.nextFloat() * 2.0f - 1.0f) * 0.15f;
                const float rowBase = rowDrift + (rnd.nextFloat() * 2.0f - 1.0f) * 0.35f;
                const bool scratch = rnd.nextFloat() < 0.04f;

                for (auto& n : noise) n = rnd.nextFloat() * 2.0f - 1.0f;

                // horizontal blur, wrapping around so the tile is seamless
                float acc = 0.0f;
                for (int k = -blurR; k <= blurR; ++k) acc += noise[(size_t) ((k + W) % W)];
                for (int x = 0; x < W; ++x)
                {
                    streak[(size_t) x] = acc / (float) (2 * blurR + 1);
                    acc += noise[(size_t) ((x + blurR + 1) % W)] - noise[(size_t) ((x - blurR + W) % W)];
                }

                for (int x = 0; x < W; ++x)
                {
                    float v = rowBase * 0.55f + streak[(size_t) x] * 9.0f + (rnd.nextFloat() * 2.0f - 1.0f) * 0.18f;
                    if (scratch) v += 0.55f;
                    const float a = jlimit (0.0f, 1.0f, std::abs (v) * 0.055f);
                    const uint8 c = v > 0.0f ? 255 : 0;
                    bd.setPixelColour (x, y, Colour (c, c, c, a));
                }
            }
            return img;
        }();
        return tile;
    }
}

void drawScrew (Graphics& g, Point<float> c, float r, float angle)
{
    auto body = Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (c);
    g.setGradientFill (ColourGradient (Colour (0xff3a3a3a), c.x, body.getY(), Colour (0xff161616), c.x, body.getBottom(), false));
    g.fillEllipse (body);
    g.setColour (Colour (0xff0a0a0a));
    g.drawEllipse (body, 0.8f);
    // cross slot
    g.setColour (Colour (0xff0b0b0b));
    const auto t = AffineTransform::rotation (angle).translated (c);
    Path p;
    p.addRectangle (-r * 0.62f, -0.6f, r * 1.24f, 1.2f);
    p.addRectangle (-0.6f, -r * 0.62f, 1.2f, r * 1.24f);
    g.fillPath (p, t);
    // highlight
    g.setColour (Colours::white.withAlpha (0.10f));
    g.drawEllipse (body.reduced (0.9f).translated (0.0f, -0.3f), 0.6f);
}

void drawInset (Graphics& g, Rectangle<float> r, float corner)
{
    Graphics::ScopedSaveState s (g);
    Path clip;
    clip.addRoundedRectangle (r, corner);
    g.reduceClipRegion (clip);
    g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.55f), r.getX(), r.getY(),
                                       Colours::transparentBlack, r.getX(), r.getY() + 5.0f, false));
    g.fillRect (r.withHeight (6.0f));
}

void PanelBox::paint (Graphics& g)
{
    using namespace colours;
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    // dark brushed metal: base tone, brush strokes, diagonal sheen
    g.setGradientFill (ColourGradient (Colour (0xff1d1d1e), r.getX(), r.getY(), Colour (0xff121213), r.getX(), r.getBottom(), false));
    g.fillRoundedRectangle (r, 14.0f);
    {
        Graphics::ScopedSaveState s (g);
        Path clip;
        clip.addRoundedRectangle (r, 14.0f);
        g.reduceClipRegion (clip);

        g.setFillType (FillType (brushedTile(), AffineTransform::scale (0.5f).translated (r.getX(), r.getY())));
        g.fillRect (r);

        // quieter towards the corners: the base tone covers the strokes
        ColourGradient fade (Colour (0xff171718).withAlpha (0.0f), r.getCentreX(), r.getCentreY(),
                             Colour (0xff171718).withAlpha (0.75f), r.getX(), r.getY(), true);
        fade.addColour (0.55, Colour (0xff171718).withAlpha (0.0f));
        g.setFillType (FillType (fade).transformed (AffineTransform::scale (1.0f, r.getHeight() / r.getWidth(), r.getCentreX(), r.getCentreY())));
        g.fillRect (r);

        // wide soft sheen, like light on brushed aluminium
        ColourGradient sheen (Colours::transparentWhite, r.getX(), r.getY(), Colours::transparentWhite, r.getRight(), r.getBottom(), false);
        sheen.addColour (0.30, Colours::white.withAlpha (0.000f));
        sheen.addColour (0.46, Colours::white.withAlpha (0.045f));
        sheen.addColour (0.62, Colours::white.withAlpha (0.000f));
        g.setGradientFill (sheen);
        g.fillRect (r);

        // light edge at the top, shadow at the bottom
        g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.06f), r.getX(), r.getY(),
                                           Colours::transparentWhite, r.getX(), r.getY() + 18.0f, false));
        g.fillRect (r.withHeight (18.0f));
        g.setGradientFill (ColourGradient (Colours::transparentBlack, r.getX(), r.getBottom() - 24.0f,
                                           Colours::black.withAlpha (0.25f), r.getX(), r.getBottom(), false));
        g.fillRect (r.withTop (r.getBottom() - 24.0f));
    }
    g.setColour (panelBorder);
    g.drawRoundedRectangle (r, 14.0f, 1.0f);
    g.setColour (Colours::white.withAlpha (0.06f));
    g.drawLine (r.getX() + 14.0f, r.getY() + 1.0f, r.getRight() - 14.0f, r.getY() + 1.0f, 1.0f);

    if (screws && getWidth() > 120 && getHeight() > 60)
    {
        const float m = 9.0f, sr = 3.6f;
        drawScrew (g, { r.getX() + m, r.getY() + m }, sr, 0.35f);
        drawScrew (g, { r.getRight() - m, r.getY() + m }, sr, 1.10f);
        drawScrew (g, { r.getX() + m, r.getBottom() - m }, sr, 0.80f);
        drawScrew (g, { r.getRight() - m, r.getBottom() - m }, sr, 0.15f);
    }
}

// ---------------------------------------------------------------------------

Scope::Scope (std::function<int (float*, int)> readLatest) : read (std::move (readLatest))
{
    setInterceptsMouseClicks (false, false);
    buf.resize (2048);
    shown.resize (160, 0.0f);
    startTimerHz (30);
}

void Scope::timerCallback()
{
    if (! read || ! isShowing()) return;
    const int n = read (buf.data(), (int) buf.size());
    if (n < 1024) return;
    // trigger on a rising zero crossing in the first half, then show 640 samples
    int start = 0;
    for (int i = 1; i < n - 640; ++i)
        if (buf[(size_t) i - 1] < 0.0f && buf[(size_t) i] >= 0.0f) { start = i; break; }
    float peak = 0.0f;
    for (int i = 0; i < 640; ++i) peak = jmax (peak, std::abs (buf[(size_t) (start + i)]));
    const float target = 0.85f / jmax (0.04f, peak);
    gain += (target - gain) * 0.2f;                       // smooth auto gain
    for (size_t k = 0; k < shown.size(); ++k)
        shown[k] = buf[(size_t) start + k * 4];
    repaint();
}

void Scope::paint (Graphics& g)
{
    using namespace colours;
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    const float corner = r.getHeight() * 0.5f;
    g.setColour (well);
    g.fillRoundedRectangle (r, corner);
    drawInset (g, r, corner);
    g.setColour (pillBorder);
    g.drawRoundedRectangle (r, corner, 1.0f);

    auto a = r.reduced (corner * 0.7f, 4.0f);
    g.setColour (Colours::white.withAlpha (0.06f));
    g.drawHorizontalLine ((int) a.getCentreY(), a.getX(), a.getRight());

    Path p;
    for (size_t k = 0; k < shown.size(); ++k)
    {
        const float x = a.getX() + a.getWidth() * (float) k / (float) (shown.size() - 1);
        const float y = a.getCentreY() - jlimit (-1.0f, 1.0f, shown[k] * gain) * a.getHeight() * 0.5f;
        if (k == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
    }
    g.setColour (accent.withAlpha (0.25f));
    g.strokePath (p, PathStrokeType (3.0f, PathStrokeType::curved, PathStrokeType::rounded));
    g.setColour (accent);
    g.strokePath (p, PathStrokeType (1.4f, PathStrokeType::curved, PathStrokeType::rounded));
}

void Caption::paint (Graphics& g)
{
    const auto t = fonts::upper (text);
    auto f = fontSet ? font : fonts::caption();
    const float w = GlyphArrangement::getStringWidth (f, t);
    if (w > (float) getWidth() && w > 0.0f)
        f = fonts::get (jmax (7.5f, f.getHeight() * (float) getWidth() / w), fonts::Weight::SemiBold, 0.10f);
    g.setFont (f);
    g.setColour (colour);
    g.drawText (t, getLocalBounds(), just, false);
}

// ---------------------------------------------------------------------------

void FineSlider::mouseDown (const MouseEvent& e)
{
    if (e.mods.isPopupMenu())
    {
        if (onContextMenu) onContextMenu();
        return;
    }
    Slider::mouseDown (e);   // starts the host gesture, handles double-click reset
    dragProportion = valueToProportionOfLength (getValue());
    lastPos = e.position;
}

void FineSlider::mouseDrag (const MouseEvent& e)
{
    if (! isEnabled() || e.mods.isPopupMenu()) return;

    const auto delta = e.position - lastPos;
    lastPos = e.position;

    const double pixelsForFullRange = e.mods.isShiftDown() ? 1000.0 : 200.0;
    dragProportion = jlimit (0.0, 1.0, dragProportion + (delta.x - delta.y) / pixelsForFullRange);
    setValue (proportionOfLengthToValue (dragProportion), sendNotificationSync);
}

// ---------------------------------------------------------------------------

Knob::Knob (const String& c) : caption (c)
{
    addAndMakeVisible (caption);
    slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (Slider::TextBoxBelow, false, 80, 18);
    slider.setRotaryParameters (degreesToRadians (225.0f), degreesToRadians (495.0f), true);
    slider.setMouseDragSensitivity (200);
    slider.setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    slider.setColour (Slider::textBoxBackgroundColourId, Colours::transparentBlack);
    slider.setColour (Slider::textBoxTextColourId, colours::text);
    addAndMakeVisible (slider);
}

void Knob::attach (AudioProcessorValueTreeState& s, const String& paramId)
{
    att.reset();
    att = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (s, paramId, slider);
    this->paramId = paramId;
    slider.onContextMenu = [this] { if (contextHandler) contextHandler (*this); };
    if (auto* p = s.getParameter (paramId))
    {
        slider.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
        slider.setTooltip (p->getName (64) + U (" – drag (Shift = fine), double-click = default, click the value to type it (e.g. 120 ms, 1.5 s, 50 %), right-click = MIDI learn"));
    }
}

void Knob::resized()
{
    auto r = getLocalBounds();
    caption.setBounds (r.removeFromTop (16).expanded (2, 0));
    slider.setBounds (r.withTrimmedTop (4));
}

// ---------------------------------------------------------------------------

Segmented::Segmented (StringArray items) : labels (std::move (items)), states ((size_t) labels.size(), false) {}

void Segmented::setSelected (int index)
{
    for (int i = 0; i < labels.size(); ++i) states[(size_t) i] = (i == index);
    repaint();
}

void Segmented::setItemState (int index, bool on)
{
    if (isPositiveAndBelow (index, labels.size())) { states[(size_t) index] = on; repaint(); }
}

Rectangle<float> Segmented::itemBounds (int i) const
{
    auto r = getLocalBounds().toFloat().reduced (4.0f);
    const float w = r.getWidth() / (float) jmax (1, labels.size());
    return { r.getX() + i * w, r.getY(), w, r.getHeight() };
}

int Segmented::itemAt (Point<float> p) const
{
    for (int i = 0; i < labels.size(); ++i)
        if (itemBounds (i).expanded (2.0f).contains (p)) return i;
    return -1;
}

void Segmented::paint (Graphics& g)
{
    using namespace colours;
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (pill);
    g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
    g.setColour (pillBorder);
    g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 1.0f);

    for (int i = 0; i < labels.size(); ++i)
    {
        auto ib = itemBounds (i);
        const bool on = states[(size_t) i];
        if (on)
        {
            g.setColour (pillOn);
            g.fillRoundedRectangle (ib, ib.getHeight() * 0.5f);
        }
        auto f = fonts::get (12.0f, on ? fonts::Weight::Bold : fonts::Weight::SemiBold, 0.08f);
        const float tw = GlyphArrangement::getStringWidth (f, labels[i]);
        const float avail = ib.getWidth() - 8.0f;
        if (tw > avail && tw > 0.0f)
            f = fonts::get (jmax (8.0f, 12.0f * avail / tw), on ? fonts::Weight::Bold : fonts::Weight::SemiBold, 0.02f);
        g.setFont (f);
        g.setColour (on ? text : (i == hover ? text.withAlpha (0.8f) : dim));
        g.drawText (labels[i], ib, Justification::centred, false);
    }
}

void Segmented::mouseDown (const MouseEvent& e)
{
    const int i = itemAt (e.position);
    if (i >= 0 && onClick) onClick (i);
}

void Segmented::mouseMove (const MouseEvent& e)
{
    const int i = itemAt (e.position);
    if (i != hover) { hover = i; repaint(); }
}

void Segmented::mouseExit (const MouseEvent&) { hover = -1; repaint(); }

ChoiceSegmented::ChoiceSegmented (RangedAudioParameter& p, StringArray names)
    : Segmented (names.isEmpty() ? dynamic_cast<AudioParameterChoice&> (p).choices : names)
{
    att = std::make_unique<ParameterAttachment> (p, [this] (float v) { setSelected (roundToInt (v)); });
    onClick = [this] (int i) { att->setValueAsCompleteGesture ((float) i); };
    att->sendInitialUpdate();
}

BoolSegmented::BoolSegmented (StringArray names, Array<RangedAudioParameter*> params) : Segmented (names)
{
    for (int i = 0; i < params.size(); ++i)
    {
        atts.push_back (std::make_unique<ParameterAttachment> (*params[i], [this, i] (float v) { setItemState (i, v > 0.5f); }));
        atts.back()->sendInitialUpdate();
    }
    onClick = [this] (int i) { atts[(size_t) i]->setValueAsCompleteGesture (isItemOn (i) ? 0.0f : 1.0f); };
}

// ---------------------------------------------------------------------------

ValueBox::ValueBox (const String& c, int minV, int maxV, int defaultV) : caption (c), lo (minV), hi (maxV), def (defaultV)
{
    setMouseCursor (MouseCursor::UpDownResizeCursor);
}

void ValueBox::bindParameter (RangedAudioParameter& p)
{
    att = std::make_unique<ParameterAttachment> (p, [this] (float v) { paramValue = roundToInt (v); repaint(); });
    getValue = [this] { return paramValue; };
    setValue = [this] (int v) { att->setValueAsPartOfGesture ((float) v); };
    att->sendInitialUpdate();
}

void ValueBox::paint (Graphics& g)
{
    using namespace colours;
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (pill);
    g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
    drawInset (g, r, r.getHeight() * 0.5f);
    g.setColour (isMouseOverOrDragging() ? faint : pillBorder);
    g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 1.0f);

    auto inner = getLocalBounds().reduced (12, 0);
    g.setFont (fonts::caption());
    g.setColour (dim);
    g.drawText (fonts::upper (caption), inner, Justification::centredLeft, false);
    const int v = getValue ? getValue() : 0;
    g.setFont (fonts::get (12.5f, fonts::Weight::Bold, 0.04f));
    g.setColour (text);
    g.drawText (format ? format (v) : String (v), inner, Justification::centredRight, false);
}

void ValueBox::change (int v)
{
    v = jlimit (lo, hi, v);
    if (setValue && (! getValue || getValue() != v)) setValue (v);
    repaint();
}

void ValueBox::mouseDown (const MouseEvent&)
{
    dragStart = getValue ? getValue() : 0;
    if (att) att->beginGesture();
}

void ValueBox::mouseDrag (const MouseEvent& e)
{
    change (dragStart - e.getDistanceFromDragStartY() / 8);
}

void ValueBox::mouseUp (const MouseEvent&)
{
    if (att) att->endGesture();
}

void ValueBox::mouseDoubleClick (const MouseEvent&)
{
    if (att) att->setValueAsCompleteGesture ((float) def);
    else change (def);
}

void ValueBox::mouseWheelMove (const MouseEvent&, const MouseWheelDetails& w)
{
    const int dir = (w.deltaY + w.deltaX) > 0 ? 1 : -1;
    const int v = jlimit (lo, hi, (getValue ? getValue() : 0) + dir);
    if (att) att->setValueAsCompleteGesture ((float) v);
    else change (v);
}

// ---------------------------------------------------------------------------

LogoButton::LogoButton()
{
    logo = ImageCache::getFromMemory (BinaryData::logo_png, BinaryData::logo_pngSize);
    setMouseCursor (MouseCursor::PointingHandCursor);
    setTooltip ("Credits");
}

void LogoButton::paint (Graphics& g)
{
    using namespace colours;
    // thin frame around the Particular-Sound logo
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (Colours::black);   // the logo picture has a black background
    g.fillRoundedRectangle (r, 10.0f);
    g.setColour (isMouseOver() ? accent.withAlpha (0.6f) : pillBorder);
    g.drawRoundedRectangle (r, 10.0f, 1.0f);
    {
        Graphics::ScopedSaveState s (g);
        g.setOpacity (isMouseOver() ? 1.0f : 0.92f);
        g.drawImage (logo, r.reduced (14.0f, 6.0f), RectanglePlacement::centred);
    }
    drawScrew (g, { r.getX() + 6.5f, r.getCentreY() }, 2.6f, 0.5f);
    drawScrew (g, { r.getRight() - 6.5f, r.getCentreY() }, 2.6f, 1.2f);
}

void LogoButton::mouseUp (const MouseEvent& e)
{
    if (getLocalBounds().contains (e.getPosition()) && onClick) onClick();
}

// ---------------------------------------------------------------------------

CreditsOverlay::CreditsOverlay()
{
    logo = ImageCache::getFromMemory (BinaryData::logo_png, BinaryData::logo_pngSize);
    link.setButtonText ("www.particular-sound.de");
    link.setURL (URL ("https://www.particular-sound.de"));
    link.setFont (fonts::get (15.0f, fonts::Weight::SemiBold, 0.04f), false, Justification::centred);
    addAndMakeVisible (link);
}

Rectangle<int> CreditsOverlay::card() const
{
    return getLocalBounds().withSizeKeepingCentre (640, 520);
}

void CreditsOverlay::resized()
{
    auto c = card();
    link.setBounds (c.getX(), c.getY() + 290, c.getWidth(), 26);
}

void CreditsOverlay::paint (Graphics& g)
{
    using namespace colours;
    g.fillAll (Colours::black.withAlpha (0.72f));

    auto c = card().toFloat();
    g.setColour (Colour (0xff0d0d0d));
    g.fillRoundedRectangle (c, 16.0f);
    g.setColour (panelBorder);
    g.drawRoundedRectangle (c.reduced (0.5f), 16.0f, 1.0f);

    // close cross
    auto x = Rectangle<float> (c.getRight() - 40.0f, c.getY() + 18.0f, 18.0f, 18.0f);
    g.setColour (dim);
    g.drawLine (x.getX(), x.getY(), x.getRight(), x.getBottom(), 1.5f);
    g.drawLine (x.getRight(), x.getY(), x.getX(), x.getBottom(), 1.5f);

    const int cx = (int) c.getX(), cw = (int) c.getWidth();
    int y = (int) c.getY() + 50;
    g.drawImage (logo, Rectangle<float> ((float) cx + 110.0f, (float) y, c.getWidth() - 220.0f, 84.0f), RectanglePlacement::centred);
    y += 120;

    auto line = [&] (const String& t, Font f, Colour col, int h)
    {
        g.setFont (f);
        g.setColour (col);
        g.drawText (t, cx, y, cw, h, Justification::centred, false);
        y += h;
    };
    drawProductName (g, Rectangle<float> ((float) cx, (float) y, (float) cw, 34.0f), 26.0f, Justification::centred);
    y += 40;
    line ("IDEA AND CONCEPT BY", fonts::get (13.0f, fonts::Weight::Bold, 0.10f), text, 22);
    line ("FRANK \"XENOX\" NEUMANN / PARTICULAR-SOUND", fonts::get (13.0f, fonts::Weight::Bold, 0.10f), text, 26);
    y += 6;
    line ("built with Claude", fonts::get (13.0f, fonts::Weight::SemiBold, 0.04f), text, 22);
    y += 50; // link

    g.setColour (panelBorder);
    g.drawHorizontalLine (y, c.getX() + 60.0f, c.getRight() - 60.0f);
    y += 16;

    line ("POWERED BY", fonts::caption(), dim, 20);
    const auto small = fonts::get (11.5f, fonts::Weight::Medium, 0.02f);
    line (U ("reSIDfp – SID emulation by Dag Lem, Antti S. Lankila, Ken Händel, Leandro Nini (GPL v2+)"), small, dim, 18);
    line (U ("JUCE 8 – Raw Material Software (AGPLv3)"), small, dim, 18);
    line (U ("clap-juce-extensions – Paul Walker and the free-audio team (MIT)"), small, dim, 18);
    line (U ("Montserrat – Julieta Ulanovsky and contributors (SIL Open Font License 1.1)"), small, dim, 18);
    y += 8;
    line (U ("outSIDer is free software under the GNU GPL v3 · v") + JucePlugin_VersionString, small, faint.brighter (0.2f), 18);
}

void CreditsOverlay::mouseUp (const MouseEvent&)
{
    setVisible (false);
}

// ---------------------------------------------------------------------------

void SaveIconButton::paintButton (Graphics& g, bool over, bool down)
{
    using namespace colours;
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (down ? pillOn : (over ? pill.brighter (0.06f) : pill));
    g.fillEllipse (r);
    g.setColour (pillBorder);
    g.drawEllipse (r, 1.0f);

    // floppy disk
    const float s = r.getWidth() * 0.44f;
    auto d = Rectangle<float> (s, s).withCentre (r.getCentre());
    const float cut = s * 0.22f;
    Path body;
    body.startNewSubPath (d.getX(), d.getY());
    body.lineTo (d.getRight() - cut, d.getY());
    body.lineTo (d.getRight(), d.getY() + cut);
    body.lineTo (d.getRight(), d.getBottom());
    body.lineTo (d.getX(), d.getBottom());
    body.closeSubPath();
    const auto c = over ? accent : colours::text.withAlpha (0.85f);
    g.setColour (c);
    g.strokePath (body, PathStrokeType (1.4f, PathStrokeType::curved, PathStrokeType::rounded));
    // shutter
    g.drawRect (Rectangle<float> (d.getX() + s * 0.24f, d.getY(), s * 0.44f, s * 0.30f), 1.2f);
    // label
    g.fillRoundedRectangle (Rectangle<float> (d.getX() + s * 0.18f, d.getY() + s * 0.56f, s * 0.64f, s * 0.30f), 1.0f);
}

// ---------------------------------------------------------------------------

SavePresetOverlay::SavePresetOverlay()
{
    setWantsKeyboardFocus (true);

    nameEditor.setFont (fonts::get (15.0f, fonts::Weight::SemiBold, 0.03f));
    nameEditor.setJustification (Justification::centredLeft);
    nameEditor.setIndents (14, 0);
    nameEditor.setColour (TextEditor::backgroundColourId, colours::pill);
    nameEditor.setColour (TextEditor::outlineColourId, colours::pillBorder);
    nameEditor.setColour (TextEditor::focusedOutlineColourId, colours::accent);
    nameEditor.setColour (TextEditor::textColourId, colours::text);
    nameEditor.setTextToShowWhenEmpty ("Preset name", colours::faint);
    nameEditor.setInputRestrictions (48);
    nameEditor.onTextChange = [this] { updateHint(); };
    nameEditor.onReturnKey  = [this] { commit(); };
    nameEditor.onEscapeKey  = [this] { close(); };
    addAndMakeVisible (nameEditor);

    StringArray cats;
    for (const auto& c : bk::presetCategories()) cats.add (c);
    categorySel = std::make_unique<Segmented> (cats);
    categorySel->onClick = [this] (int i) { category = i; categorySel->setSelected (i); nameEditor.grabKeyboardFocus(); };
    categorySel->setSelected (0);
    addAndMakeVisible (*categorySel);

    saveButton.setToggleState (true, dontSendNotification);   // highlighted pill
    saveButton.onClick   = [this] { commit(); };
    cancelButton.onClick = [this] { close(); };
    folderButton.onClick = [this] { if (showFolder) showFolder(); };
    for (auto* b : { &saveButton, &cancelButton, &folderButton }) addAndMakeVisible (b);
}

Rectangle<int> SavePresetOverlay::card() const
{
    return getLocalBounds().withSizeKeepingCentre (580, 316);
}

void SavePresetOverlay::open (const String& suggestedName, const String& suggestedCategory)
{
    const auto& cats = bk::presetCategories();
    category = (int) cats.size() - 1;   // "Other"
    for (int i = 0; i < (int) cats.size(); ++i)
        if (suggestedCategory == String (cats[(size_t) i])) category = i;
    categorySel->setSelected (category);

    nameEditor.setText (suggestedName, false);
    nameEditor.selectAll();
    updateHint();
    setVisible (true);
    toFront (true);
    nameEditor.grabKeyboardFocus();
}

void SavePresetOverlay::close()
{
    setVisible (false);
}

void SavePresetOverlay::updateHint()
{
    const auto name = nameEditor.getText().trim();
    hintIsWarning = name.isNotEmpty() && nameExists && nameExists (name);
    hint = hintIsWarning ? "A preset with this name exists and will be replaced"
                         : "Saved to your user presets";
    saveButton.setButtonText (hintIsWarning ? "Replace" : "Save");
    saveButton.setEnabled (name.isNotEmpty());
    repaint();
}

void SavePresetOverlay::commit()
{
    const auto name = nameEditor.getText().trim();
    if (name.isEmpty() || ! save) return;
    if (save (name, String (bk::presetCategories()[(size_t) category])))
        close();
    else
    {
        hint = "Could not save the preset";
        hintIsWarning = true;
        repaint();
    }
}

void SavePresetOverlay::resized()
{
    auto c = card();
    nameEditor.setBounds (c.getX() + 30, c.getY() + 70, c.getWidth() - 60, 40);
    categorySel->setBounds (c.getX() + 30, c.getY() + 178, c.getWidth() - 60, 34);
    const int by = c.getBottom() - 56;
    saveButton.setBounds (c.getRight() - 30 - 110, by, 110, 34);
    cancelButton.setBounds (c.getRight() - 30 - 110 - 10 - 110, by, 110, 34);
    folderButton.setBounds (c.getX() + 30, by, 130, 34);
}

void SavePresetOverlay::paint (Graphics& g)
{
    using namespace colours;
    g.fillAll (Colours::black.withAlpha (0.72f));
    auto c = card().toFloat();
    g.setColour (Colour (0xff0d0d0d));
    g.fillRoundedRectangle (c, 16.0f);
    g.setColour (panelBorder);
    g.drawRoundedRectangle (c.reduced (0.5f), 16.0f, 1.0f);

    g.setFont (fonts::get (14.0f, fonts::Weight::Bold, 0.16f));
    g.setColour (text);
    g.drawText ("SAVE PRESET", (int) c.getX() + 30, (int) c.getY() + 24, 300, 30, Justification::centredLeft, false);

    g.setFont (fonts::get (11.5f, fonts::Weight::Medium, 0.03f));
    g.setColour (hintIsWarning ? accent : dim);
    g.drawText (hint, (int) c.getX() + 32, (int) c.getY() + 116, (int) c.getWidth() - 64, 22, Justification::centredLeft, false);

    g.setFont (fonts::caption());
    g.setColour (dim);
    g.drawText ("CATEGORY", (int) c.getX() + 32, (int) c.getY() + 152, 200, 18, Justification::centredLeft, false);
}

void SavePresetOverlay::mouseUp (const MouseEvent& e)
{
    if (! card().contains (e.getPosition())) close();
}

bool SavePresetOverlay::keyPressed (const KeyPress& k)
{
    if (k == KeyPress::escapeKey) { close(); return true; }
    if (k == KeyPress::returnKey) { commit(); return true; }
    return false;
}
