// outSIDer – SID synthesizer
// Copyright (C) 2026  Frank "Xenox" Neumann / Particular Sound
// SPDX-License-Identifier: GPL-3.0-or-later

#include "PluginEditor.h"

using namespace juce;

namespace
{
    String U (const char* s) { return String (CharPointer_UTF8 (s)); }
}

// ===========================================================================
// MainView
// ===========================================================================

MainView::MainView (OutsiderProcessor& p) : proc (p)
{
    addMouseListener (this, true);
    setWantsKeyboardFocus (true);
    Knob::contextHandler = [] (Knob& k)
    {
        if (auto* mv = k.findParentComponentOfClass<MainView>())
            mv->showKnobMenu (k);
    };

    auto& s = proc.apvts;
    auto param = [&s] (const String& id) -> RangedAudioParameter& { return *s.getParameter (id); };

    // ---------------------------------------------------------------- header
    presetButton.onClick = [this] { browser.open(); };
    browser.onSelect = [this] (int id) { selectPresetId (id); };
    browser.onDelete = [this] (const PresetEntry& e)
    {
        proc.deleteUserPreset (e.file);
        rebuildPresetList();
    };
    browser.onImport = [this] { browser.close(); importInstrument (editVoice()); };
    browser.showFolder = []
    {
        auto dir = OutsiderProcessor::userPresetFolder();
        dir.createDirectory();
        dir.startAsProcess();
    };
    prevPreset.setButtonText (U ("‹"));
    nextPreset.setButtonText (U ("›"));
    prevPreset.onClick = [this] { stepPreset (-1); };
    nextPreset.onClick = [this] { stepPreset (+1); };
    savePreset.onClick = [this] { saveOverlay.open (proc.currentUserPreset, proc.currentCategory()); };
    addAndMakeVisible (savePreset);
    programsButton.onClick = [this] { programs.open(); };
    addAndMakeVisible (programsButton);
    addAndMakeVisible (scope);
    programs.currentName = [this] { return presetButton.name; };
    programs.onImport = [this] { importInstrument (editVoice(), true); };

    saveOverlay.nameExists = [] (const String& n) { return OutsiderProcessor::userPresetFile (n).existsAsFile(); };
    saveOverlay.save = [this] (const String& n, const String& c)
    {
        if (! proc.saveUserPreset (n, c)) return false;
        rebuildPresetList();
        return true;
    };
    saveOverlay.showFolder = []
    {
        auto dir = OutsiderProcessor::userPresetFolder();
        dir.createDirectory();
        dir.startAsProcess();
    };
    addChildComponent (saveOverlay);
    rebuildPresetList();
    addAndMakeVisible (presetButton);
    addChildComponent (browser);
    addAndMakeVisible (prevPreset);
    addAndMakeVisible (nextPreset);

    logo.onClick = [this] { credits.setVisible (true); credits.toFront (false); };
    addAndMakeVisible (logo);

    // ---------------------------------------------------------------- global strip
    addAndMakeVisible (globalPanel);
    modeSeg  = std::make_unique<ChoiceSegmented> (param (ids::mode));
    chipSeg  = std::make_unique<ChoiceSegmented> (param (ids::chip));
    tickSeg  = std::make_unique<ChoiceSegmented> (param (ids::tickMul));
    hrSeg    = std::make_unique<ChoiceSegmented> (param (ids::hardRestart));
    modeSeg->setTooltip (U ("Poly: up to 3 notes · Mono: all voices play the same note (layers, sync, ring) · Arp: held chords are arpeggiated"));
    chipSeg->setTooltip (U ("6581: gritty, distorted filter of the original breadbin · 8580: cleaner, C64C"));
    tickSeg->setTooltip (U ("Multispeed: how often the player runs per frame · Host: follow the DAW tempo (at 125 BPM exactly like 1x, a 16th note = 6 ticks)"));
    hrSeg->setTooltip (U ("Resets the envelope before every note · Short = snappy, no delay · Long = classic (1 frame) · 2 Frames = like SID-Wizard HR type 2 – best for drums"));
    for (auto* c : std::initializer_list<Component*> { modeSeg.get(), chipSeg.get(), tickSeg.get(), hrSeg.get(),
                                                       &modeCap, &chipCap, &tickCap, &hrCap, &legatoCap, &legatoSwitch })
        addAndMakeVisible (c);
    legatoAtt = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (s, ids::legato, legatoSwitch);
    legatoSwitch.setTooltip (U ("Mono: overlapping notes do not retrigger the envelope"));

    // ---------------------------------------------------------------- voice panel
    addAndMakeVisible (voicePanel);
    voiceSel.onClick = [this] (int i) { selectVoice (i); };
    voiceSel.setTooltip (U ("Which voice you are editing – or just click into its sequence"));
    linkSwitch.setButtonText ("All like voice 1");
    linkSwitch.setTooltip (U ("Voices 2 and 3 use the sound and sequence of voice 1 – ideal for poly chords"));
    linkAtt = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (s, ids::link, linkSwitch);
    filterSwitch.setButtonText ("Through filter");
    filterSwitch.setTooltip (U ("Route this voice through the SID filter"));
    envCap.setText ("Envelope");  envCap.just = Justification::centredLeft;
    pitchCap.setText ("Pitch");  pitchCap.just = Justification::centredLeft;
    pulseCap.setText ("Pulse Width");   pulseCap.just = Justification::centredLeft;
    vibCap.setText ("Vibrato");        vibCap.just = Justification::centredLeft;
    voiceCap.font = fonts::get (15.5f, fonts::Weight::Bold, 0.16f);
    voiceCap.fontSet = true;
    voiceCap.colour = colours::accent;
    for (auto* c : std::initializer_list<Component*> { &voiceCap, &voiceSel, &linkSwitch, &filterSwitch, &envCap, &pitchCap, &pulseCap, &vibCap,
                                                       &atk, &dec, &sus, &rel, &transpose, &detune, &glide,
                                                       &pwStart, &pwSpeed, &pwMin, &pwMax, &vibDepth, &vibSpeed, &vibDelay })
        addAndMakeVisible (c);

    // ---------------------------------------------------------------- filter / global
    addAndMakeVisible (soundPanel);
    filterModes = std::make_unique<BoolSegmented> (StringArray { "LP", "BP", "HP" },
                      Array<RangedAudioParameter*> { &param (ids::lp), &param (ids::bp), &param (ids::hp) });
    filterModes->setTooltip (U ("Filter type: lowpass, bandpass, highpass – combinable (LP+HP = notch)"));
    addAndMakeVisible (outPanel);
    filterEnvCap.setText ("Filter Envelope");
    filterEnvCap.just = Justification::centredLeft;
    for (auto* c : std::initializer_list<Component*> { &filterCap, &outCap, filterModes.get(), &cutoff, &resonance, &sweep, &character,
                                                       &filterEnvCap, &fEnvA, &fEnvD, &fEnvS, &fEnvR, &fEnvAmt,
                                                       &volume, &gain, &arpSpeed, &bend })
        addAndMakeVisible (c);
    fEnvA.attach (s, ids::fEnvA);
    fEnvD.attach (s, ids::fEnvD);
    fEnvS.attach (s, ids::fEnvS);
    fEnvR.attach (s, ids::fEnvR);
    fEnvAmt.attach (s, ids::fEnvAmt);
    fEnvAmt.slider.setTooltip (U ("How far the envelope moves the cutoff – positive opens, negative closes the filter"));
    cutoff.attach (s, ids::cutoff);
    resonance.attach (s, ids::resonance);
    sweep.attach (s, ids::fSweep);
    character.attach (s, ids::filterChar);
    volume.attach (s, ids::volume);
    gain.attach (s, ids::gain);
    arpSpeed.attach (s, ids::arpSpeed);
    bend.attach (s, ids::bendRange);
    sweep.slider.setTooltip (U ("Cutoff change per tick from the start of the note"));
    character.slider.setTooltip (U ("Filter curve: every real 6581 sounds different (0 = dark, 1 = bright)"));
    volume.slider.setTooltip (U ("SID master volume ($D418)"));

    noiseSwitch.setButtonText ("Orig. noise");
    noiseSwitch.setTooltip (U ("On: authentic SID behaviour – released notes keep leaking a faint tone, chip changes thump. "
                               "Off: idle oscillators are stopped and the chip settles quietly, for a calmer sound in the DAW"));
    noiseAtt = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (s, ids::origNoise, noiseSwitch);
    addAndMakeVisible (noiseSwitch);

    // ---------------------------------------------------------------- sequencer
    addAndMakeVisible (seqPanel);
    for (int v = 0; v < 3; ++v)
    {
        sequencers[v] = std::make_unique<VoiceSequencer> (proc, v);
        sequencers[v]->onSelect = [this] (int i) { if (i != selectedVoice) selectVoice (i); };
        sequencers[v]->onHint = [this] (const String& h) { hint.setText (h, dontSendNotification); };
        sequencers[v]->onImport = [this] (int voice) { importInstrument (voice); };
        addAndMakeVisible (*sequencers[v]);
    }
    hint.setFont (fonts::get (11.5f, fonts::Weight::Medium, 0.03f));
    hint.setColour (Label::textColourId, colours::dim);
    hint.setJustificationType (Justification::centredLeft);
    addAndMakeVisible (focusFrame);
    addAndMakeVisible (hint);

    hexSwitch.setButtonText ("Hex view");
    hexSwitch.setTooltip (U ("Show the WAVE column as the SID control byte in hex, like in a tracker (41 = pulse + gate)"));
    hexSwitch.setToggleState (proc.hexView, dontSendNotification);
    hexSwitch.onClick = [this]
    {
        proc.hexView = hexSwitch.getToggleState();
        for (auto& sq : sequencers) sq->repaint();
    };
    addAndMakeVisible (hexSwitch);

    addChildComponent (credits);
    addChildComponent (programs);
    addChildComponent (sidBrowser);
    // development aid: OUTSIDER_WEB_BACKDROP=1 hides everything that moves or shows a value, so a
    // screenshot gives the background of the browser version (web/site/backdrop.jpg)
    if (SystemStats::getEnvironmentVariable ("OUTSIDER_WEB_BACKDROP", {}).isNotEmpty())
        Timer::callAfterDelay (300, [safe = Component::SafePointer<MainView> (this)]
        {
            if (safe == nullptr) return;
            auto& m = *safe;
            for (auto* k : { &m.atk, &m.dec, &m.sus, &m.rel, &m.transpose, &m.detune, &m.glide, &m.pwStart, &m.pwSpeed,
                             &m.pwMin, &m.pwMax, &m.vibDepth, &m.vibSpeed, &m.vibDelay, &m.cutoff, &m.resonance, &m.sweep,
                             &m.character, &m.fEnvA, &m.fEnvD, &m.fEnvS, &m.fEnvR, &m.fEnvAmt, &m.volume, &m.gain,
                             &m.arpSpeed, &m.bend })
                k->slider.setVisible (false);
            for (auto* c : std::initializer_list<Component*> { m.modeSeg.get(), m.chipSeg.get(), m.tickSeg.get(), m.hrSeg.get(),
                             &m.legatoSwitch, &m.voiceSel, &m.voiceCap, &m.linkSwitch, &m.filterSwitch, m.pwModeSeg.get(),
                             m.filterModes.get(), &m.noiseSwitch, &m.focusFrame, &m.hint, &m.hexSwitch, &m.prevPreset,
                             &m.presetButton, &m.nextPreset, &m.savePreset, &m.programsButton, &m.scope })
                if (c != nullptr) c->setVisible (false);
            for (auto& sq : m.sequencers) sq->setVisible (false);
            m.repaint();
        });

    // development aid: OUTSIDER_SID_DEMO=/path/song.sid opens the .sid browser at start
    if (const auto demo = SystemStats::getEnvironmentVariable ("OUTSIDER_SID_DEMO", {}); demo.isNotEmpty())
        Timer::callAfterDelay (400, [safe = Component::SafePointer<MainView> (this), demo]
        {
            if (safe != nullptr && safe->sidBrowser.open (File (demo), 0, false, 0).isEmpty())
                safe->sidBrowser.grabKeyboardFocus();
        });
    sidBrowser.onImported = [this] (int voice, const String& info)
    {
        selectVoice (voice);
        hint.setText (info, dontSendNotification);
        programs.refresh();
    };
    browser.toFront (false);
    saveOverlay.toFront (false);

    selectVoice (0);
    startTimerHz (30);
}

MainView::~MainView() { stopTimer(); }

bool MainView::isLinked() const { return proc.apvts.getRawParameterValue (ids::link)->load() > 0.5f; }
int  MainView::editVoice() const { return isLinked() ? 0 : selectedVoice; }

void MainView::selectVoice (int v)
{
    selectedVoice = v;
    voiceSel.setSelected (v);
    for (int i = 0; i < 3; ++i) sequencers[i]->setSelected (i == v);
    bindVoiceControls();
    updateSequencerFocus();
    repaint();
}

// The selected voice's sequencer gets a frame, the other two are dimmed a little (they
// stay fully usable) and light up while the mouse is over them.
void MainView::updateSequencerFocus (Point<int> mouse)
{
    for (int i = 0; i < 3; ++i)
    {
        auto& sq = *sequencers[i];
        const bool hot = i == selectedVoice || sq.getBounds().contains (mouse);
        sq.setAlpha (hot ? 1.0f : 0.72f);
    }
    if (sequencers[selectedVoice] != nullptr)
        focusFrame.setBounds (sequencers[selectedVoice]->getBounds().expanded (10, 7));
}

void MainView::mouseMove (const MouseEvent& e)
{
    updateSequencerFocus (e.getEventRelativeTo (this).getPosition());
}

void MainView::mouseExit (const MouseEvent& e)
{
    const auto p = e.getEventRelativeTo (this).getPosition();
    updateSequencerFocus (getLocalBounds().contains (p) ? p : Point<int> (-1, -1));
}


void MainView::bindVoiceControls()
{
    const int v = editVoice();
    voiceCap.setText ("Voice " + String (v + 1));     // the voice the knobs belong to
    if (v == boundVoice) return;
    boundVoice = v;

    auto& s = proc.apvts;
    atk.attach (s, ids::v (v, "atk"));
    dec.attach (s, ids::v (v, "dec"));
    sus.attach (s, ids::v (v, "sus"));
    rel.attach (s, ids::v (v, "rel"));
    transpose.attach (s, ids::v (v, "transpose"));
    detune.attach (s, ids::v (v, "detune"));
    glide.attach (s, ids::v (v, "glide"));
    pwStart.attach (s, ids::v (v, "pwStart"));
    pwSpeed.attach (s, ids::v (v, "pwSpeed"));
    pwMin.attach (s, ids::v (v, "pwMin"));
    pwMax.attach (s, ids::v (v, "pwMax"));
    vibDepth.attach (s, ids::v (v, "vibDepth"));
    vibSpeed.attach (s, ids::v (v, "vibSpeed"));
    vibDelay.attach (s, ids::v (v, "vibDelay"));

    filterAtt.reset();
    filterAtt = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (s, ids::v (v, "filter"), filterSwitch);

    pwModeSeg = std::make_unique<ChoiceSegmented> (*s.getParameter (ids::v (v, "pwMode")));
    pwModeSeg->setTooltip (U ("Pulse width modulation: Static · Ping-Pong (back and forth between min and max) · Rising (sawtooth)"));
    addAndMakeVisible (*pwModeSeg);
    resized();
}

void MainView::rebuildPresetList()
{
    presetEntries.clear();
    for (int i = 0; i < proc.getNumPrograms(); ++i)
        presetEntries.push_back ({ i + 1, proc.getProgramName (i), proc.factoryCategory (i), false, {} });

    userFiles = proc.getUserPresets();
    for (int i = 0; i < userFiles.size(); ++i)
        presetEntries.push_back ({ userIdBase + 1 + i, userFiles[i].getFileNameWithoutExtension(),
                                   OutsiderProcessor::readPresetCategory (userFiles[i]), true, userFiles[i] });

    browser.setEntries (presetEntries, currentPresetId());
    seenPresetList = proc.presetListGeneration.load();
    seenPresetId = -1;   // force a refresh in the timer
}

int MainView::currentPresetId() const
{
    if (proc.currentSoundName().isNotEmpty())
        return -10 - jmax (0, proc.activeSlot.load());   // a sound from the program change list
    if (proc.currentUserPreset.isNotEmpty())
    {
        for (int i = 0; i < userFiles.size(); ++i)
            if (userFiles[i].getFileNameWithoutExtension() == proc.currentUserPreset)
                return userIdBase + 1 + i;
        return 0;   // user preset that is no longer in the folder
    }
    return proc.getCurrentProgram() + 1;
}

void MainView::selectPresetId (int id)
{
    if (id > userIdBase)
    {
        const int i = id - userIdBase - 1;
        if (isPositiveAndBelow (i, userFiles.size()))
            proc.loadUserPreset (userFiles[i]);
    }
    else if (id > 0)
        proc.setCurrentProgram (id - 1);
}

void MainView::stepPreset (int delta)
{
    Array<int> order;
    for (int i = 0; i < proc.getNumPrograms(); ++i) order.add (i + 1);
    for (int i = 0; i < userFiles.size(); ++i) order.add (userIdBase + 1 + i);

    int pos = order.indexOf (currentPresetId());
    pos = pos < 0 ? 0 : jlimit (0, order.size() - 1, pos + delta);
    selectPresetId (order[pos]);
}

void MainView::timerCallback()
{
    if (const int g = proc.midiMapGeneration.load(); g != seenMidiMap)
    {
        if (seenMidiMap >= 0 && learningParam.isNotEmpty())
        {
            const int cc = proc.ccFor (learningParam);
            auto* prm = proc.apvts.getParameter (learningParam);
            if (cc >= 0 && prm != nullptr)
                hint.setText (prm->getName (40) + U (" \xe2\x86\x92 MIDI CC ") + String (cc), dontSendNotification);
            learningParam = {};
        }
        seenMidiMap = g;
    }

    const bool linked = isLinked();
    if (linked != seenLink)
    {
        seenLink = linked;
        sequencers[1]->setLinked (linked);
        sequencers[2]->setLinked (linked);
        bindVoiceControls();
    }

    for (int v = 0; v < 3; ++v)
    {
        // linked voices show their playhead on voice 1's sequence
        int src = v;
        if (linked && v == 0)
            for (int k = 0; k < 3; ++k) if (proc.gateOf (k)) { src = k; break; }
        sequencers[v]->setPlayhead (proc.stepOf (src), proc.gateOf (src));
    }

    if (proc.sequenceGeneration.load() != seenGeneration)
    {
        seenGeneration = proc.sequenceGeneration.load();
        for (auto& sq : sequencers) sq->refresh();
    }
    if (hexSwitch.getToggleState() != proc.hexView)
    {
        hexSwitch.setToggleState (proc.hexView, dontSendNotification);
        for (auto& sq : sequencers) sq->repaint();
    }
    if (proc.presetListGeneration.load() != seenPresetList)
        rebuildPresetList();
    if (const int id = currentPresetId(); id != seenPresetId)
    {
        seenPresetId = id;
        String name = proc.currentUserPreset, cat = "User";
        for (const auto& e : presetEntries)
            if (e.id == id) { name = e.name; cat = e.category; }
        if (id <= -10) { name = proc.currentSoundName(); cat = "Program " + String (-10 - id + 1); }
        presetButton.setPreset (name, cat);
        browser.setCurrent (id);
    }
}

void MainView::paint (Graphics& g)
{
    using namespace colours;
    g.fillAll (bg);

    drawProductName (g, { 42.0f, 22.0f, 280.0f, 38.0f }, 30.0f, Justification::centredLeft);

    if (showBlocks)
    {
        // thin strip of C64 colour blocks under the header, like on the Maschine+ panel
        static const uint32 c64[] = { 0xff68372B, 0xff9A6759, 0xff6F4F25, 0xffB8C76F, 0xff9AD284, 0xff588D43,
                                      0xff70A4B2, 0xff6C5EB5, 0xff352879, 0xff6F3D86, 0xff959595, 0xff6C6C6C };
        static const int widths[] = { 70, 46, 96, 40, 84, 88, 40, 110, 58, 92, 44, 80 };
        float x = 24.0f;
        const float w = (float) designW - 48.0f;
        int total = 0;
        for (int wd : widths) total += wd + 4;
        for (int i = 0; i < 12; ++i)
        {
            const float bw = (float) widths[i] * w / (float) total;
            g.setColour (Colour (c64[i]).withAlpha (0.85f));
            g.fillRoundedRectangle (x, 83.0f, bw - 4.0f, 5.0f, 2.0f);
            x += bw;
        }
    }
    g.setFont (fonts::get (10.0f, fonts::Weight::SemiBold, 0.22f));
    g.setColour (faint.brighter (0.25f));
    g.drawText (U ("SID 6581 · 8580 SYNTHESIZER"), 46, 58, 360, 16, Justification::centredLeft, false);
}

void MainView::resized()
{
    // ---- header
    prevPreset.setBounds (330, 32, 34, 34);
    presetButton.setBounds (370, 32, 264, 34);
    nextPreset.setBounds (640, 32, 34, 34);
    savePreset.setBounds (686, 32, 34, 34);
    programsButton.setBounds (730, 32, 34, 34);
    scope.setBounds (782, 32, 112, 34);
    logo.setBounds (designW - 32 - 262, 22, 262, 56);

    // ---- global strip
    globalPanel.setBounds (24, 94, designW - 48, 88);
    {
        struct G { Component* cap; Component* ctl; int w; };
        G groups[] = { { &modeCap, modeSeg.get(), 200 }, { &chipCap, chipSeg.get(), 150 },
                       { &tickCap, tickSeg.get(), 290 }, { &hrCap, hrSeg.get(), 320 }, { &legatoCap, &legatoSwitch, 70 } };
        int total = 0;
        for (auto& gr : groups) total += gr.w;
        const int gap = (globalPanel.getWidth() - 40 - total) / 4;
        int x = globalPanel.getX() + 20;
        for (auto& gr : groups)
        {
            gr.cap->setBounds (x, globalPanel.getY() + 14, gr.w, 16);
            if (gr.ctl == &legatoSwitch) gr.ctl->setBounds (x + gr.w / 2 - 22, globalPanel.getY() + 40, 46, 32);
            else                         gr.ctl->setBounds (x, globalPanel.getY() + 40, gr.w, 34);
            x += gr.w + gap;
        }
    }

    // ---- voice panel
    const int py = 194, ph = 298;
    voicePanel.setBounds (24, py, 580, ph);
    const int vx = voicePanel.getX();
    voiceCap.setBounds (vx + 22, py + 16, 88, 30);
    voiceSel.setBounds (vx + 110, py + 14, 108, 32);
    linkSwitch.setBounds (vx + 230, py + 16, 172, 28);
    filterSwitch.setBounds (vx + 408, py + 16, 168, 28);

    static constexpr int kw = 70, ks = 72;
    auto knobRow = [] (std::initializer_list<Knob*> knobs, int x, int y)
    {
        for (auto* k : knobs) { k->setBounds (x, y, kw, 86); x += ks; }
    };
    const int groupB = vx + 18 + 4 * ks + 22;
    envCap.setBounds (vx + 22, py + 62, 200, 16);
    pitchCap.setBounds (groupB + 4, py + 62, 200, 16);
    knobRow ({ &atk, &dec, &sus, &rel }, vx + 18, py + 82);
    knobRow ({ &transpose, &detune, &glide }, groupB, py + 82);

    pulseCap.setBounds (vx + 22, py + 182, 120, 16);
    if (pwModeSeg) pwModeSeg->setBounds (vx + 116, py + 176, 206, 28);
    vibCap.setBounds (groupB + 4, py + 182, 200, 16);
    knobRow ({ &pwStart, &pwSpeed, &pwMin, &pwMax }, vx + 18, py + 204);
    knobRow ({ &vibDepth, &vibSpeed, &vibDelay }, groupB, py + 204);

    // ---- filter
    soundPanel.setBounds (voicePanel.getRight() + 8, py, 5 * ks + 28, ph);
    const int sx = soundPanel.getX();
    filterCap.setBounds (sx + 22, py + 16, 80, 30);
    filterModes->setBounds (sx + soundPanel.getWidth() - 20 - 180, py + 14, 180, 32);
    knobRow ({ &cutoff, &resonance, &sweep, &character }, sx + 14, py + 82);
    filterEnvCap.setBounds (sx + 18, py + 182, 200, 16);
    knobRow ({ &fEnvA, &fEnvD, &fEnvS, &fEnvR, &fEnvAmt }, sx + 14, py + 204);

    // ---- global
    outPanel.setBounds (soundPanel.getRight() + 8, py, designW - 24 - (soundPanel.getRight() + 8), ph);
    const int ox = outPanel.getX() + (outPanel.getWidth() - 2 * ks) / 2;
    outCap.setBounds (outPanel.getX() + 22, py + 16, 120, 30);
    knobRow ({ &volume, &gain }, ox, py + 82);
    knobRow ({ &arpSpeed, &bend }, ox, py + 204);
    noiseSwitch.setBounds (outPanel.getX() + 18, py + 174, outPanel.getWidth() - 30, 28);

    // ---- sequencer
    seqPanel.setBounds (24, py + ph + 8, designW - 48, designH - (py + ph + 8) - 18);
    auto inner = seqPanel.getBounds().reduced (20, 16);
    {
        auto bottom = inner.removeFromBottom (24);
        hexSwitch.setBounds (bottom.removeFromRight (130));
        hint.setBounds (bottom);
    }
    inner.removeFromBottom (6);
    const int gap = 22;
    const int w = (inner.getWidth() - 2 * gap) / 3;
    for (int v = 0; v < 3; ++v)
        sequencers[v]->setBounds (inner.getX() + v * (w + gap), inner.getY(), w, inner.getHeight());
    updateSequencerFocus();

    credits.setBounds (getLocalBounds());
    saveOverlay.setBounds (getLocalBounds());
    browser.setBounds (getLocalBounds());
    programs.setBounds (getLocalBounds());
    sidBrowser.setBounds (getLocalBounds());
}

// ===========================================================================
// Editor: scales the MainView
// ===========================================================================

OutsiderEditor::OutsiderEditor (OutsiderProcessor& p)
    : AudioProcessorEditor (&p), proc (p), view (p)
{
    addAndMakeVisible (view);
    setLookAndFeel (&lnf);
    tooltips.setLookAndFeel (&lnf);

    constrainer.setFixedAspectRatio ((double) MainView::designW / MainView::designH);
    constrainer.setSizeLimits (MainView::designW / 2, MainView::designH / 2, MainView::designW * 3 / 2, MainView::designH * 3 / 2);
    setConstrainer (&constrainer);
    setResizable (true, true);

    const float scale = jlimit (0.5f, 1.5f, proc.uiScale);
    setSize (roundToInt (MainView::designW * scale), roundToInt (MainView::designH * scale));
}

OutsiderEditor::~OutsiderEditor()
{
    tooltips.setLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

void OutsiderEditor::paint (Graphics& g)
{
    g.fillAll (colours::bg);
}

void OutsiderEditor::resized()
{
    const float scale = (float) getWidth() / (float) MainView::designW;
    proc.uiScale = scale;
    view.setBounds (0, 0, MainView::designW, MainView::designH);
    view.setTransform (AffineTransform::scale (scale));
}

// ---------------------------------------------------------------------------
// Instrument import (GoatTracker / SID-Wizard / .sid songs)
// ---------------------------------------------------------------------------
void MainView::importInstrument (int voice, bool storeInSlot)
{
    static File lastFolder = File::getSpecialLocation (File::userHomeDirectory);
    importChooser = std::make_unique<FileChooser> ("Import instrument into voice " + String (voice + 1),
                                                   lastFolder, "*.ins;*.swi;*.sid");
    importChooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles,
        [safe = Component::SafePointer<MainView> (this), voice, storeInSlot] (const FileChooser& fc)
        {
            if (safe == nullptr) return;
            const auto file = fc.getResult();
            if (file == File()) return;
            lastFolder = file.getParentDirectory();

            if (file.hasFileExtension ("sid"))
            {
                // a whole song: open the browser to find the sound
                const auto error = safe->sidBrowser.open (file, voice, storeInSlot, safe->programs.selectedSlot());
                if (error.isNotEmpty())
                    AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Import from .sid", error);
                return;
            }

            String info;
            const auto error = safe->proc.importInstrument (voice, file, info);
            if (error.isNotEmpty())
            {
                AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Import instrument", error);
                return;
            }
            safe->selectVoice (voice);
            safe->hint.setText (info, dontSendNotification);
            if (storeInSlot)
            {
                // from the program change list: the imported sound goes straight into the selected slot
                const int slot = safe->programs.selectedSlot();
                safe->proc.storeSlot (slot, safe->proc.lastImportedName);
                safe->proc.loadSlot (slot);
                safe->programs.refresh();
            }
        });
}

// ---------------------------------------------------------------------------
// Undo / redo and MIDI learn
// ---------------------------------------------------------------------------
void MainView::mouseDown (const MouseEvent&)
{
    proc.undoManager.beginNewTransaction();
}

bool MainView::keyPressed (const KeyPress& k)
{
    const auto mods = k.getModifiers();
    const bool cmd = mods.isCommandDown() || mods.isCtrlDown();
    if (cmd && (k.getKeyCode() == 'Z' || k.getKeyCode() == 'z'))
    {
        if (mods.isShiftDown()) proc.undoManager.redo(); else proc.undoManager.undo();
        return true;
    }
    if (cmd && (k.getKeyCode() == 'Y' || k.getKeyCode() == 'y'))
    {
        proc.undoManager.redo();
        return true;
    }
    if (k == KeyPress::escapeKey && learningParam.isNotEmpty())
    {
        proc.cancelMidiLearn();
        learningParam = {};
        hint.setText ("MIDI learn cancelled", dontSendNotification);
        return true;
    }
    return false;
}

void MainView::showKnobMenu (Knob& k)
{
    if (k.paramId.isEmpty()) return;
    const auto id = k.paramId;
    auto* prm = proc.apvts.getParameter (id);
    const String name = prm != nullptr ? prm->getName (40) : id;
    const int cc = proc.ccFor (id);

    PopupMenu m;
    m.addSectionHeader (name);
    m.addItem (1, U ("MIDI Learn\xe2\x80\xa6"));
    m.addItem (2, cc >= 0 ? "Forget MIDI CC " + String (cc) : String ("Forget MIDI"), cc >= 0);
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (&k.slider),
        [safe = Component::SafePointer<MainView> (this), id, name] (int r)
        {
            if (safe == nullptr) return;
            if (r == 1)
            {
                safe->proc.startMidiLearn (id);
                safe->learningParam = id;
                safe->hint.setText (U ("MIDI learn \xe2\x80\x93 ") + name + U (": move a knob or fader on your MIDI controller (Esc cancels)"), dontSendNotification);
                safe->grabKeyboardFocus();
            }
            else if (r == 2)
            {
                safe->proc.forgetMidi (id);
                safe->hint.setText (name + ": MIDI controller removed", dontSendNotification);
            }
        });
}
