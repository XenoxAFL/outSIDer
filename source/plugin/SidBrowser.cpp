// outSIDer – SID synthesizer
// Copyright (C) 2026  Frank "Xenox" Neumann / Particular Sound
// SPDX-License-Identifier: GPL-3.0-or-later

#include "SidBrowser.h"

using namespace juce;

namespace
{
    String U (const char* s) { return String (CharPointer_UTF8 (s)); }
    constexpr double kAnalyseSeconds = 300.0;   // how much of the song is played through
}

SidBrowser::SidBrowser (OutsiderProcessor& p) : proc (p)
{
    setWantsKeyboardFocus (true);

    viewport.setViewedComponent (&rows, false);
    viewport.setScrollBarsShown (true, false);
    viewport.setScrollBarThickness (6);
    viewport.getVerticalScrollBar().setColour (ScrollBar::thumbColourId, Colours::white.withAlpha (0.18f));
    addAndMakeVisible (viewport);
    addAndMakeVisible (progress);

    prevSong.setTooltip ("Previous song in this file");
    nextSong.setTooltip ("Next song in this file");
    prevSong.onClick = [this] { if (subtune > 1)           { --subtune; analyse(); } };
    nextSong.onClick = [this] { if (subtune < tune.songs) { ++subtune; analyse(); } };

    playButton.setTooltip ("Play or stop the song (Space)");
    playButton.onClick = [this] { togglePlay(); };

    for (int v = 0; v < 3; ++v)
    {
        mute[v].setButtonText (String (v + 1));
        mute[v].setTooltip ("Hear voice " + String (v + 1) + " of the song");
        mute[v].setClickingTogglesState (true);
        mute[v].setToggleState (true, dontSendNotification);
        mute[v].onClick = [this]
        {
            int mask = 0;
            for (int i = 0; i < 3; ++i) if (mute[i].getToggleState()) mask |= 1 << i;
            proc.sidPreview.setVoiceMask (mask);
        };

        target[v].setButtonText (String (v + 1));
        target[v].setTooltip ("Import the sound into voice " + String (v + 1));
        target[v].setRadioGroupId (4711);
        target[v].setClickingTogglesState (true);
        target[v].onClick = [this, v] { voice = v; };
    }

    importButton.setTooltip ("Import the selected sound (double-click a row does the same)");
    importButton.onClick = [this] { importSelected(); };
    closeButton.onClick  = [this] { close(); };
    midiButton.setButtonText (U ("Export MIDI\xe2\x80\xa6"));
    midiButton.setTooltip ("Save the song's notes as a MIDI file: one track per SID voice, "
                           "Program Change n before each note that uses sound n of this list");
    midiButton.onClick = [this] { exportMidi(); };

    for (auto* b : { &prevSong, &nextSong, &playButton, &importButton, &midiButton, &closeButton })
        addAndMakeVisible (b);
    for (int v = 0; v < 3; ++v) { addAndMakeVisible (mute[v]); addAndMakeVisible (target[v]); }
}

SidBrowser::~SidBrowser()
{
    proc.sidPreview.setSong (nullptr, true);
}

Rectangle<int> SidBrowser::card() const
{
    return getLocalBounds().withSizeKeepingCentre (920, 680);
}

String SidBrowser::open (const File& file, int targetVoice, bool storeInSlot, int slotIndex)
{
    MemoryBlock mb;
    if (! file.loadFileAsData (mb) || mb.getSize() == 0)
        return "Could not read " + file.getFileName();
    if (mb.getSize() > 70000)
        return file.getFileName() + " is too large for a .sid file.";

    const auto* bytes = static_cast<const uint8_t*> (mb.getData());
    tune = bk::parseSidFile (std::vector<uint8_t> (bytes, bytes + mb.getSize()));
    if (! tune.ok)
        return String (tune.error);

    fileName = file.getFileNameWithoutExtension();
    sidFile  = file;
    subtune  = tune.startSong;
    voice    = jlimit (0, 2, targetVoice);
    toSlot   = storeInSlot;
    slot     = slotIndex;
    target[voice].setToggleState (true, dontSendNotification);
    importButton.setButtonText (toSlot ? "Import to slot " + String (slot + 1) : String ("Import"));
    for (auto& m : mute) m.setToggleState (true, dontSendNotification);
    proc.sidPreview.setVoiceMask (7);

    const auto error = analyse();
    if (error.isNotEmpty() && sounds.empty() && tune.songs == 1)
        return error;

    setVisible (true);
    toFront (true);
    grabKeyboardFocus();
    startTimerHz (20);
    return {};
}

String SidBrowser::analyse()
{
    proc.sidPreview.setSong (nullptr, true);
    sounds.clear();
    soundSlot.clear();
    marked.clear();
    selected = -1;
    statusText.clear();

    auto l = std::make_shared<bk::SidLog> (bk::runSidTune (tune, subtune, kAnalyseSeconds));
    String error;
    if (l->ok)
    {
        log = l;
        sounds = bk::detectInstruments (*log, tune, 64);
        soundSlot.assign (sounds.size(), -1);
        if (sounds.empty()) error = "No sounds found in this song.";
        proc.sidPreview.setSong (log, tune.model != 2);
    }
    else
    {
        log.reset();
        error = String (l->error);
    }

    rows.setSize (jmax (100, viewport.getWidth()), jmax (1, (int) sounds.size()) * rowH);
    viewport.setViewPosition (0, 0);
    if (! sounds.empty()) select (0, false);
    errorText = error;
    updateButtons();
    repaint();
    return error;
}

void SidBrowser::close()
{
    stopTimer();
    proc.sidPreview.stop();
    setVisible (false);
}

void SidBrowser::resized()
{
    auto c = card();
    nextSong.setBounds (c.getRight() - 30 - 34, c.getY() + 28, 34, 30);
    prevSong.setBounds (nextSong.getX() - 120 - 34, c.getY() + 28, 34, 30);

    const int py = c.getY() + 104;
    playButton.setBounds (c.getX() + 30, py, 90, 32);
    for (int v = 2; v >= 0; --v)
        mute[v].setBounds (c.getRight() - 30 - (3 - v) * 40 + 4, py, 36, 32);
    progress.setBounds (playButton.getRight() + 16, py, mute[0].getX() - 110 - playButton.getRight() - 16, 32);

    viewport.setBounds (c.getX() + 30, c.getY() + 186, c.getWidth() - 60, c.getHeight() - 186 - 84);
    rows.setSize (viewport.getWidth() - 8, jmax (1, (int) sounds.size()) * rowH);

    const int by = c.getBottom() - 58;
    for (int v = 0; v < 3; ++v)
        target[v].setBounds (c.getX() + 30 + 110 + v * 40, by, 36, 34);
    importButton.setBounds (target[2].getRight() + 16, by, 170, 34);
    midiButton.setBounds (importButton.getRight() + 12, by, 150, 34);
    closeButton.setBounds (c.getRight() - 30 - 120, by, 120, 34);
}

void SidBrowser::paint (Graphics& g)
{
    using namespace colours;
    g.fillAll (Colours::black.withAlpha (0.72f));

    auto c = card().toFloat();
    g.setColour (Colour (0xff0d0d0d));
    g.fillRoundedRectangle (c, 16.0f);
    g.setColour (panelBorder);
    g.drawRoundedRectangle (c.reduced (0.5f), 16.0f, 1.0f);

    const int x = (int) c.getX() + 30, w = (int) c.getWidth() - 60;

    g.setFont (fonts::get (15.0f, fonts::Weight::Bold, 0.18f));
    g.setColour (text);
    g.drawText ("IMPORT FROM .SID", x, (int) c.getY() + 26, 400, 32, Justification::centredLeft, false);

    // song selector
    g.setFont (fonts::get (11.0f, fonts::Weight::Bold, 0.14f));
    g.setColour (tune.songs > 1 ? text : dim);
    g.drawText ("SONG " + String (subtune) + " / " + String (tune.songs),
                prevSong.getRight(), prevSong.getY(), nextSong.getX() - prevSong.getRight(), prevSong.getHeight(),
                Justification::centred, false);

    // title, author, released
    String title = tune.name.empty() ? fileName : String::fromUTF8 (tune.name.c_str());
    String by;
    if (! tune.author.empty())   by << String::fromUTF8 (tune.author.c_str());
    if (! tune.released.empty()) by << (by.isEmpty() ? "" : U ("  \xc2\xb7  ")) << String::fromUTF8 (tune.released.c_str());
    g.setFont (fonts::get (13.0f, fonts::Weight::SemiBold, 0.02f));
    g.setColour (accent);
    g.drawText (title, x, (int) c.getY() + 60, w, 20, Justification::centredLeft, true);
    g.setFont (fonts::get (12.0f, fonts::Weight::Medium, 0.02f));
    g.setColour (dim);
    g.drawText (by, x, (int) c.getY() + 78, w, 18, Justification::centredLeft, true);

    // time and voice labels in the player row
    const auto pr = progress.getBounds();
    g.setFont (fonts::get (11.5f, fonts::Weight::SemiBold, 0.04f));
    g.setColour (dim);
    const double rate = log ? log->callsPerSecond : 50.0;
    const int len = log ? (int) log->frames.size() : 0;
    g.drawText (timeText (proc.sidPreview.position() / rate) + " / " + timeText (len / rate),
                pr.getRight() + 8, pr.getY(), 92, pr.getHeight(), Justification::centredLeft, false);
    g.setFont (fonts::get (10.0f, fonts::Weight::Bold, 0.14f));
    g.setColour (faint.brighter (0.3f));
    g.drawText ("VOICES", mute[0].getX(), pr.getY() - 18, 120, 16, Justification::centredLeft, false);

    // list header / messages
    g.setFont (fonts::get (11.0f, fonts::Weight::Medium, 0.02f));
    g.setColour (faint.brighter (0.2f));
    const int hy = viewport.getY() - 40;
    if (errorText.isNotEmpty())
    {
        g.setColour (accent);
        g.drawText (errorText, x, hy, w, 20, Justification::centredLeft, true);
    }
    else if (statusText.isNotEmpty())
    {
        g.setColour (accent);
        g.drawText (statusText, x, hy, w, 20, Justification::centredLeft, true);
    }
    else
    {
        String info = String ((int) sounds.size()) + " sounds found";
        if (log && log->speedFactor > 1) info << U (" \xc2\xb7 player ") << log->speedFactor << "x";
        info << U (" \xc2\xb7 click: hear it in the song \xc2\xb7 double-click: import \xc2\xb7 ")
             << (SystemStats::getOperatingSystemType() & SystemStats::MacOSX ? "Cmd" : "Ctrl")
             << U ("-click: several sounds into free slots");
        g.drawText (info, x, hy, w, 20, Justification::centredLeft, false);
    }
    g.setFont (fonts::get (10.0f, fonts::Weight::Bold, 0.14f));
    g.setColour (faint.brighter (0.3f));
    const int lx = viewport.getX() + 16, lw = rows.getWidth() - 32;
    g.drawText ("SOUND", lx + 36, hy + 22, 200, 16, Justification::centredLeft, false);
    g.drawText ("VOICE", lx + lw - 250, hy + 22, 60, 16, Justification::centredLeft, false);
    g.drawText ("USED", lx + lw - 170, hy + 22, 60, 16, Justification::centredRight, false);
    g.drawText ("FIRST", lx + lw - 80, hy + 22, 80, 16, Justification::centredRight, false);

    g.setFont (fonts::get (10.0f, fonts::Weight::Bold, 0.14f));
    g.drawText ("INTO VOICE", x, closeButton.getY(), 110, closeButton.getHeight(), Justification::centredLeft, false);
}

String SidBrowser::timeText (double s)
{
    const int t = (int) s;
    return String (t / 60) + ":" + String (t % 60).paddedLeft ('0', 2);
}

void SidBrowser::mouseDown (const MouseEvent& e)
{
    if (! card().contains (e.getPosition())) close();
}

bool SidBrowser::keyPressed (const KeyPress& k)
{
    if (k == KeyPress::escapeKey) { close(); return true; }
    if (k == KeyPress::spaceKey)  { togglePlay(); return true; }
    if (k == KeyPress::upKey)     { select (selected - 1, true, k.getModifiers().withoutFlags (ModifierKeys::commandModifier)); return true; }
    if (k == KeyPress::downKey)   { select (selected + 1, true, k.getModifiers().withoutFlags (ModifierKeys::commandModifier)); return true; }
    if (k == KeyPress::returnKey) { importSelected(); return true; }
    if (k.getTextCharacter() >= '1' && k.getTextCharacter() <= '3')
    {
        const int v = k.getTextCharacter() - '1';
        mute[v].triggerClick();
        return true;
    }
    return false;
}

void SidBrowser::select (int index, bool jump, const ModifierKeys& mods)
{
    if (! isPositiveAndBelow (index, (int) sounds.size())) return;
    if (mods.isCommandDown())
    {
        // add / remove one sound (the one that was selected joins the marks)
        if (marked.empty() && selected >= 0) marked.insert (selected);
        if (marked.count (index) != 0 && marked.size() > 1) marked.erase (index);
        else marked.insert (index);
    }
    else if (mods.isShiftDown() && selected >= 0)
    {
        for (int i = jmin (selected, index); i <= jmax (selected, index); ++i) marked.insert (i);
    }
    else
        marked.clear();
    if (marked.size() == 1) marked.clear();
    selected = index;
    const auto r = Rectangle<int> (0, index * rowH, rows.getWidth(), rowH);
    auto vis = viewport.getViewArea();
    if (r.getY() < vis.getY()) viewport.setViewPosition (0, r.getY());
    else if (r.getBottom() > vis.getBottom()) viewport.setViewPosition (0, r.getBottom() - vis.getHeight());

    // start a little before the first use, so the sound is heard in its context
    if (jump && log)
    {
        const int lead = (int) (log->callsPerSecond * 0.5);
        proc.sidPreview.play (jmax (0, sounds[(size_t) index].firstFrame - lead));
    }
    updateButtons();
    rows.repaint();
}

void SidBrowser::togglePlay()
{
    if (! log) return;
    if (proc.sidPreview.isPlaying())
        proc.sidPreview.stop();
    else
        proc.sidPreview.play (proc.sidPreview.position() >= proc.sidPreview.length() ? 0 : proc.sidPreview.position());
    updateButtons();
}

void SidBrowser::importSelected()
{
    if (marked.size() > 1) { importToSlots(); return; }
    if (! isPositiveAndBelow (selected, (int) sounds.size())) return;
    const auto& s = sounds[(size_t) selected];
    auto imp = s.data;
    const String songName = tune.name.empty() ? fileName : String::fromUTF8 (tune.name.c_str());
    imp.name = (songName + " " + String::fromUTF8 (s.data.name.c_str())).toStdString();

    String info;
    proc.applyImported (voice, imp, fileName, info, log ? log->tickMul() : 1);
    if (toSlot)
    {
        proc.storeSlot (slot, proc.lastImportedName);
        proc.loadSlot (slot);
        soundSlot[(size_t) selected] = slot;
        info << U (" \xc2\xb7 stored in slot ") << (slot + 1);
    }
    if (onImported) onImported (voice, info);
}

void SidBrowser::importToSlots()
{
    // the marked sounds go into the next free program change slots, from the selected one on;
    // used slots are skipped, never overwritten
    const String songName = tune.name.empty() ? fileName : String::fromUTF8 (tune.name.c_str());
    int next = slot, first = -1, last = -1, done = 0;
    String info;
    for (int index : marked)
    {
        while (next < OutsiderProcessor::kNumSlots && proc.isSlotUsed (next)) ++next;
        if (next >= OutsiderProcessor::kNumSlots) break;
        auto imp = sounds[(size_t) index].data;
        imp.name = (songName + " " + String::fromUTF8 (imp.name.c_str())).toStdString();
        proc.applyImported (voice, imp, fileName, info, log ? log->tickMul() : 1);
        proc.storeSlot (next, proc.lastImportedName);
        soundSlot[(size_t) index] = next;
        if (first < 0) first = next;
        last = next;
        ++done;
    }
    if (done == 0)
    {
        AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, "Import from .sid",
                                          "There is no free program change slot from slot " + String (slot + 1) + " on.");
        return;
    }
    proc.loadSlot (first);
    info = "Imported " + String (done) + " sounds into slots " + String (first + 1) + U ("\xe2\x80\x93") + String (last + 1);
    if (done < (int) marked.size())
        info << U (" \xc2\xb7 ") << ((int) marked.size() - done) << " did not fit (no free slot)";
    marked.clear();
    updateButtons();
    rows.repaint();
    if (onImported) onImported (voice, info);
}

void SidBrowser::exportMidi()
{
    if (! log || sounds.empty()) return;
    const String songName = tune.name.empty() ? fileName : String::fromUTF8 (tune.name.c_str());
    const auto suggestion = sidFile.getSiblingFile (File::createLegalFileName (songName)
                                                    + (tune.songs > 1 ? " song " + String (subtune) : String()) + ".mid");
    chooser = std::make_unique<FileChooser> ("Export MIDI", suggestion, "*.mid");
    chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles
                              | FileBrowserComponent::warnAboutOverwriting,
        [safe = Component::SafePointer<SidBrowser> (this), songName] (const FileChooser& fc)
        {
            if (safe == nullptr) return;
            auto file = fc.getResult();
            if (file == File()) return;
            if (! file.hasFileExtension ("mid")) file = file.withFileExtension ("mid");

            double bpm = 120.0;
            const auto data = bk::writeMidiFile (*safe->log, safe->sounds, songName.toStdString(), &bpm, &safe->soundSlot);
            if (! file.replaceWithData (data.data(), data.size()))
            {
                AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Export MIDI",
                                                  "Could not write " + file.getFullPathName());
                return;
            }
            int mapped = 0;
            for (int sl : safe->soundSlot) if (sl >= 0) ++mapped;
            const int n = jmin (32, (int) safe->sounds.size());
            String msg = "Saved " + file.getFileName() + U (" \xc2\xb7 ")
                       + String (bpm, 2).trimCharactersAtEnd ("0").trimCharactersAtEnd (".") + U (" BPM \xc2\xb7 ");
            if (mapped == (int) safe->sounds.size())
                msg << "Program Changes match the slots you imported to";
            else if (mapped > 0)
                msg << "imported sounds use their slots, the others their sound number";
            else
                msg << U ("Program Change = sound number: import sounds 01\xe2\x80\x93") << String (n).paddedLeft ('0', 2)
                    << " into slots 1" << U ("\xe2\x80\x93") << n;
            safe->statusText = msg;
            safe->repaint();
        });
}

void SidBrowser::updateButtons()
{
    const bool has = log != nullptr;
    playButton.setEnabled (has);
    playButton.setButtonText (proc.sidPreview.isPlaying() ? "Stop" : "Play");
    playButton.setToggleState (proc.sidPreview.isPlaying(), dontSendNotification);
    importButton.setEnabled (isPositiveAndBelow (selected, (int) sounds.size()));
    midiButton.setEnabled (has && ! sounds.empty());
    if (marked.size() > 1)
        importButton.setButtonText ("Import " + String ((int) marked.size()) + " to slots");
    else
        importButton.setButtonText (toSlot ? "Import to slot " + String (slot + 1) : String ("Import"));
    prevSong.setEnabled (subtune > 1);
    nextSong.setEnabled (subtune < tune.songs);
}

void SidBrowser::timerCallback()
{
    const bool playing = proc.sidPreview.isPlaying();
    if (playing != playButton.getToggleState()) updateButtons();
    progress.repaint();
    repaint (progress.getRight(), progress.getY(), 100, progress.getHeight());
}

// ---------------------------------------------------------------------------

void SidBrowser::Progress::paint (Graphics& g)
{
    using namespace colours;
    auto r = getLocalBounds().toFloat().reduced (0.0f, 12.0f);
    g.setColour (Colour (0xff262626));
    g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
    const int len = owner.proc.sidPreview.length();
    if (len <= 0) return;

    // where the selected sound is used first
    if (isPositiveAndBelow (owner.selected, (int) owner.sounds.size()))
    {
        const float fx = r.getX() + r.getWidth() * (float) owner.sounds[(size_t) owner.selected].firstFrame / (float) len;
        g.setColour (faint.brighter (0.4f));
        g.fillRect (fx - 1.0f, r.getY() - 5.0f, 2.0f, r.getHeight() + 10.0f);
    }
    const float t = jlimit (0.0f, 1.0f, (float) owner.proc.sidPreview.position() / (float) len);
    g.setColour (accent);
    g.fillRoundedRectangle (r.withWidth (jmax (r.getHeight(), r.getWidth() * t)), r.getHeight() * 0.5f);
}

void SidBrowser::Progress::mouseDown (const MouseEvent& e)
{
    const int len = owner.proc.sidPreview.length();
    if (len <= 0) return;
    const float t = jlimit (0.0f, 1.0f, (float) e.x / (float) jmax (1, getWidth()));
    owner.proc.sidPreview.play ((int) (t * (float) len));
    owner.updateButtons();
}

// ---------------------------------------------------------------------------

void SidBrowser::Rows::paint (Graphics& g)
{
    using namespace colours;
    const auto clip = g.getClipBounds();

    for (int i = 0; i < (int) owner.sounds.size(); ++i)
    {
        const auto r = Rectangle<int> (0, i * rowH, getWidth(), rowH);
        if (! r.intersects (clip)) continue;
        const auto& s = owner.sounds[(size_t) i];
        const bool sel = i == owner.selected || owner.marked.count (i) != 0;
        if (sel || i == hover)
        {
            g.setColour (sel ? pillOn : pill);
            g.fillRoundedRectangle (r.reduced (0, 2).toFloat(), (r.getHeight() - 4) * 0.5f);
        }
        auto t = r.reduced (16, 0);
        const int lw = t.getWidth();

        // number, then the name without its number
        String name = String::fromUTF8 (s.data.name.c_str());
        const String num = name.upToFirstOccurrenceOf (" ", false, false);
        name = name.fromFirstOccurrenceOf (" ", false, false);
        g.setFont (fonts::get (11.5f, fonts::Weight::Bold, 0.06f));
        g.setColour (faint.brighter (0.3f));
        g.drawText (num, t.getX(), t.getY(), 36, rowH, Justification::centredLeft, false);

        g.setFont (fonts::get (12.5f, fonts::Weight::SemiBold, 0.02f));
        g.setColour (sel ? text : text.withAlpha (0.85f));
        g.drawText (name, t.getX() + 36, t.getY(), lw - 36 - 260, rowH, Justification::centredLeft, true);

        g.setFont (fonts::get (11.5f, fonts::Weight::SemiBold, 0.04f));
        g.setColour (dim);
        g.drawText ("V" + String (s.voice + 1), t.getX() + lw - 250, t.getY(), 60, rowH, Justification::centredLeft, false);
        g.drawText (String (s.uses) + U ("\xc3\x97"), t.getX() + lw - 170, t.getY(), 60, rowH, Justification::centredRight, false);
        g.drawText (timeText (s.firstSeconds), t.getX() + lw - 80, t.getY(), 80, rowH, Justification::centredRight, false);
    }
}

void SidBrowser::Rows::mouseMove (const MouseEvent& e)
{
    const int i = e.y / rowH;
    const int h = isPositiveAndBelow (i, (int) owner.sounds.size()) ? i : -1;
    if (h != hover) { hover = h; repaint(); }
}

void SidBrowser::Rows::mouseExit (const MouseEvent&)
{
    if (hover >= 0) { hover = -1; repaint(); }
}

void SidBrowser::Rows::mouseDown (const MouseEvent& e)
{
    owner.select (e.y / rowH, true, e.mods);
}

void SidBrowser::Rows::mouseDoubleClick (const MouseEvent& e)
{
    if (e.mods.isCommandDown() || e.mods.isShiftDown()) return;   // fast marking, no import
    owner.select (e.y / rowH, false);
    owner.importSelected();
}
