// outSIDer – SID synthesizer
// Copyright (C) 2026  Frank "Xenox" Neumann / Particular Sound
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Preset browser shown on top of the synth: categories on the left,
// factory/user filter and search on top, the presets in a two column list.

#pragma once

#include "Widgets.h"

struct PresetEntry
{
    int id = 0;                 // factory: 1..n, user: userIdBase + 1 + index
    juce::String name, category;
    bool user = false;
    juce::File file;            // user presets only
};

// The preset name in the header; a click opens the browser.
struct PresetNameButton final : public juce::Button
{
    PresetNameButton() : juce::Button ("Presets") { setTooltip ("Browse presets"); }
    void setPreset (const juce::String& n, const juce::String& c) { if (n != name || c != category) { name = n; category = c; repaint(); } }
    void paintButton (juce::Graphics&, bool over, bool down) override;
    juce::String name, category;
};

class PresetBrowser final : public juce::Component
{
public:
    PresetBrowser();
    ~PresetBrowser() override;

    std::function<void (int id)> onSelect;                 // load a preset
    std::function<void (const PresetEntry&)> onDelete;     // delete a user preset (already confirmed)
    std::function<void()> showFolder;
    std::function<void()> onImport;                         // "Import instrument..." (into the selected voice)

    void setEntries (std::vector<PresetEntry>, int currentId);
    void setCurrent (int currentId);
    void open();
    void close();

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    class List;
    friend class List;

    juce::Rectangle<int> card() const;
    juce::Rectangle<int> categoryArea() const;
    juce::Rectangle<int> categoryRow (int i) const;
    juce::StringArray categoryNames() const;     // "All" + categories
    int  countFor (int categoryIndex) const;
    void refilter();

    std::vector<PresetEntry> entries;
    std::vector<int> visible;                    // indices into entries
    int currentId = 0;
    int category = 0;                            // 0 = all
    int hoverCategory = -1;

    std::unique_ptr<Segmented> sourceSel;        // All / Factory / User
    int source = 0;
    juce::TextEditor search;
    juce::TextButton folderButton { "Show folder" }, importButton, closeButton { "Close" };
    juce::Viewport viewport;
    std::unique_ptr<List> list;
};
