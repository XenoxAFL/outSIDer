// outSIDer – SID synthesizer
// Copyright (C) 2026  Frank "Xenox" Neumann / Particular Sound
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Import from .sid songs: plays the song, lists the sounds found in it, and imports
// the chosen one into a voice (or the selected program change slot).

#pragma once

#include "Widgets.h"
#include "PluginProcessor.h"
#include "SidImport.h"

#include <set>

class SidBrowser final : public juce::Component, private juce::Timer
{
public:
    explicit SidBrowser (OutsiderProcessor&);
    ~SidBrowser() override;

    // returns an error text, or empty when the song was opened
    juce::String open (const juce::File& sidFile, int targetVoice, bool storeInSlot, int slot);
    void close();

    std::function<void (int voice, const juce::String& info)> onImported;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    struct Rows final : public juce::Component
    {
        explicit Rows (SidBrowser& o) : owner (o) {}
        void paint (juce::Graphics&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseExit (const juce::MouseEvent&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        SidBrowser& owner;
        int hover = -1;
    };

    struct Progress final : public juce::Component
    {
        explicit Progress (SidBrowser& o) : owner (o) {}
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent& e) override { mouseDown (e); }
        SidBrowser& owner;
    };

    static constexpr int rowH = 30;

    juce::Rectangle<int> card() const;
    juce::String analyse();
    void select (int index, bool jump, const juce::ModifierKeys& mods = {});
    void importSelected();
    void importToSlots();
    void exportMidi();
    void togglePlay();
    void updateButtons();
    void timerCallback() override;
    static juce::String timeText (double seconds);

    OutsiderProcessor& proc;
    bk::SidTune tune;
    std::shared_ptr<bk::SidLog> log;
    std::vector<bk::DetectedInstrument> sounds;
    juce::String fileName, errorText, statusText;
    juce::File sidFile;
    std::unique_ptr<juce::FileChooser> chooser;
    int subtune = 1, selected = -1, voice = 0, slot = 0;
    std::set<int> marked;
    std::vector<int> soundSlot;                 // slot each sound was imported to (-1: none), for the MIDI export                       // Cmd/Ctrl- or Shift-click: several sounds for the slots
    bool toSlot = false;

    juce::Viewport viewport;
    Rows rows { *this };
    Progress progress { *this };
    juce::TextButton prevSong { "<" }, nextSong { ">" }, playButton { "Play" };
    juce::TextButton mute[3], target[3];
    juce::TextButton importButton { "Import" }, midiButton, closeButton { "Close" };
};
