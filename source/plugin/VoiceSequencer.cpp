// outSIDer – SID synthesizer
// Copyright (C) 2026  Frank "Xenox" Neumann / Particular Sound
// SPDX-License-Identifier: GPL-3.0-or-later

#include "VoiceSequencer.h"

using namespace juce;

bk::SeqData VoiceSequencer::clipboard;
bool VoiceSequencer::clipboardValid = false;

namespace
{
    String U (const char* s) { return String (CharPointer_UTF8 (s)); }

    String noteName (int n)
    {
        static const char* names[] = { "C-", "C#", "D-", "D#", "E-", "F-", "F#", "G-", "G#", "A-", "A#", "B-" };
        n = jlimit (0, 127, n);
        return String (names[n % 12]) + String (n / 12 - 1);
    }

    const char* srcName (int voice) { static const char* s[] = { "3", "1", "2" }; return s[jlimit (0, 2, voice)]; }
}

VoiceSequencer::VoiceSequencer (OutsiderProcessor& p, int v) : proc (p), voice (v)
{
    onAtt = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, ids::v (v, "on"), onSwitch);
    onSwitch.setTooltip ("Voice " + String (v + 1) + " on/off");
    addAndMakeVisible (onSwitch);

    lengthBox.getValue = [this] { return seq().length.load(); };
    lengthBox.setValue = [this] (int n)
    {
        seq().length = n;
        if (seq().loop.load() >= n) seq().loop = n - 1;
        changed();
    };
    lengthBox.setTooltip (U ("Number of steps – drag or use the mouse wheel"));
    addAndMakeVisible (lengthBox);

    loopSwitch.setTooltip (U ("Off: the last step holds (drums). On: repeat from the loop point"));
    loopSwitch.onClick = [this]
    {
        seq().loop = loopSwitch.getToggleState() ? 0 : -1;
        changed();
    };
    addAndMakeVisible (loopSwitch);

    speedBox.bindParameter (*proc.apvts.getParameter (ids::v (v, "seqSpeed")));
    speedBox.setTooltip (U ("Ticks per step (1 tick = 1/50 s on PAL)"));
    addAndMakeVisible (speedBox);

    menuButton.setButtonText (U ("···"));
    menuButton.setTooltip (U ("Templates, copy, paste, clear"));
    menuButton.onClick = [this] { showMenu(); };
    addAndMakeVisible (menuButton);

    hexEditor.setFont (fonts::get (12.5f, fonts::Weight::Bold, 0.08f));
    hexEditor.setJustification (Justification::centred);
    hexEditor.setInputRestrictions (2, "0123456789abcdefABCDEF");
    hexEditor.setColour (TextEditor::backgroundColourId, colours::pillOn);
    hexEditor.setColour (TextEditor::outlineColourId, colours::accent);
    hexEditor.setColour (TextEditor::focusedOutlineColourId, colours::accent);
    hexEditor.setColour (TextEditor::textColourId, colours::text);
    hexEditor.setIndents (0, 0);
    hexEditor.setBorder ({});
    hexEditor.onReturnKey = [this] { commitHexEdit(); };
    hexEditor.onFocusLost = [this] { commitHexEdit(); };
    hexEditor.onEscapeKey = [this] { hexRow = -1; hexEditor.setVisible (false); };
    addChildComponent (hexEditor);

    valueEditor.setFont (fonts::get (12.5f, fonts::Weight::Bold, 0.06f));
    valueEditor.setJustification (Justification::centred);
    valueEditor.setInputRestrictions (8, "0123456789abcdefABCDEF.,%-");
    valueEditor.setColour (TextEditor::backgroundColourId, colours::pillOn);
    valueEditor.setColour (TextEditor::outlineColourId, colours::accent);
    valueEditor.setColour (TextEditor::focusedOutlineColourId, colours::accent);
    valueEditor.setColour (TextEditor::textColourId, colours::text);
    valueEditor.setIndents (0, 0);
    valueEditor.setBorder ({});
    valueEditor.onReturnKey = [this] { commitValueEdit(); };
    valueEditor.onFocusLost = [this] { commitValueEdit(); };
    valueEditor.onEscapeKey = [this] { valueRow = -1; valueEditor.setVisible (false); };
    addChildComponent (valueEditor);

    viewTabs.setSelected (ViewWave);
    viewTabs.setTooltip (U ("WAVE: waveform and notes · PULSE: pulse width per step · FILTER: cutoff per step (\"--\" = no change)"));
    viewTabs.onClick = [this] (int i)
    {
        view = i;
        viewTabs.setSelected (i);
        hexEditor.setVisible (false);  hexRow = -1;
        valueEditor.setVisible (false); valueRow = -1;
        repaint();
    };
    addAndMakeVisible (viewTabs);

    refresh();
}

void VoiceSequencer::setSelected (bool s)       { if (s != selected) { selected = s; repaint(); } }

void VoiceSequencer::setLinked (bool l)
{
    if (l == linked) return;
    linked = l;
    for (Component* c : { (Component*) &lengthBox, (Component*) &loopSwitch, (Component*) &speedBox, (Component*) &menuButton })
        c->setEnabled (! linked);
    repaint();
}

void VoiceSequencer::setPlayhead (int step, bool active)
{
    if (step == playStep && active == playActive) return;
    playStep = step;
    playActive = active;
    repaint();
}

namespace
{
    bool sameSequence (const bk::SeqData& a, const bk::SeqData& b)
    {
        if (a.loop != b.loop || a.steps.size() != b.steps.size() || a.pw != b.pw || a.cutoff != b.cutoff) return false;
        for (size_t i = 0; i < a.steps.size(); ++i)
            if (a.steps[i].pack() != b.steps[i].pack()) return false;
        return true;
    }

    // one sequencer edit (a click, a drag, a menu action) as an undoable step
    struct SequenceEdit final : UndoableAction
    {
        SequenceEdit (OutsiderProcessor& p, int v, bk::SeqData b, bk::SeqData a)
            : proc (p), voice (v), before (std::move (b)), after (std::move (a)) {}
        bool perform() override { apply (after); return true; }
        bool undo() override    { apply (before); return true; }
        int getSizeInUnits() override { return 1 + (int) after.steps.size(); }
        void apply (const bk::SeqData& d)
        {
            bk::writeSequence (proc.sequences[(size_t) voice], d);
            ++proc.sequenceGeneration;
        }
        OutsiderProcessor& proc;
        int voice;
        bk::SeqData before, after;
    };
}

void VoiceSequencer::refresh()
{
    lastSnap = bk::readSequence (seq());
    haveSnap = true;
    loopSwitch.setToggleState (seq().loop.load() >= 0, dontSendNotification);
    lengthBox.repaint();
    repaint();
}

void VoiceSequencer::changed()
{
    auto now = bk::readSequence (seq());
    if (haveSnap && ! sameSequence (lastSnap, now))
        proc.undoManager.perform (new SequenceEdit (proc, voice, lastSnap, now));
    refresh();
}

// ---------------------------------------------------------------------------
// Geometry
// ---------------------------------------------------------------------------

void VoiceSequencer::resized()
{
    auto r = getLocalBounds();
    auto top = r.removeFromTop (28);
    onSwitch.setBounds (top.removeFromRight (44).withSizeKeepingCentre (44, 24));
    top.removeFromRight (10);
    viewTabs.setBounds (top.withTrimmedLeft (100).withSizeKeepingCentre (jmin (210, top.getWidth() - 100), 24));

    auto row2 = getLocalBounds().withTop (36).withHeight (28);
    const int gap = 6;
    menuButton.setBounds (row2.removeFromRight (40));
    row2.removeFromRight (gap);
    const int w = (row2.getWidth() - 2 * gap) / 3;
    lengthBox.setBounds (row2.removeFromLeft (w));
    row2.removeFromLeft (gap);
    loopSwitch.setBounds (row2.removeFromLeft (w).reduced (8, 2));
    row2.removeFromLeft (gap);
    speedBox.setBounds (row2);
}

Rectangle<int> VoiceSequencer::gridArea() const
{
    return getLocalBounds().withTrimmedTop (headerH);
}

Rectangle<int> VoiceSequencer::colBounds (Col c) const
{
    const auto g = gridArea();
    const int W = g.getWidth() - scrollBarW;   // the scrollbar sits on the right
    const int num = 34, loop = 20, wave = 76, note = 76;
    const int flagsW = W - (num + loop + wave + note + 12);
    const int fw = flagsW / 4;
    int x[] = { 0, num, num + loop + 4, num + loop + wave + 8, num + loop + wave + note + 12, 0, 0, 0, W };
    x[5] = x[4] + fw; x[6] = x[5] + fw; x[7] = x[6] + fw;
    if (c == ColValue)
        return { g.getX() + x[3], g.getY(), W - x[3], g.getHeight() };
    const int i = (int) c;
    const int w = (c == ColWave ? wave : c == ColNote ? note : c == ColLoop ? loop : c == ColNum ? num : (c == ColAbs ? W - x[7] : fw));
    return { g.getX() + x[i], g.getY(), w, g.getHeight() };
}

int VoiceSequencer::visibleRows() const
{
    return jmax (1, (gridArea().getHeight() - colHeadH) / rowH);
}

int VoiceSequencer::rowAt (int y) const
{
    const int top = gridArea().getY() + colHeadH;
    if (y < top) return -1;
    const int r = (y - top) / rowH;
    if (r >= visibleRows()) return -1;
    const int row = firstRow + r;
    return row < bk::kMaxSteps ? row : -1;
}

VoiceSequencer::Col VoiceSequencer::colAt (int x) const
{
    if (view != ViewWave)
    {
        // pulse / filter table: # and L as usual, the rest is the value column
        for (Col c : { ColNum, ColLoop })
        {
            const auto b = colBounds (c);
            if (x >= b.getX() && x < b.getRight()) return c;
        }
        const auto v = colBounds (ColValue);
        return (x >= v.getX() && x < v.getRight()) ? ColValue : ColNone;
    }
    for (int c = ColNum; c <= ColAbs; ++c)
    {
        const auto b = colBounds ((Col) c);
        if (x >= b.getX() && x < b.getRight()) return (Col) c;
    }
    return ColNone;
}

// ---------------------------------------------------------------------------
// Painting
// ---------------------------------------------------------------------------

void VoiceSequencer::paint (Graphics& g)
{
    using namespace colours;

    // ---- title
    g.setFont (fonts::get (13.0f, fonts::Weight::Bold, 0.16f));
    g.setColour (selected ? accent : text);
    g.drawText ("VOICE " + String (voice + 1), 2, 0, 200, 28, Justification::centredLeft, false);
    if (selected)
    {
        g.setColour (accent);
        g.fillRoundedRectangle (2.0f, 25.0f, 28.0f, 2.0f, 1.0f);
    }

    const auto ga = gridArea();
    g.setColour (well);
    g.fillRoundedRectangle (ga.toFloat(), 8.0f);
    drawInset (g, ga.toFloat(), 8.0f);

    if (linked)
    {
        g.setFont (fonts::caption());
        g.setColour (dim);
        g.drawText (U ("USES SEQUENCE AND SOUND OF VOICE 1"), ga, Justification::centred, false);
        return;
    }

    // ---- column captions
    const char* heads[] = { "#", "L", "WAVE", "NOTE", "G", "R", "S", "A" };
    g.setFont (fonts::get (10.0f, fonts::Weight::SemiBold, 0.12f));
    g.setColour (faint.brighter (0.3f));
    for (int c = ColNum; c <= ColAbs; ++c)
    {
        if (view != ViewWave && c > ColLoop) break;
        auto b = colBounds ((Col) c).withHeight (colHeadH).withY (ga.getY() + 2);
        String h = heads[c];
        if (c == ColRing) h = String ("R") + srcName (voice);
        if (c == ColSync) h = String ("S") + srcName (voice);
        if (c == ColWave && hex()) h = "CTRL";
        g.drawText (h, b, Justification::centred, false);
    }
    if (view != ViewWave)
        g.drawText (view == ViewPulse ? "PULSE WIDTH" : "CUTOFF",
                    colBounds (ColValue).withHeight (colHeadH).withY (ga.getY() + 2), Justification::centred, false);

    const int len  = jlimit (1, bk::kMaxSteps, seq().length.load());
    const int loop = seq().loop.load();
    const int rows = visibleRows();
    const int top  = ga.getY() + colHeadH;
    const auto& choices = bk::waveChoices();

    Graphics::ScopedSaveState save (g);
    g.reduceClipRegion (ga.withTrimmedTop (colHeadH));

    for (int r = 0; r < rows; ++r)
    {
        const int row = firstRow + r;
        if (row >= bk::kMaxSteps) break;
        const auto st = seq().get (row);
        const bool inSeq = row < len;
        auto rr = Rectangle<int> (ga.getX(), top + r * rowH, ga.getWidth(), rowH);

        // background
        if ((row / 4) % 2 == 1) { g.setColour (wellAlt); g.fillRect (rr); }
        if (row == hoverRow) { g.setColour (Colours::white.withAlpha (0.035f)); g.fillRect (rr); }
        if (playActive && row == playStep)
        {
            g.setColour (accent.withAlpha (0.20f));
            g.fillRect (rr);
            g.setColour (accent);
            g.fillRect (rr.getX(), rr.getY(), 3, rr.getHeight());
        }

        const Colour tc = inSeq ? text : faint;

        // #
        g.setFont (fonts::get (11.0f, fonts::Weight::Medium, 0.04f));
        g.setColour (inSeq ? dim : faint);
        g.drawText (String (row + 1).paddedLeft ('0', 2), colBounds (ColNum).withY (rr.getY()).withHeight (rowH), Justification::centred, false);

        // loop column: a line from the loop start down to the last step
        if (inSeq && loop >= 0 && row >= loop)
        {
            auto lb = colBounds (ColLoop).withY (rr.getY()).withHeight (rowH).toFloat();
            const float lx = lb.getCentreX();
            const float y0 = row == loop ? lb.getCentreY() : lb.getY();
            const float y1 = row == len - 1 ? lb.getCentreY() : lb.getBottom();
            g.setColour (accent.withAlpha (0.7f));
            g.fillRect (lx - 1.0f, y0, 2.0f, jmax (0.0f, y1 - y0));
            if (row == loop)
            {
                Path arrow;
                arrow.addTriangle (lx - 4.0f, y0 - 4.0f, lx - 4.0f, y0 + 4.0f, lx + 3.0f, y0);
                g.setColour (accent);
                g.fillPath (arrow);
            }
        }

        if (view != ViewWave)
        {
            // pulse / filter table: value as a bar plus text, "--" = no change
            const int v = tableValue (row);
            const auto vb = colBounds (ColValue).withY (rr.getY()).withHeight (rowH).reduced (8, 4);
            if (v >= 0)
            {
                auto bar = vb.toFloat();
                g.setColour (Colours::white.withAlpha (inSeq ? 0.05f : 0.02f));
                g.fillRoundedRectangle (bar, 2.0f);
                g.setColour ((row == hoverRow && hoverCol == ColValue ? accentHi : accent).withAlpha (inSeq ? 0.45f : 0.18f));
                g.fillRoundedRectangle (bar.withWidth (jmax (2.0f, bar.getWidth() * (float) v / (float) tableMax())), 2.0f);
            }
            g.setFont (fonts::get (11.5f, fonts::Weight::SemiBold, 0.06f));
            g.setColour (v < 0 ? faint : tc);
            g.drawText (v < 0 ? String ("--") : tableText (v), vb, Justification::centred, false);
        }
        else
        {
        // wave
        {
            const int ci = bk::waveChoiceIndex (st.wave);
            const auto cb = colBounds (ColWave).withY (rr.getY()).withHeight (rowH);
            if (hex())
            {
                g.setFont (fonts::get (12.0f, fonts::Weight::Bold, 0.10f));
                g.setColour (ci == 0 ? (inSeq ? dim : faint) : (inSeq ? accentHi : faint));
                g.drawText (String::toHexString ((int) st.controlByte()).paddedLeft ('0', 2).toUpperCase(), cb, Justification::centred, false);
            }
            else
            {
                g.setFont (fonts::get (11.5f, fonts::Weight::SemiBold, 0.08f));
                g.setColour (ci == 0 ? faint : tc);
                g.drawText (ci == 0 ? String ("---") : String (choices[(size_t) ci].shortName), cb, Justification::centred, false);
            }
        }

        // note
        {
            String t;
            Colour c = tc;
            if (st.absNote) { t = noteName (st.note); if (inSeq) c = accent; }
            else if (st.note == 0) { t = "0"; if (inSeq) c = dim; }
            else t = (st.note > 0 ? "+" : "") + String (st.note);
            g.setFont (fonts::get (11.5f, fonts::Weight::SemiBold, 0.06f));
            g.setColour (c);
            g.drawText (t, colBounds (ColNote).withY (rr.getY()).withHeight (rowH), Justification::centred, false);
        }

        // flags
        const bool flagOn[] = { st.gate, st.ring, st.sync, st.absNote };
        for (int f = 0; f < 4; ++f)
        {
            auto cb = colBounds ((Col) (ColGate + f)).withY (rr.getY()).withHeight (rowH).toFloat();
            auto dot = Rectangle<float> (9.0f, 9.0f).withCentre (cb.getCentre());
            Colour c = flagOn[f] ? (f == 0 ? Colour (0xffb5b5b5) : accent) : track;
            g.setColour (inSeq ? c : c.withMultipliedAlpha (0.35f));
            g.fillRoundedRectangle (dot, 2.0f);
        }
        }

        // end of sequence
        if (row == len - 1)
        {
            g.setColour (accent.withAlpha (0.55f));
            g.fillRect (rr.getX() + 4, rr.getBottom() - 1, rr.getWidth() - 8, 1);
        }
    }

    // scrollbar: a slim track with a thumb you can grab
    if (rows < bk::kMaxSteps)
    {
        auto track = scrollTrack().toFloat();
        g.setColour (Colours::white.withAlpha (0.04f));
        g.fillRoundedRectangle (track.reduced (3.0f, 0.0f), 3.0f);
        auto thumb = scrollThumb().toFloat().reduced (hoverScroll || draggingScroll ? 2.0f : 3.0f, 0.0f);
        g.setColour (draggingScroll ? accent.withAlpha (0.8f) : Colours::white.withAlpha (hoverScroll ? 0.35f : 0.18f));
        g.fillRoundedRectangle (thumb, thumb.getWidth() / 2);
    }
}

Rectangle<int> VoiceSequencer::scrollTrack() const
{
    const auto ga = gridArea();
    return { ga.getRight() - scrollBarW, ga.getY() + colHeadH + 2, scrollBarW, ga.getHeight() - colHeadH - 6 };
}

Rectangle<int> VoiceSequencer::scrollThumb() const
{
    const auto t = scrollTrack();
    const int rows = visibleRows();
    const int h = jmax (20, t.getHeight() * rows / bk::kMaxSteps);
    const int range = jmax (1, bk::kMaxSteps - rows);
    const int y = t.getY() + (t.getHeight() - h) * firstRow / range;
    return { t.getX(), y, t.getWidth(), h };
}

void VoiceSequencer::scrollTo (int row)
{
    const int r = jlimit (0, jmax (0, bk::kMaxSteps - visibleRows()), row);
    if (r != firstRow) { firstRow = r; repaint(); }
}

// ---------------------------------------------------------------------------
// Editing
// ---------------------------------------------------------------------------

void VoiceSequencer::ensureLength (int row)
{
    if (row >= seq().length.load()) seq().length = row + 1;
}

void VoiceSequencer::mouseDown (const MouseEvent& e)
{
    if (onSelect) onSelect (voice);
    if (linked) return;

    dragCol = ColNone;
    dragMoved = false;

    // scrollbar: grab the thumb, or click the track to jump there
    if (visibleRows() < bk::kMaxSteps && scrollTrack().expanded (0, 2).contains (e.getPosition()))
    {
        const auto thumb = scrollThumb();
        draggingScroll = true;
        scrollGrabOffset = thumb.contains (e.getPosition()) ? e.y - thumb.getY() : thumb.getHeight() / 2;
        mouseDrag (e);
        return;
    }

    const int row = rowAt (e.y);
    if (row < 0) return;
    const Col col = colAt (e.x);
    dragCol = col;
    dragRow = row;
    lastPaintRow = row;
    auto st = seq().get (row);

    switch (col)
    {
        case ColNum:
            seq().length = row + 1;
            if (seq().loop.load() > row) seq().loop = row;
            changed();
            break;
        case ColLoop:
            if (seq().loop.load() == row) seq().loop = -1;
            else { seq().loop = row; ensureLength (row); }
            changed();
            break;
        case ColWave:
            if (e.mods.isPopupMenu()) { showWaveMenu (row); dragCol = ColNone; return; }
            dragStartValue = bk::waveChoiceIndex (st.wave);
            break;
        case ColNote:
            dragStartValue = st.note;
            break;
        case ColGate: case ColRing: case ColSync: case ColAbs:
        {
            const bool cur = col == ColGate ? st.gate : col == ColRing ? st.ring : col == ColSync ? st.sync : st.absNote;
            paintValue = ! cur;
            mouseDrag (e);
            break;
        }
        case ColValue:
            if (e.mods.isPopupMenu() || e.mods.isAltDown()) { setTableValue (row, -1); ensureLength (row); changed(); dragCol = ColNone; return; }
            mouseDrag (e);
            break;
        case ColNone: break;
    }
}

void VoiceSequencer::mouseDrag (const MouseEvent& e)
{
    if (draggingScroll)
    {
        const auto t = scrollTrack();
        const int h = scrollThumb().getHeight();
        const int range = jmax (1, bk::kMaxSteps - visibleRows());
        const float p = (float) (e.y - scrollGrabOffset - t.getY()) / (float) jmax (1, t.getHeight() - h);
        scrollTo (roundToInt (jlimit (0.0f, 1.0f, p) * range));
        repaint();
        return;
    }
    if (linked || dragCol == ColNone) return;
    const int dy = e.getDistanceFromDragStartY();
    if (std::abs (dy) > 3) dragMoved = true;

    switch (dragCol)
    {
        case ColNum:
        {
            const int row = rowAt (jlimit (gridArea().getY() + colHeadH, getHeight() - 1, e.y));
            if (row >= 0) { seq().length = row + 1; if (seq().loop.load() > row) seq().loop = row; changed(); }
            break;
        }
        case ColWave:
        {
            if (! dragMoved) return;
            const int n = (int) bk::waveChoices().size();
            const int ci = jlimit (0, n - 1, dragStartValue - dy / 10);
            auto st = seq().get (dragRow);
            st.wave = bk::waveChoices()[(size_t) ci].bits;
            seq().set (dragRow, st);
            ensureLength (dragRow);
            changed();
            break;
        }
        case ColNote:
        {
            if (! dragMoved) return;
            auto st = seq().get (dragRow);
            const int v = dragStartValue - dy / 6;
            st.note = (int8_t) (st.absNote ? jlimit (0, 127, v) : jlimit (-48, 48, v));
            seq().set (dragRow, st);
            ensureLength (dragRow);
            changed();
            break;
        }
        case ColGate: case ColRing: case ColSync: case ColAbs:
        {
            const int row = rowAt (jlimit (gridArea().getY() + colHeadH, getHeight() - 1, e.y));
            if (row < 0) return;
            for (int k = jmin (row, lastPaintRow); k <= jmax (row, lastPaintRow); ++k)
            {
                auto st = seq().get (k);
                switch (dragCol)
                {
                    case ColGate: st.gate = paintValue; break;
                    case ColRing:
                        st.ring = paintValue;
                        if (paintValue && (st.wave & bk::WaveTri) == 0) st.wave = bk::WaveTri;   // ring needs triangle
                        break;
                    case ColSync: st.sync = paintValue; break;
                    case ColAbs:
                        if (st.absNote != paintValue)
                            st.note = (int8_t) (paintValue ? jlimit (0, 127, 60 + st.note) : jlimit (-48, 48, st.note - 60));
                        st.absNote = paintValue;
                        break;
                    case ColNum: case ColLoop: case ColWave: case ColNote: case ColNone: case ColValue: break;
                }
                seq().set (k, st);
            }
            lastPaintRow = row;
            changed();
            break;
        }
        case ColValue:
        {
            // draw the table: the x position sets the value, dragging across rows paints them
            const int row = rowAt (jlimit (gridArea().getY() + colHeadH, getHeight() - 1, e.y));
            if (row < 0) return;
            const auto vb = colBounds (ColValue).reduced (8, 0);
            const float p = jlimit (0.0f, 1.0f, (float) (e.x - vb.getX()) / (float) jmax (1, vb.getWidth()));
            const int v = roundToInt (p * (float) tableMax());
            for (int k = jmin (row, lastPaintRow); k <= jmax (row, lastPaintRow); ++k)
                setTableValue (k, v);
            ensureLength (jmax (row, lastPaintRow));
            lastPaintRow = row;
            changed();
            break;
        }
        case ColLoop: case ColNone: break;
    }
}

void VoiceSequencer::mouseUp (const MouseEvent& e)
{
    if (draggingScroll) { draggingScroll = false; repaint(); return; }
    if (! linked && dragCol == ColWave && ! dragMoved && ! e.mods.isPopupMenu())
    {
        if (hex()) beginHexEdit (dragRow);
        else       showWaveMenu (dragRow);
    }
    dragCol = ColNone;
}

void VoiceSequencer::mouseDoubleClick (const MouseEvent& e)
{
    if (linked) return;
    const int row = rowAt (e.y);
    if (row >= 0 && colAt (e.x) == ColValue) { beginValueEdit (row); return; }
    if (row < 0 || colAt (e.x) != ColNote) return;
    auto st = seq().get (row);
    st.note = (int8_t) (st.absNote ? 60 : 0);
    seq().set (row, st);
    changed();
}

void VoiceSequencer::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w)
{
    if (linked) return;
    // A mouse wheel sends one event per notch; a touchpad sends many tiny ones.
    // Small deltas are collected until they add up to one row / one value step.
    const float d = w.deltaY + w.deltaX;
    const int row = rowAt (e.y);
    const Col col = colAt (e.x);
    const bool editing = row >= 0 && (col == ColWave || col == ColNote || col == ColValue) && ! scrollTrack().contains (e.getPosition());

    auto steps = [&w, d] (float& accum, float perStep)
    {
        if (! w.isSmooth) { accum = 0.0f; return d > 0 ? 1 : (d < 0 ? -1 : 0); }
        accum += d;
        const int n = (int) (accum / perStep);
        accum -= (float) n * perStep;
        return n;
    };

    if (editing)
    {
        const int dir = steps (editWheelAccum, 0.12f);
        if (dir == 0) return;
        if (col == ColValue)
        {
            const int cur = tableValue (row);
            const int stepSize = view == ViewPulse ? 41 : 16;   // about 1 % per step
            setTableValue (row, jlimit (0, tableMax(), (cur < 0 ? tableDefault() : cur) + dir * stepSize));
            ensureLength (row);
            changed();
            return;
        }
        auto st = seq().get (row);
        if (col == ColWave)
        {
            const int n = (int) bk::waveChoices().size();
            st.wave = bk::waveChoices()[(size_t) ((bk::waveChoiceIndex (st.wave) - dir + n) % n)].bits;
        }
        else
            st.note = (int8_t) (st.absNote ? jlimit (0, 127, st.note + dir) : jlimit (-48, 48, st.note + dir));
        seq().set (row, st);
        ensureLength (row);
        changed();
        return;
    }

    const int n = steps (wheelAccum, 0.05f);
    if (n != 0) scrollTo (firstRow - n);
}

void VoiceSequencer::paintOverChildren (Graphics& g)
{
    paintWaveBubble (g);
}

void VoiceSequencer::paintWaveBubble (Graphics& g)
{
    using namespace colours;
    if (linked || hoverCol != ColWave || hoverRow < 0 || dragCol != ColNone || hexRow >= 0) return;

    const auto st = seq().get (hoverRow);
    const auto& choices = bk::waveChoices();
    const int ci = bk::waveChoiceIndex (st.wave);
    auto hx = [] (int v) { return "$" + String::toHexString (v).paddedLeft ('0', 2).toUpperCase(); };

    const String name = ci == 0 ? String ("OFF") : String (choices[(size_t) ci].shortName);
    String stepFlags;
    if (st.ring) stepFlags << " + ring";
    if (st.sync) stepFlags << " + sync";
    if (st.gate) stepFlags << " + gate";

    String big, small;
    if (hex())
    {
        big   = hx (st.controlByte()) + " = " + name;
        small = stepFlags.isNotEmpty() ? stepFlags.substring (3) : String ("gate off");
    }
    else
    {
        big   = name + " = " + hx ((st.wave & 0x0f) << 4);
        small = "this step: " + hx (st.controlByte()) + (stepFlags.isNotEmpty() ? " (" + stepFlags.substring (3) + ")" : String (" (gate off)"));
    }

    const auto fBig = fonts::get (13.0f, fonts::Weight::Bold, 0.06f);
    const auto fSmall = fonts::get (10.5f, fonts::Weight::Medium, 0.03f);
    // measure with the real glyph layout (includes the letter spacing)
    auto measure = [] (const Font& f, const String& t)
    {
        GlyphArrangement ga;
        ga.addLineOfText (f, t, 0.0f, 0.0f);
        return ga.getBoundingBox (0, -1, true).getWidth();
    };
    const int w = (int) std::ceil (jmax (measure (fBig, big), measure (fSmall, small))) + 30;
    const int h = 40;
    auto r = Rectangle<int> (mousePos.x + 14, mousePos.y + 12, w, h);
    if (r.getRight() > getWidth() - 2) r.setX (mousePos.x - 14 - w);
    if (r.getBottom() > getHeight() - 2) r.setY (mousePos.y - 12 - h);

    g.setColour (Colours::black.withAlpha (0.5f));
    g.fillRoundedRectangle (r.toFloat().translated (0.0f, 2.0f), 8.0f);
    g.setColour (Colour (0xff1e1e1e));
    g.fillRoundedRectangle (r.toFloat(), 8.0f);
    g.setColour (accent.withAlpha (0.8f));
    g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 8.0f, 1.0f);

    auto inner = r.reduced (11, 4);
    g.setFont (fBig);
    g.setColour (text);
    g.drawText (big, inner.removeFromTop (18), Justification::centredLeft, false);
    g.setFont (fSmall);
    g.setColour (dim);
    g.drawText (small, inner, Justification::centredLeft, false);
}

void VoiceSequencer::mouseMove (const MouseEvent& e)
{
    const int row = rowAt (e.y);
    const Col col = row >= 0 ? colAt (e.x) : ColNone;
    mousePos = e.getPosition();
    if (col == ColWave || col == ColValue) repaint();
    if (const bool hs = scrollTrack().contains (e.getPosition()); hs != hoverScroll) { hoverScroll = hs; repaint(); }
    if (row != hoverRow || col != hoverCol)
    {
        hoverRow = row;
        hoverCol = col;
        repaint();
        static const char* hints[] = {
            "Click: sequence ends here",
            "Click: set / remove the loop start",
            "Click: choose waveform · drag vertically or mouse wheel: step through",
            "Drag vertically or mouse wheel: semitones · double-click: reset",
            "Gate · off = release within the sequence (click, drag to paint)",
            "Ring modulation by the source voice (needs triangle)",
            "Hard sync to the source voice",
            "Absolute note: fixed pitch regardless of the key played (drums)",
            "" };
        String h = col == ColValue ? String() : U (hints[jmin ((int) col, 8)]);
        if (col == ColValue)
            h = U (view == ViewPulse
                     ? "Pulse width for this step · click/drag: draw · wheel: fine · double-click: type · right-click: clear (--)"
                     : "Filter cutoff for this step · click/drag: draw · wheel: fine · double-click: type · right-click: clear (--)");
        if (col == ColWave && hex())
            h = U ("Control byte ($D404): click to type hex (e.g. 41 = pulse + gate, 81 = noise + gate) · drag or wheel: waveform");
        if (onHint) onHint (linked ? String() : h);
    }
}

void VoiceSequencer::mouseExit (const MouseEvent&)
{
    hoverScroll = false;
    hoverRow = -1;
    hoverCol = ColNone;
    if (onHint) onHint ({});
    repaint();
}

// ---------------------------------------------------------------------------
// Menus and templates
// ---------------------------------------------------------------------------

void VoiceSequencer::showWaveMenu (int row)
{
    PopupMenu m;
    const auto& choices = bk::waveChoices();
    const auto cur = seq().get (row);
    for (int i = 0; i < (int) choices.size(); ++i)
    {
        String label = String (choices[(size_t) i].shortName).paddedRight (' ', 5) + U (choices[(size_t) i].longName);
        if (hex())
        {
            auto st = cur;
            st.wave = choices[(size_t) i].bits;
            label = String::toHexString ((int) st.controlByte()).paddedLeft ('0', 2).toUpperCase() + "   " + label;
        }
        m.addItem (i + 1, label, true, cur.wave == choices[(size_t) i].bits);
    }

    m.showMenuAsync (PopupMenu::Options().withTargetComponent (this).withMousePosition(),
        [safe = Component::SafePointer<VoiceSequencer> (this), row] (int r)
        {
            if (safe == nullptr || r <= 0) return;
            auto st = safe->seq().get (row);
            st.wave = bk::waveChoices()[(size_t) r - 1].bits;
            safe->seq().set (row, st);
            safe->ensureLength (row);
            safe->changed();
        });
}

void VoiceSequencer::showMenu()
{
    PopupMenu arps, sounds, drums, m;
    arps.addItem (1, "Major 0-4-7");
    arps.addItem (2, "Minor 0-3-7");
    arps.addItem (3, "Dom7 0-4-7-10");
    arps.addItem (4, "Minor7 0-3-7-10");
    arps.addItem (5, "Octave 0-12");
    arps.addItem (6, "Power 0-7-12");
    arps.addItem (7, "Sus4 0-5-7");
    arps.addItem (24, "Trill 0-1");
    sounds.addItem (20, U ("Pluck (saw click → pulse)"));
    sounds.addItem (21, U ("Noise-Attack"));
    sounds.addItem (22, U ("Sync sweep (needs a sync source)"));
    sounds.addItem (23, U ("Laser down"));
    drums.addItem (30, "Kick");
    drums.addItem (31, "Snare");
    drums.addItem (32, "Hi-Hat");
    drums.addItem (33, "Tom (follows key)");

    m.addSectionHeader ("VOICE " + String (voice + 1));
    m.addSubMenu ("Arpeggios", arps);
    m.addSubMenu ("Sounds", sounds);
    m.addSubMenu ("Drums", drums);
    m.addSeparator();
    m.addItem (100, "Copy");
    m.addItem (101, "Paste", clipboardValid);
    m.addItem (102, "Clear");
    m.addSeparator();
    m.addItem (110, U ("Import instrument…"), onImport != nullptr);
    m.addSeparator();
    m.addItem (120, U ("Undo  (\xe2\x8c\x98Z / Ctrl+Z)"), proc.undoManager.canUndo());
    m.addItem (121, "Redo", proc.undoManager.canRedo());

    m.showMenuAsync (PopupMenu::Options().withTargetComponent (&menuButton),
        [safe = Component::SafePointer<VoiceSequencer> (this)] (int r)
        {
            if (safe == nullptr || r <= 0) return;
            if (r == 110) { if (safe->onImport) safe->onImport (safe->voice); return; }
            if (r == 120) { safe->proc.undoManager.undo(); return; }
            if (r == 121) { safe->proc.undoManager.redo(); return; }
            if (r == 100) { clipboard = bk::readSequence (safe->seq()); clipboardValid = true; return; }
            if (r == 101) { if (clipboardValid) bk::writeSequence (safe->seq(), clipboard); safe->changed(); return; }
            if (r == 102)
            {
                bk::SeqData d;
                d.steps = { bk::Step() };
                bk::writeSequence (safe->seq(), d);
                safe->changed();
                return;
            }
            safe->applyTemplate (r);
        });
}

void VoiceSequencer::applyTemplate (int id)
{
    using namespace bk;
    auto S = [] (uint8_t w, int n) { Step s; s.wave = w; s.note = (int8_t) n; return s; };
    auto A = [&S] (uint8_t w, int n) { Step s = S (w, n); s.absNote = true; return s; };

    // arps keep the waveform of the first step
    uint8_t b = seq().get (0).wave;
    if (b == WaveOff || b == WaveNoise) b = WavePulse;

    SeqData d;
    auto arp = [&] (std::initializer_list<int> notes) { for (int n : notes) d.steps.push_back (S (b, n)); d.loop = 0; };

    switch (id)
    {
        case 1: arp ({ 0, 4, 7 }); break;
        case 2: arp ({ 0, 3, 7 }); break;
        case 3: arp ({ 0, 4, 7, 10 }); break;
        case 4: arp ({ 0, 3, 7, 10 }); break;
        case 5: arp ({ 0, 12 }); break;
        case 6: arp ({ 0, 7, 12 }); break;
        case 7: arp ({ 0, 5, 7 }); break;
        case 24: arp ({ 0, 1 }); break;
        case 20: d.steps = { S (WaveSaw, 12), S (b, 0) }; d.loop = 1; break;
        case 21: d.steps = { S (WaveNoise, 24), S (b, 0) }; d.loop = 1; break;
        case 22:
            for (int n = 12; n <= 30; n += 2) { Step s = S (WaveSaw, n); s.sync = true; d.steps.push_back (s); }
            d.loop = -1;
            break;
        case 23: for (int n : { 36, 30, 24, 19, 14, 10, 6, 3, 0 }) d.steps.push_back (S (b, n)); d.loop = -1; break;
        case 30: d.steps = { A (WaveNoise, 84), A (WavePulse, 50), A (WavePulse, 46), A (WaveTri, 42), A (WaveTri, 39),
                             A (WaveTri, 36), A (WaveTri, 34), A (WaveTri, 32), A (WaveTri, 31) }; d.loop = -1; break;
        case 31: d.steps = { A (WaveNoise, 88), A (WavePulse, 55), A (WavePulse, 52), A (WaveNoise, 84),
                             A (WaveNoise, 82), A (WaveNoise, 80) }; d.loop = -1; break;
        case 32: d.steps = { A (WaveNoise, 110) }; d.loop = -1; break;
        case 33: d.steps = { S (WaveNoise, 24), S (WaveTri, 0), S (WaveTri, -2), S (WaveTri, -4), S (WaveTri, -6), S (WaveTri, -8) };
                 d.loop = -1; break;
        default: return;
    }
    writeSequence (seq(), d);
    changed();
}

// ---------------------------------------------------------------------------
// Hex entry of the control byte
// ---------------------------------------------------------------------------

void VoiceSequencer::beginHexEdit (int row)
{
    if (row < 0) return;
    const int r = row - firstRow;
    if (r < 0 || r >= visibleRows()) return;
    hexRow = row;
    const auto cb = colBounds (ColWave).withY (gridArea().getY() + colHeadH + r * rowH).withHeight (rowH);
    hexEditor.setBounds (cb.reduced (14, 0).expanded (0, 1));
    hexEditor.setText (String::toHexString ((int) seq().get (row).controlByte()).paddedLeft ('0', 2).toUpperCase(), false);
    hexEditor.setVisible (true);
    hexEditor.grabKeyboardFocus();
    hexEditor.selectAll();
}

void VoiceSequencer::commitHexEdit()
{
    if (hexRow < 0) return;
    const int row = hexRow;
    hexRow = -1;
    hexEditor.setVisible (false);

    const auto text = hexEditor.getText().trim();
    if (text.isEmpty()) return;
    const int v = text.getHexValue32() & 0xff;
    if (! bk::isValidWave ((uint8_t) (v >> 4)))
    {
        if (onHint) onHint (String::toHexString (v).paddedLeft ('0', 2).toUpperCase()
                            + U (" is not a supported waveform – use 0, 1, 2, 4, 8, 3, 5, 6 or 7 as first digit"));
        return;
    }
    auto st = seq().get (row);
    st.setControlByte ((uint8_t) v);
    seq().set (row, st);
    ensureLength (row);
    changed();
}

// ---------------------------------------------------------------------------
// Pulse / filter tables
// ---------------------------------------------------------------------------
int VoiceSequencer::tableValue (int row) const
{
    return view == ViewPulse ? seq().getPw (row) : seq().getCutoff (row);
}

void VoiceSequencer::setTableValue (int row, int v)
{
    if (view == ViewPulse) seq().setPw (row, v);
    else                   seq().setCutoff (row, v);
}

int VoiceSequencer::tableDefault() const
{
    if (view == ViewPulse)
        return jlimit (0, 4095, (int) std::lround (proc.currentPatch().inst[(size_t) voice].pwStart));
    return jlimit (0, 2047, proc.currentPatch().global.cutoff);
}

String VoiceSequencer::tableText (int v) const
{
    if (hex())
        return "$" + String::toHexString (v).paddedLeft ('0', 3).toUpperCase();
    if (view == ViewPulse)
        return String (v * 100.0 / 4096.0, 1) + " %";
    return String (v);
}

void VoiceSequencer::beginValueEdit (int row)
{
    const int r = row - firstRow;
    if (row < 0 || r < 0 || r >= visibleRows()) return;
    valueRow = row;
    const auto vb = colBounds (ColValue).withY (gridArea().getY() + colHeadH + r * rowH).withHeight (rowH);
    valueEditor.setBounds (vb.withSizeKeepingCentre (90, rowH).expanded (0, 1));
    const int v = tableValue (row);
    valueEditor.setText (v < 0 ? String() : tableText (v).upToFirstOccurrenceOf (" ", false, false).removeCharacters ("$"), false);
    valueEditor.setVisible (true);
    valueEditor.grabKeyboardFocus();
    valueEditor.selectAll();
}

void VoiceSequencer::commitValueEdit()
{
    if (valueRow < 0) return;
    const int row = valueRow;
    valueRow = -1;
    valueEditor.setVisible (false);

    const auto t = valueEditor.getText().trim().replaceCharacter (',', '.');
    int v = -1;   // empty or "-" clears the step
    if (t.isNotEmpty() && t != "-" && t != "--")
    {
        if (hex()) v = t.getHexValue32();
        else if (view == ViewPulse) v = roundToInt (t.removeCharacters ("%").getDoubleValue() * 4096.0 / 100.0);
        else v = t.getIntValue();
        v = jlimit (0, tableMax(), v);
    }
    setTableValue (row, v);
    ensureLength (row);
    changed();
}
