// outSIDer – SID synthesizer
// Copyright (C) 2026  Frank "Xenox" Neumann / Particular Sound
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Visual style: near black panels, orange accent, Montserrat with wide tracking
// (Particular Sound design language).

#pragma once

#include <juce_audio_utils/juce_audio_utils.h>

namespace colours
{
    using juce::Colour;
    inline const Colour bg          { 0xff0a0a0a };
    inline const Colour panel       { 0xff131313 };
    inline const Colour panelBorder { 0xff222222 };
    inline const Colour well        { 0xff0f0f0f };   // recessed areas (tracker)
    inline const Colour wellAlt     { 0xff151515 };
    inline const Colour pill        { 0xff1a1a1a };
    inline const Colour pillBorder  { 0xff2c2c2c };
    inline const Colour pillOn      { 0xff363636 };
    inline const Colour track       { 0xff272727 };
    inline const Colour text        { 0xffededed };
    inline const Colour dim         { 0xff8e8e8e };
    inline const Colour faint       { 0xff4a4a4a };
    inline const Colour accent      { 0xffe8954a };
    inline const Colour accentHi    { 0xfff2b47a };
}

namespace fonts
{
    enum class Weight { Medium, SemiBold, Bold };

    // Montserrat, embedded. tracking = extra letter spacing (fraction of height).
    juce::Font get (float height, Weight w = Weight::SemiBold, float tracking = 0.0f);

    inline juce::Font caption()  { return get (10.5f, Weight::SemiBold, 0.14f); }   // "FFT SIZE" style
    inline juce::Font value()    { return get (12.5f, Weight::SemiBold, 0.04f); }
    // upper case including German umlauts
    inline juce::String upper (const juce::String& s)
    {
        return s.toUpperCase().replace (juce::CharPointer_UTF8 ("\xc3\xa4"), juce::CharPointer_UTF8 ("\xc3\x84"))
                              .replace (juce::CharPointer_UTF8 ("\xc3\xb6"), juce::CharPointer_UTF8 ("\xc3\x96"))
                              .replace (juce::CharPointer_UTF8 ("\xc3\xbc"), juce::CharPointer_UTF8 ("\xc3\x9c"));
    }

    inline juce::Font title()    { return get (23.0f, Weight::Bold, 0.16f); }
}

class SidManiaLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    SidManiaLookAndFeel();

    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float start, float end, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool over, bool down) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool over, bool down) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    juce::Font getLabelFont (juce::Label&) override;
    juce::Font getPopupMenuFont() override;
    juce::Font getSliderPopupFont (juce::Slider&) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    void drawPopupMenuBackground (juce::Graphics&, int w, int h) override;
    void drawTooltip (juce::Graphics&, const juce::String&, int w, int h) override;
    juce::Rectangle<int> getTooltipBounds (const juce::String&, juce::Point<int>, juce::Rectangle<int>) override;
    juce::Label* createSliderTextBox (juce::Slider&) override;
};
