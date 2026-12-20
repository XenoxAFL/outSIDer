// outSIDer – SID synthesizer
// Copyright (C) 2026  Frank "Xenox" Neumann / Particular Sound
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Program change list: 32 slots that belong to the project. MIDI Program Change n
// switches all voices to the sound stored in slot n.

#pragma once

#include "Widgets.h"
#include "PluginProcessor.h"

// Round header button with a list symbol (next to the save button).
struct ListIconButton final : public juce::Button
{
    ListIconButton() : juce::Button ("Programs") { setTooltip ("Program change list: sounds for MIDI Program Change 1-32"); }
    void paintButton (juce::Graphics&, bool over, bool down) override;
};

class ProgramList final : public juce::Component, private juce::Timer
{
public:
    explicit ProgramList (OutsiderProcessor&);

    void open();
    void close();

    std::function<juce::String()> currentName;   // name of the sound in the editor, used for "Store"
    std::function<void()> onImport;              // "Import instrument..." (imports, then stores into the selected slot)
    int selectedSlot() const { return selected; }
    void refresh() { updateButtons(); rows.repaint(); }

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    struct Rows final : public juce::Component
    {
        explicit Rows (ProgramList& o) : owner (o) {}
        void paint (juce::Graphics&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseExit (const juce::MouseEvent&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        int slotAt (juce::Point<int>) const;
        juce::Rectangle<int> cell (int slot) const;
        ProgramList& owner;
        int hover = -1;
    };

    static constexpr int rowH = 30, perColumn = 16;

    juce::Rectangle<int> card() const;
    void select (int slot);
    void store();
    void load();
    void clear();
    void startRename (int slot);
    void endRename (bool keep);
    void updateButtons();
    void timerCallback() override;

    OutsiderProcessor& proc;
    juce::Viewport viewport;
    Rows rows { *this };
    juce::TextButton storeButton, loadButton { "Load" }, clearButton { "Clear" }, importButton, closeButton { "Close" };
    juce::ToggleButton pcSwitch;
    juce::TextEditor nameEditor;                 // rename a slot in place
    int renaming = -1;
    int selected = 0;
    int seenGen = -1;
};
