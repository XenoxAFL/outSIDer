// outSIDer – SID synthesizer
// Copyright (C) 2026  Frank "Xenox" Neumann / Particular Sound
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "LookAndFeel.h"

// Draws the product name "outSIDer" with SID in the accent colour.
void drawProductName (juce::Graphics&, juce::Rectangle<float> area, float height, juce::Justification, bool withVersion = true);

// Rounded dark panel.
struct PanelBox final : public juce::Component
{
    void paint (juce::Graphics&) override;
    bool screws = true;
};

// Small dark cross-head screw (panel corners).
void drawScrew (juce::Graphics&, juce::Point<float> centre, float radius, float angle);

// Inner shadow at the top edge of a recessed area (wells, value windows).
void drawInset (juce::Graphics&, juce::Rectangle<float> area, float corner);

// Live oscilloscope of the SID output, for the header.
struct Scope final : public juce::Component, private juce::Timer
{
    explicit Scope (std::function<int (float*, int)> readLatest);
    void paint (juce::Graphics&) override;
private:
    void timerCallback() override;
    std::function<int (float*, int)> read;
    std::vector<float> buf, shown;
    float gain = 1.0f;
};

// Small uppercase caption with wide tracking.
struct Caption final : public juce::Component
{
    explicit Caption (const juce::String& t = {}, juce::Justification j = juce::Justification::centred)
        : text (t), just (j) { setInterceptsMouseClicks (false, false); }
    void paint (juce::Graphics&) override;
    void setText (const juce::String& t) { text = t; repaint(); }
    juce::String text;
    juce::Justification just;
    juce::Colour colour = colours::dim;
    juce::Font font = {};          // used when set (fontSet), else the caption font
    bool fontSet = false;
};

// Rotary slider with its own drag handling: vertical or horizontal movement,
// Shift held = five times finer. The value is tracked as a continuous
// proportion, so even 16-step parameters move smoothly in fine mode.
class FineSlider final : public juce::Slider
{
public:
    std::function<void()> onContextMenu;      // right-click (MIDI learn menu)
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
private:
    double dragProportion = 0.0;
    juce::Point<float> lastPos;
};

// Rotary knob: caption above, value below.
struct Knob final : public juce::Component
{
    explicit Knob (const juce::String& caption);
    void attach (juce::AudioProcessorValueTreeState&, const juce::String& paramId);
    void resized() override;

    FineSlider slider;
    Caption caption;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
    juce::String paramId;

    // set by the editor: what a right-click on any knob does (MIDI learn)
    static inline std::function<void (Knob&)> contextHandler;
};

// Pill shaped segmented control (like "MONO | L/R | M/S").
class Segmented : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit Segmented (juce::StringArray items);

    void setSelected (int index);                        // radio style
    void setItemState (int index, bool on);              // multi style
    bool isItemOn (int index) const { return states[(size_t) index]; }
    int  getNumItems() const { return labels.size(); }

    std::function<void (int)> onClick;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

private:
    juce::Rectangle<float> itemBounds (int i) const;
    int itemAt (juce::Point<float>) const;

    juce::StringArray labels;
    std::vector<bool> states;
    int hover = -1;
};

// Segmented control bound to an AudioParameterChoice.
class ChoiceSegmented final : public Segmented
{
public:
    ChoiceSegmented (juce::RangedAudioParameter&, juce::StringArray displayNames = {});
private:
    std::unique_ptr<juce::ParameterAttachment> att;
};

// Segmented control where each item toggles its own bool parameter.
class BoolSegmented final : public Segmented
{
public:
    BoolSegmented (juce::StringArray names, juce::Array<juce::RangedAudioParameter*> params);
private:
    std::vector<std::unique_ptr<juce::ParameterAttachment>> atts;
};

// Compact numeric field: drag vertically, mouse wheel, double click resets.
class ValueBox final : public juce::Component, public juce::SettableTooltipClient
{
public:
    ValueBox (const juce::String& caption, int minV, int maxV, int defaultV);

    std::function<int()> getValue;
    std::function<void (int)> setValue;
    std::function<juce::String (int)> format;

    void bindParameter (juce::RangedAudioParameter&);

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    void change (int v);

    juce::String caption;
    int lo, hi, def;
    int dragStart = 0;
    std::unique_ptr<juce::ParameterAttachment> att;
    int paramValue = 0;
};

// The company logo; click shows the credits.
struct LogoButton final : public juce::Component, public juce::SettableTooltipClient
{
    LogoButton();
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    std::function<void()> onClick;
    juce::Image logo;
};

// Small round button with a floppy disk icon.
struct SaveIconButton final : public juce::Button
{
    SaveIconButton() : juce::Button ("Save") { setTooltip ("Save preset"); }
    void paintButton (juce::Graphics&, bool over, bool down) override;
};

// "Save preset" dialog shown on top of the editor.
class SavePresetOverlay final : public juce::Component
{
public:
    SavePresetOverlay();

    // nameExists: is there already a preset with this name?  save: returns false on failure
    std::function<bool (const juce::String&)> nameExists;
    std::function<bool (const juce::String& name, const juce::String& category)> save;
    std::function<void()> showFolder;

    void open (const juce::String& suggestedName, const juce::String& suggestedCategory);
    void close();

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    juce::Rectangle<int> card() const;
    void updateHint();
    void commit();

    juce::TextEditor nameEditor;
    std::unique_ptr<Segmented> categorySel;
    int category = 0;
    juce::TextButton saveButton { "Save" }, cancelButton { "Cancel" }, folderButton { "Show folder" };
    juce::String hint;
    bool hintIsWarning = false;
};

// Credits shown on top of the editor.
class CreditsOverlay final : public juce::Component
{
public:
    CreditsOverlay();
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    juce::Rectangle<int> card() const;
    juce::Image logo;
    juce::HyperlinkButton link;
};
