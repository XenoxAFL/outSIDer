// outSIDer – SID synthesizer
// Copyright (C) 2026  Frank "Xenox" Neumann / Particular Sound
// SPDX-License-Identifier: GPL-3.0-or-later

#include "LookAndFeel.h"
#include "BinaryData.h"

using namespace juce;

namespace fonts
{
    static Typeface::Ptr typeface (Weight w)
    {
        static Typeface::Ptr medium   = Typeface::createSystemTypefaceFor (BinaryData::MontserratMedium_ttf,   BinaryData::MontserratMedium_ttfSize);
        static Typeface::Ptr semibold = Typeface::createSystemTypefaceFor (BinaryData::MontserratSemiBold_ttf, BinaryData::MontserratSemiBold_ttfSize);
        static Typeface::Ptr bold     = Typeface::createSystemTypefaceFor (BinaryData::MontserratBold_ttf,     BinaryData::MontserratBold_ttfSize);
        switch (w)
        {
            case Weight::Medium: return medium;
            case Weight::Bold:   return bold;
            case Weight::SemiBold:
            default:             return semibold;
        }
    }

    Font get (float height, Weight w, float tracking)
    {
        return Font (FontOptions (typeface (w)).withHeight (height).withKerningFactor (tracking));
    }
}

SidManiaLookAndFeel::SidManiaLookAndFeel()
{
    using namespace colours;
    setColour (ResizableWindow::backgroundColourId, bg);
    setColour (Label::textColourId, text);
    setColour (Slider::textBoxTextColourId, text);
    setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    setColour (Slider::textBoxBackgroundColourId, Colours::transparentBlack);
    setColour (Slider::textBoxHighlightColourId, accent.withAlpha (0.35f));
    setColour (TextButton::buttonColourId, pill);
    setColour (TextButton::buttonOnColourId, pillOn);
    setColour (TextButton::textColourOffId, dim);
    setColour (TextButton::textColourOnId, text);
    setColour (ComboBox::backgroundColourId, pill);
    setColour (ComboBox::textColourId, text);
    setColour (ComboBox::outlineColourId, pillBorder);
    setColour (ComboBox::arrowColourId, dim);
    setColour (PopupMenu::backgroundColourId, Colour (0xff161616));
    setColour (PopupMenu::textColourId, text);
    setColour (PopupMenu::headerTextColourId, accent);
    setColour (PopupMenu::highlightedBackgroundColourId, pillOn);
    setColour (PopupMenu::highlightedTextColourId, Colours::white);
    setColour (TextEditor::backgroundColourId, pill);
    setColour (TextEditor::textColourId, text);
    setColour (TextEditor::outlineColourId, Colours::transparentBlack);
    setColour (TextEditor::focusedOutlineColourId, Colours::transparentBlack);
    setColour (TextEditor::highlightColourId, accent.withAlpha (0.35f));
    setColour (CaretComponent::caretColourId, accent);
    setColour (TooltipWindow::backgroundColourId, Colour (0xff1c1c1c));
    setColour (TooltipWindow::textColourId, text);
    setColour (TooltipWindow::outlineColourId, pillBorder);
    setColour (HyperlinkButton::textColourId, accent);

    setDefaultSansSerifTypeface (fonts::get (13.0f, fonts::Weight::Medium).getTypefacePtr());
}

// ---------------------------------------------------------------------------

void SidManiaLookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos,
                                            float start, float end, Slider& s)
{
    using namespace colours;
    const auto bounds = Rectangle<int> (x, y, w, h).toFloat().reduced (2.0f);
    const float r = jmin (bounds.getWidth(), bounds.getHeight()) / 2.0f;
    const auto c = bounds.getCentre();
    const float angle = start + pos * (end - start);
    const float lw = 3.0f;
    const float arcR = r - lw * 0.5f;

    Path trackArc;
    trackArc.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, start, end, true);
    g.setColour (track);
    g.strokePath (trackArc, PathStrokeType (lw, PathStrokeType::curved, PathStrokeType::rounded));

    const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;
    const float from = bipolar ? start + (float) ((0.0 - s.getMinimum()) / (s.getMaximum() - s.getMinimum())) * (end - start) : start;
    if (std::abs (angle - from) > 0.001f)
    {
        Path valueArc;
        valueArc.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, jmin (from, angle), jmax (from, angle), true);
        g.setColour (s.isEnabled() ? accent : faint);
        g.strokePath (valueArc, PathStrokeType (lw, PathStrokeType::curved, PathStrokeType::rounded));
    }

    // body
    const float br = r - lw - 4.0f;
    auto body = Rectangle<float> (br * 2.0f, br * 2.0f).withCentre (c);
    g.setGradientFill (ColourGradient (Colour (0xff2a2a2a), c.x, body.getY(), Colour (0xff161616), c.x, body.getBottom(), false));
    g.fillEllipse (body);
    g.setColour (Colour (0xff333333));
    g.drawEllipse (body, 1.0f);

    // pointer
    Path p;
    p.addRoundedRectangle (-1.25f, -br + 3.0f, 2.5f, br * 0.45f, 1.25f);
    g.setColour (text);
    g.fillPath (p, AffineTransform::rotation (angle).translated (c));
}

void SidManiaLookAndFeel::drawButtonBackground (Graphics& g, Button& b, const Colour&, bool over, bool down)
{
    using namespace colours;
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const float rad = r.getHeight() * 0.5f;
    auto c = b.getToggleState() ? pillOn : pill;
    if (down) c = c.brighter (0.12f);
    else if (over) c = c.brighter (0.06f);
    g.setColour (c);
    g.fillRoundedRectangle (r, rad);
    g.setColour (pillBorder);
    g.drawRoundedRectangle (r, rad, 1.0f);
}

void SidManiaLookAndFeel::drawButtonText (Graphics& g, TextButton& b, bool over, bool)
{
    using namespace colours;
    const bool on = b.getToggleState();
    g.setFont (fonts::get (12.0f, on ? fonts::Weight::Bold : fonts::Weight::SemiBold, 0.08f));
    g.setColour (on || over ? text : dim);
    g.drawText (b.getButtonText(), b.getLocalBounds().reduced (6, 0), Justification::centred, false);
}

void SidManiaLookAndFeel::drawToggleButton (Graphics& g, ToggleButton& b, bool over, bool)
{
    using namespace colours;
    // pill switch, optional label to the right
    auto r = b.getLocalBounds().toFloat();
    const float h = jmin (22.0f, r.getHeight());
    const float w = h * 1.85f;
    auto sw = Rectangle<float> (r.getX() + 1.0f, r.getCentreY() - h / 2.0f, w, h);
    const bool on = b.getToggleState();

    g.setColour (on ? accent : Colour (0xff262626));
    g.fillRoundedRectangle (sw, h / 2.0f);
    if (! on)
    {
        g.setColour (pillBorder);
        g.drawRoundedRectangle (sw.reduced (0.5f), h / 2.0f, 1.0f);
    }
    const float kd = h - 6.0f;
    auto knob = Rectangle<float> (kd, kd).withCentre ({ on ? sw.getRight() - h / 2.0f : sw.getX() + h / 2.0f, sw.getCentreY() });
    g.setColour (on ? Colours::white : (over ? Colour (0xffaaaaaa) : Colour (0xff8a8a8a)));
    g.fillEllipse (knob);

    if (b.getButtonText().isNotEmpty())
    {
        g.setFont (fonts::caption());
        g.setColour (b.isEnabled() ? (on ? text : dim) : faint);
        g.drawText (fonts::upper (b.getButtonText()), r.withLeft (sw.getRight() + 8.0f), Justification::centredLeft, false);
    }
}

Font SidManiaLookAndFeel::getComboBoxFont (ComboBox&)  { return fonts::get (13.0f, fonts::Weight::SemiBold, 0.06f); }
Font SidManiaLookAndFeel::getLabelFont (Label& l)      { return fonts::get (l.getFont().getHeight(), fonts::Weight::SemiBold, 0.04f); }
Font SidManiaLookAndFeel::getPopupMenuFont()           { return fonts::get (14.0f, fonts::Weight::Medium, 0.03f); }
Font SidManiaLookAndFeel::getSliderPopupFont (Slider&) { return fonts::value(); }

void SidManiaLookAndFeel::drawComboBox (Graphics& g, int w, int h, bool, int, int, int, int, ComboBox&)
{
    using namespace colours;
    auto r = Rectangle<int> (0, 0, w, h).toFloat().reduced (0.5f);
    g.setColour (pill);
    g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
    g.setColour (pillBorder);
    g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 1.0f);

    Path arrow;
    const float ax = (float) w - 18.0f, ay = (float) h * 0.5f;
    arrow.startNewSubPath (ax - 4.0f, ay - 2.0f);
    arrow.lineTo (ax, ay + 2.0f);
    arrow.lineTo (ax + 4.0f, ay - 2.0f);
    g.setColour (dim);
    g.strokePath (arrow, PathStrokeType (1.5f, PathStrokeType::curved, PathStrokeType::rounded));
}

void SidManiaLookAndFeel::positionComboBoxText (ComboBox& box, Label& label)
{
    label.setBounds (16, 1, box.getWidth() - 40, box.getHeight() - 2);
    label.setFont (getComboBoxFont (box));
    label.setJustificationType (Justification::centred);
}

void SidManiaLookAndFeel::drawPopupMenuBackground (Graphics& g, int w, int h)
{
    g.fillAll (findColour (PopupMenu::backgroundColourId));
    g.setColour (colours::pillBorder);
    g.drawRect (0, 0, w, h, 1);
}

void SidManiaLookAndFeel::drawTooltip (Graphics& g, const String& text, int w, int h)
{
    auto r = Rectangle<int> (w, h).toFloat();
    g.setColour (findColour (TooltipWindow::backgroundColourId));
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (colours::pillBorder);
    g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
    g.setColour (colours::text);
    g.setFont (fonts::get (12.5f, fonts::Weight::Medium, 0.02f));
    g.drawFittedText (text, Rectangle<int> (w, h).reduced (10, 6), Justification::centredLeft, 4);
}

Rectangle<int> SidManiaLookAndFeel::getTooltipBounds (const String& text, Point<int> pos, Rectangle<int> parent)
{
    const auto f = fonts::get (12.5f, fonts::Weight::Medium, 0.02f);
    const int w = jmin (380, (int) GlyphArrangement::getStringWidth (f, text) + 24);
    const int lines = (int) std::ceil ((GlyphArrangement::getStringWidth (f, text) + 24) / 380.0f);
    const int h = 14 + lines * 17;
    return Rectangle<int> (pos.x > parent.getCentreX() ? pos.x - (w + 12) : pos.x + 18,
                           pos.y > parent.getCentreY() ? pos.y - (h + 12) : pos.y + 18, w, h)
               .constrainedWithin (parent);
}

Label* SidManiaLookAndFeel::createSliderTextBox (Slider& s)
{
    auto* l = LookAndFeel_V4::createSliderTextBox (s);
    l->setColour (Label::outlineColourId, Colours::transparentBlack);
    l->setColour (Label::backgroundColourId, Colours::transparentBlack);
    l->setColour (Label::outlineWhenEditingColourId, colours::accent);
    l->setColour (Label::backgroundWhenEditingColourId, colours::pill);
    l->setFont (fonts::value());
    return l;
}
