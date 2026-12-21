// outSIDer – SID synthesizer
// Copyright (C) 2026  Frank "Xenox" Neumann / Particular Sound
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "Patch.h"
#include "Presets.h"
#include "SidEngine.h"
#include "SidPreview.h"

namespace ids
{
    // global
    inline constexpr const char* mode        = "mode";
    inline constexpr const char* link        = "link";
    inline constexpr const char* legato      = "legato";
    inline constexpr const char* arpSpeed    = "arpSpeed";
    inline constexpr const char* chip        = "chip";
    inline constexpr const char* tickMul     = "tickMul";
    inline constexpr const char* filterChar  = "filterChar";
    inline constexpr const char* cutoff      = "cutoff";
    inline constexpr const char* resonance   = "resonance";
    inline constexpr const char* lp          = "lp";
    inline constexpr const char* bp          = "bp";
    inline constexpr const char* hp          = "hp";
    inline constexpr const char* fSweep      = "fSweep";
    inline constexpr const char* volume      = "volume";
    inline constexpr const char* hardRestart = "hardRestart";
    inline constexpr const char* bendRange   = "bendRange";
    inline constexpr const char* gain        = "gain";
    inline constexpr const char* fEnvA       = "fEnvA";
    inline constexpr const char* fEnvD       = "fEnvD";
    inline constexpr const char* fEnvS       = "fEnvS";
    inline constexpr const char* fEnvR       = "fEnvR";
    inline constexpr const char* fEnvAmt     = "fEnvAmt";
    inline constexpr const char* origNoise   = "origNoise";

    // per voice – used as "v1_atk" etc.
    inline const juce::StringArray voiceParams {
        "on", "atk", "dec", "sus", "rel", "transpose", "detune", "filter",
        "pwStart", "pwMode", "pwSpeed", "pwMin", "pwMax",
        "vibDepth", "vibSpeed", "vibDelay", "glide", "seqSpeed" };

    inline juce::String v (int voice, const char* name) { return "v" + juce::String (voice + 1) + "_" + name; }
}

class OutsiderProcessor final : public juce::AudioProcessor,
                                private juce::AsyncUpdater
{
public:
    OutsiderProcessor();
    ~OutsiderProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "outSIDer"; }
    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }

    // factory bank: Frank's Init first, then by category the built-in classics and the
    // embedded .outsider presets (resources/presets)
    struct FactoryEntry { juce::String name, category; int code = -1; juce::String xml; };
    static const std::vector<FactoryEntry>& factoryList();
    juce::String factoryCategory (int index) const;

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // ---- used by the editor
    juce::UndoManager undoManager;                // knobs (via the value tree) and sequencer edits
    // after a preset / state load: forget the history once the parameter values reached the tree
    void clearUndoSoon() { undoClear.startTimer (300); }
    juce::AudioProcessorValueTreeState apvts;
    std::array<bk::Sequence, bk::kNumVoices> sequences;

    int  stepOf (int voice) const  { return engine.currentStep (voice); }
    bool gateOf (int voice) const  { return engine.voiceGate (voice); }

    void loadPatch (const bk::Patch& p);          // sets all parameters (message thread)
    bk::Patch currentPatch() const;               // reads all parameters
    bk::Patch patchFromState (const juce::ValueTree& state) const;

    // ---- program change list: MIDI Program Change 1-32 switches all voices to the sound in slot n.
    // The list belongs to the project (saved with the plugin state, not with presets).
    static constexpr int kNumSlots = 32;
    bool  isSlotUsed (int slot) const;
    juce::String slotName (int slot) const;
    void renameSlot (int slot, const juce::String& name);
    void  storeSlot (int slot, const juce::String& name);  // current sound -> slot
    void  clearSlot (int slot);
    bool  loadSlot (int slot);                              // slot -> editor, like loading a preset
    juce::String currentSoundName() const;                  // name shown in the header
    std::atomic<int> slotListGeneration { 0 };              // list changed (edit or program change)
    std::atomic<int> activeSlot { -1 };                     // slot of the last program change / load
    std::atomic<bool> programChangeOn { true };             // off: MIDI program changes are ignored (saved with the project)
    juce::String lastImportedName;                          // name of the last imported tracker instrument
    // the last output samples for the header oscilloscope (message thread); returns how many were copied
    int readScope (float* dest, int maxSamples) const;

    // ---- MIDI learn: CC number -> parameter (saved with the project)
    void startMidiLearn (const juce::String& paramId);
    void cancelMidiLearn()                         { learnTarget = -1; }
    void forgetMidi (const juce::String& paramId);
    int  ccFor (const juce::String& paramId) const;  // -1 = none
    bool isLearning (const juce::String& paramId) const;
    std::atomic<int> midiMapGeneration { 0 };

    void flushProgramChange() { handleUpdateNowIfNeeded(); }  // message thread: apply a pending program change now (tests)

    // ---- instrument import (GoatTracker .ins, SID-Wizard .swi) into one voice
    // returns an empty string on success, otherwise the reason; info describes what was imported
    juce::String importInstrument (int voice, const juce::File& file, juce::String& info);
    // puts an imported instrument into a voice (also used by the .sid import browser)
    void applyImported (int voice, const bk::ImportedInstrument& imp, const juce::String& fallbackName,
                        juce::String& info, int tickMul = 0);

    bk::SidPreview sidPreview;                              // song player of the .sid import browser

    // ---- user presets
    static juce::File userPresetFolder();
    static juce::File userPresetFile (const juce::String& name);
    juce::Array<juce::File> getUserPresets() const;
    bool saveUserPreset (const juce::String& name, const juce::String& category);
    bool applyPresetXml (const juce::XmlElement&);   // a preset file's content (keeps "Original noise")
    bool deleteUserPreset (const juce::File&);
    static juce::String readPresetCategory (const juce::File&);
    juce::String currentCategory() const;
    bool loadUserPreset (const juce::File&);
    juce::String currentUserPreset;              // empty = a factory preset is active
    std::atomic<int> presetListGeneration { 0 };

    // incremented whenever sequences are replaced from outside the grid (preset / state load)
    std::atomic<int> sequenceGeneration { 0 };

    float uiScale = 0.85f;   // editor size, saved with the state
    bool  hexView = false;   // sequencer shows the control byte in hex, saved with the state

    // MIDI from the on-screen keyboard
    juce::MidiKeyboardState keyboardState;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    juce::ValueTree createState();
    bool applyState (juce::ValueTree);

    // program change list
    struct SlotSound
    {
        bool used = false;
        bk::Patch patch;
        std::array<bk::Sequence, bk::kNumVoices> seq;
    };
    std::unique_ptr<std::array<SlotSound, kNumSlots>> slotSounds { std::make_unique<std::array<SlotSound, kNumSlots>>() };
    std::array<juce::ValueTree, kNumSlots> slotStates;     // message thread only
    std::array<juce::String, kNumSlots> slotNames;
    juce::SpinLock slotLock;
    void rebuildSlotSound (int slot);
    void applyProgramChange (int slot);                     // audio thread
    void handleAsyncUpdate() override;                      // pushes the new sound into the parameters
    bk::Patch overridePatch;                                // audio thread: used until the parameters caught up
    std::atomic<bool> programOverride { false };
    std::atomic<int>  programGen { 0 }, pendingSlot { -1 };
    juce::String slotSoundName;                             // name of a sound loaded from a slot
    juce::ValueTree slotsToTree() const;
    void slotsFromTree (const juce::ValueTree&);

    struct UndoClear final : juce::Timer
    {
        explicit UndoClear (juce::UndoManager& u) : um (u) {}
        void timerCallback() override { stopTimer(); um.clearUndoHistory(); }
        juce::UndoManager& um;
    } undoClear { undoManager };

    std::array<std::atomic<int>, 128> ccParam;      // parameter index per CC, -1 = none
    std::atomic<int> learnTarget { -1 };            // parameter index waiting for a CC
    int paramIndexOf (const juce::String& paramId) const;
    juce::String midiMapToString() const;
    void midiMapFromString (const juce::String&);

    static constexpr int kScopeSize = 4096;               // power of two
    std::array<float, kScopeSize> scopeRing {};
    std::atomic<int> scopeWrite { 0 };

    bk::SidEngine engine;
    int currentProgram = 0;
    std::atomic<bool> resetRequested { false };

    // cached raw parameter pointers
    struct VoiceParams { std::array<std::atomic<float>*, 18> p {}; };
    std::array<VoiceParams, bk::kNumVoices> vp;
    std::atomic<float>* gp[23] {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OutsiderProcessor)
};
