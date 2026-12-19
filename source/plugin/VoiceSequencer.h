// outSIDer – SID synthesizer
// Copyright (C) 2026  Frank "Xenox" Neumann / Particular Sound
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Tracker style waveform sequence of one SID voice. Three of these sit next
// to each other. Values only, edited by dragging, mouse wheel and clicks.

#pragma once

#include "PluginProcessor.h"
#include "Widgets.h"

class VoiceSequencer final : public juce::Component
{
public:
    VoiceSequencer (OutsiderProcessor&, int voiceIndex);

    void setSelected (bool);
    void setLinked (bool);                    // voice 2/3 follow voice 1
    void setPlayhead (int step, bool active);
    void refresh();                           // after external sequence changes

    std::function<void (int)> onSelect;
    std::function<void (const juce::String&)> onHint;
    std::function<void (int voice)> onImport;          // "Import instrument..." chosen in the menu

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

private:
    enum Col { ColNum, ColLoop, ColWave, ColNote, ColGate, ColRing, ColSync, ColAbs, ColNone, ColValue };
    enum View { ViewWave = 0, ViewPulse = 1, ViewFilter = 2 };

    bk::Sequence& seq() const { return proc.sequences[(size_t) voice]; }
    juce::Rectangle<int> gridArea() const;
    juce::Rectangle<int> colBounds (Col) const;
    int  visibleRows() const;
    int  rowAt (int y) const;                 // absolute step, -1 if none
    Col  colAt (int x) const;
    void ensureLength (int row);
    void changed();
    void showMenu();
    void showWaveMenu (int row);
    void beginHexEdit (int row);
    void beginValueEdit (int row);
    void commitValueEdit();
    int  tableValue (int row) const;              // pulse/filter table entry, -1 = none
    void setTableValue (int row, int v);
    int  tableDefault() const;                    // value to start from when the step is empty
    int  tableMax() const { return view == ViewPulse ? 4095 : 2047; }
    juce::String tableText (int v) const;
    void commitHexEdit();
    bool hex() const { return proc.hexView; }
    void applyTemplate (int id);

    OutsiderProcessor& proc;
    const int voice;

    juce::ToggleButton onSwitch;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> onAtt;
    ValueBox lengthBox { "Length", 1, bk::kMaxSteps, 1 };
    juce::ToggleButton loopSwitch { "Loop" };
    ValueBox speedBox { "Speed", 1, 16, 1 };
    juce::TextButton menuButton;

    bool selected = false, linked = false;
    juce::TextEditor hexEditor, valueEditor;
    int hexRow = -1, valueRow = -1;
    Segmented viewTabs { { "WAVE", "PULSE", "FILTER" } };
    int view = ViewWave;
    int playStep = -1;
    bool playActive = false;
    int firstRow = 0;
    int hoverRow = -1;
    juce::Point<int> mousePos;

    // scrolling
    static constexpr int scrollBarW = 12;
    juce::Rectangle<int> scrollTrack() const;
    juce::Rectangle<int> scrollThumb() const;
    void scrollTo (int row);
    bool draggingScroll = false, hoverScroll = false;
    int  scrollGrabOffset = 0;
    float wheelAccum = 0.0f, editWheelAccum = 0.0f;      // for the instant hex/name bubble over the WAVE column
    void paintWaveBubble (juce::Graphics&);
    Col hoverCol = ColNone;

    // drag state
    Col  dragCol = ColNone;
    int  dragRow = -1, dragStartValue = 0, lastPaintRow = -1;
    bool dragMoved = false, paintValue = false;

    static constexpr int headerH = 72, colHeadH = 20, rowH = 17;

    static bk::SeqData clipboard;
    bk::SeqData lastSnap;                 // sequence as it was after the last edit (for undo)
    bool haveSnap = false;
    static bool clipboardValid;
};
