// outSIDer – SID synthesizer
// Copyright (C) 2026  Frank "Xenox" Neumann / Particular Sound
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ProgramList.h"

using namespace juce;

namespace { String U (const char* s) { return String (CharPointer_UTF8 (s)); } }

// ---------------------------------------------------------------------------

void ListIconButton::paintButton (Graphics& g, bool over, bool down)
{
    using namespace colours;
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (down ? pillOn : (over ? pill.brighter (0.06f) : pill));
    g.fillEllipse (r);
    g.setColour (pillBorder);
    g.drawEllipse (r, 1.0f);

    // three list rows: a dot and a line each
    const auto c = over ? accent : colours::text.withAlpha (0.85f);
    g.setColour (c);
    const float s = r.getWidth() * 0.40f;
    auto d = Rectangle<float> (s, s * 0.84f).withCentre (r.getCentre());
    for (int i = 0; i < 3; ++i)
    {
        const float y = d.getY() + d.getHeight() * (float) i / 2.0f;
        g.fillEllipse (d.getX() - 1.2f, y - 1.2f, 2.4f, 2.4f);
        g.drawLine (d.getX() + s * 0.26f, y, d.getRight(), y, 1.4f);
    }
}

// ---------------------------------------------------------------------------

ProgramList::ProgramList (OutsiderProcessor& p) : proc (p)
{
    nameEditor.setMultiLine (false);
    nameEditor.setJustification (Justification::centredLeft);
    nameEditor.setIndents (10, 0);
    nameEditor.setColour (TextEditor::backgroundColourId, Colour (0xff1a1a1a));
    nameEditor.setColour (TextEditor::textColourId, colours::text);
    nameEditor.setColour (TextEditor::highlightColourId, colours::accent.withAlpha (0.35f));
    nameEditor.setColour (TextEditor::outlineColourId, colours::accent.withAlpha (0.6f));
    nameEditor.setColour (TextEditor::focusedOutlineColourId, colours::accent);
    nameEditor.setColour (CaretComponent::caretColourId, colours::accent);
    nameEditor.onReturnKey = [this] { endRename (true); };
    nameEditor.onEscapeKey = [this] { endRename (false); };
    nameEditor.onFocusLost = [this] { endRename (true); };
    nameEditor.setInputRestrictions (40);
    addChildComponent (nameEditor);

    setWantsKeyboardFocus (true);

    viewport.setViewedComponent (&rows, false);
    viewport.setScrollBarsShown (false, false);
    viewport.setScrollBarThickness (6);
    viewport.getVerticalScrollBar().setColour (ScrollBar::thumbColourId, Colours::white.withAlpha (0.18f));
    rows.setSize (100, perColumn * rowH);
    addAndMakeVisible (viewport);

    storeButton.setButtonText ("Store current sound");
    storeButton.setTooltip ("Put the sound you are editing into the selected slot");
    loadButton.setTooltip ("Load the sound of the selected slot to edit it");
    clearButton.setTooltip ("Empty the selected slot");
    importButton.setButtonText (U ("Import instrument\xe2\x80\xa6"));
    importButton.setTooltip ("Load a GoatTracker (.ins) or SID-Wizard (.swi) instrument, or pick a sound from a .sid song, and store it in the selected slot");
    importButton.onClick = [this] { if (onImport) onImport(); };

    pcSwitch.setTooltip ("Off: MIDI Program Change is ignored, so you can try other presets while the song plays");
    pcSwitch.setClickingTogglesState (true);
    pcSwitch.onClick = [this] { proc.programChangeOn = pcSwitch.getToggleState(); repaint(); };
    addAndMakeVisible (pcSwitch);

    storeButton.onClick = [this] { store(); };
    loadButton.onClick  = [this] { load(); };
    clearButton.onClick = [this] { clear(); };
    closeButton.onClick = [this] { close(); };
    for (auto* b : { &storeButton, &loadButton, &clearButton, &importButton, &closeButton })
        addAndMakeVisible (b);
}

Rectangle<int> ProgramList::card() const
{
    return getLocalBounds().withSizeKeepingCentre (920, 680);
}

void ProgramList::open()
{
    if (proc.activeSlot.load() >= 0) selected = proc.activeSlot.load();
    pcSwitch.setToggleState (proc.programChangeOn.load(), dontSendNotification);
    setVisible (true);
    toFront (true);
    grabKeyboardFocus();
    const auto c = rows.cell (selected);
    viewport.setViewPosition (0, jmax (0, c.getY() - viewport.getHeight() / 2 + rowH / 2));
    updateButtons();
    startTimerHz (10);
}

void ProgramList::close()
{
    endRename (true);
    stopTimer();
    setVisible (false);
}

void ProgramList::resized()
{
    auto c = card();
    pcSwitch.setBounds (c.getRight() - 30 - 44, c.getY() + 30, 44, 24);
    viewport.setBounds (c.getX() + 30, c.getY() + 112, c.getWidth() - 60, c.getHeight() - 112 - 80);
    rows.setSize (viewport.getWidth(), perColumn * rowH);
    const int by = c.getBottom() - 58;
    storeButton.setBounds (c.getX() + 30, by, 200, 34);
    loadButton.setBounds (storeButton.getRight() + 12, by, 100, 34);
    clearButton.setBounds (loadButton.getRight() + 12, by, 100, 34);
    importButton.setBounds (clearButton.getRight() + 12, by, 190, 34);
    closeButton.setBounds (c.getRight() - 30 - 120, by, 120, 34);
}

void ProgramList::paint (Graphics& g)
{
    using namespace colours;
    g.fillAll (Colours::black.withAlpha (0.72f));

    auto c = card().toFloat();
    g.setColour (Colour (0xff0d0d0d));
    g.fillRoundedRectangle (c, 16.0f);
    g.setColour (panelBorder);
    g.drawRoundedRectangle (c.reduced (0.5f), 16.0f, 1.0f);

    g.setFont (fonts::get (15.0f, fonts::Weight::Bold, 0.18f));
    g.setColour (text);
    g.drawText ("PROGRAM CHANGE", (int) c.getX() + 30, (int) c.getY() + 26, 400, 32, Justification::centredLeft, false);

    g.setFont (fonts::get (12.0f, fonts::Weight::Medium, 0.02f));
    g.setColour (dim);
    g.drawText (U ("MIDI Program Change 1\xe2\x80\x93" "32 switches all voices to the sound in that slot "
                   "(chip, noise and output stay). The list is saved with your project."),
                (int) c.getX() + 30, (int) c.getY() + 62, (int) c.getWidth() - 60, 24, Justification::centredLeft, true);

    g.setColour (faint.brighter (0.2f));
    g.setFont (fonts::get (11.0f, fonts::Weight::Medium, 0.02f));
    g.drawText (U ("Click to select \xc2\xb7 double-click: load (empty slot: store) \xc2\xb7 right-click: rename"),
                (int) c.getX() + 30, (int) c.getY() + 84, (int) c.getWidth() - 60, 20, Justification::centredLeft, false);

    // MIDI program change on/off, left of the switch
    const bool on = proc.programChangeOn.load();
    g.setFont (fonts::get (11.0f, fonts::Weight::Bold, 0.14f));
    g.setColour (on ? text : dim);
    g.drawText (on ? "MIDI PROGRAM CHANGE ON" : "MIDI PROGRAM CHANGE OFF",
                (int) c.getRight() - 30 - 44 - 12 - 260, (int) c.getY() + 30, 260, 24, Justification::centredRight, false);
}

void ProgramList::mouseDown (const MouseEvent& e)
{
    if (! card().contains (e.getPosition())) close();
}

void ProgramList::startRename (int slot)
{
    if (! proc.isSlotUsed (slot)) return;
    renaming = slot;
    auto r = rows.cell (slot) + rows.getPosition() + viewport.getPosition() - viewport.getViewPosition();
    r = r.reduced (0, 3).withTrimmedLeft (46).withTrimmedRight (30);
    nameEditor.setFont (fonts::get (12.5f, fonts::Weight::SemiBold, 0.02f));
    nameEditor.setText (proc.slotName (slot), false);
    nameEditor.setBounds (r);
    nameEditor.setVisible (true);
    nameEditor.toFront (true);          // above the list
    nameEditor.grabKeyboardFocus();
    nameEditor.selectAll();
}

void ProgramList::endRename (bool keep)
{
    if (renaming < 0) return;
    const int slot = renaming;
    renaming = -1;
    if (keep) proc.renameSlot (slot, nameEditor.getText());
    nameEditor.setVisible (false);
    rows.repaint();
    grabKeyboardFocus();
}

bool ProgramList::keyPressed (const KeyPress& k)
{
    if (k == KeyPress::escapeKey) { close(); return true; }
    if (k == KeyPress::upKey)     { select (selected - 1); return true; }
    if (k == KeyPress::downKey)   { select (selected + 1); return true; }
    if (k == KeyPress::leftKey)   { select (selected - perColumn); return true; }
    if (k == KeyPress::rightKey)  { select (selected + perColumn); return true; }
    if (k == KeyPress::returnKey) { if (proc.isSlotUsed (selected)) load(); else store(); return true; }
    return false;
}

void ProgramList::select (int slot)
{
    if (! isPositiveAndBelow (slot, OutsiderProcessor::kNumSlots)) return;
    selected = slot;
    const auto c = rows.cell (slot);
    auto vis = viewport.getViewArea();
    if (c.getY() < vis.getY()) viewport.setViewPosition (0, c.getY());
    else if (c.getBottom() > vis.getBottom()) viewport.setViewPosition (0, c.getBottom() - vis.getHeight());
    updateButtons();
    rows.repaint();
}

void ProgramList::store()
{
    proc.storeSlot (selected, currentName ? currentName() : String());
    updateButtons();
    rows.repaint();
}

void ProgramList::load()
{
    if (proc.loadSlot (selected))
        rows.repaint();
}

void ProgramList::clear()
{
    proc.clearSlot (selected);
    updateButtons();
    rows.repaint();
}

void ProgramList::updateButtons()
{
    const bool used = proc.isSlotUsed (selected);
    loadButton.setEnabled (used);
    clearButton.setEnabled (used);
}

void ProgramList::timerCallback()
{
    // a program change from MIDI moves the highlight
    if (const int gen = proc.slotListGeneration.load(); gen != seenGen)
    {
        seenGen = gen;
        updateButtons();
        rows.repaint();
    }
}

// ---------------------------------------------------------------------------

Rectangle<int> ProgramList::Rows::cell (int slot) const
{
    const int colW = (getWidth() - 16) / 2;
    const int col = slot / perColumn, row = slot % perColumn;
    return { col * (colW + 16), row * rowH, colW, rowH };
}

int ProgramList::Rows::slotAt (Point<int> p) const
{
    for (int col = 0; col < 2; ++col)
    {
        const auto first = cell (col * perColumn);
        if (p.x >= first.getX() && p.x < first.getRight())
        {
            const int row = p.y / rowH;
            return isPositiveAndBelow (row, perColumn) ? col * perColumn + row : -1;
        }
    }
    return -1;
}

void ProgramList::Rows::paint (Graphics& g)
{
    using namespace colours;
    auto& proc = owner.proc;
    const int active = proc.activeSlot.load();
    const auto clip = g.getClipBounds();

    for (int i = 0; i < OutsiderProcessor::kNumSlots; ++i)
    {
        const auto r = cell (i);
        if (! r.intersects (clip)) continue;
        const bool sel = i == owner.selected, used = proc.isSlotUsed (i);
        if (sel || i == hover)
        {
            g.setColour (sel ? pillOn : pill);
            g.fillRoundedRectangle (r.reduced (0, 2).toFloat(), (r.getHeight() - 4) * 0.5f);
        }
        auto t = r.reduced (16, 0);
        g.setFont (fonts::get (11.5f, fonts::Weight::Bold, 0.06f));
        g.setColour (i == active ? accent : faint.brighter (0.3f));
        g.drawText (String (i + 1), t.removeFromLeft (36), Justification::centredLeft, false);

        g.setFont (fonts::get (12.5f, used ? fonts::Weight::SemiBold : fonts::Weight::Medium, 0.02f));
        g.setColour (! used ? faint : (i == active ? accent : (sel ? text : text.withAlpha (0.85f))));
        g.drawText (used ? proc.slotName (i) : U ("\xe2\x80\x94"), t, Justification::centredLeft, true);

        if (i == active)
        {
            g.setColour (accent);
            g.fillEllipse ((float) r.getRight() - 22.0f, (float) r.getCentreY() - 3.0f, 6.0f, 6.0f);
        }
    }
}

void ProgramList::Rows::mouseMove (const MouseEvent& e)
{
    const int s = slotAt (e.getPosition());
    if (s != hover) { hover = s; repaint(); }
}

void ProgramList::Rows::mouseExit (const MouseEvent&)
{
    if (hover >= 0) { hover = -1; repaint(); }
}

void ProgramList::Rows::mouseDown (const MouseEvent& e)
{
    const int s = slotAt (e.getPosition());
    if (s < 0) return;
    owner.select (s);
    if (e.mods.isPopupMenu() && owner.proc.isSlotUsed (s))
        owner.startRename (s);              // right-click: rename in place
}

void ProgramList::Rows::mouseDoubleClick (const MouseEvent& e)
{
    const int s = slotAt (e.getPosition());
    if (s < 0 || e.mods.isPopupMenu()) return;
    owner.select (s);
    if (owner.proc.isSlotUsed (s)) owner.load(); else owner.store();
}
