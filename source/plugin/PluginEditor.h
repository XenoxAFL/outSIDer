// outSIDer – SID synthesizer
// Copyright (C) 2026  Frank "Xenox" Neumann / Particular Sound
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "LookAndFeel.h"
#include "PluginProcessor.h"
#include "PresetBrowser.h"
#include "ProgramList.h"
#include "SidBrowser.h"
#include "VoiceSequencer.h"
#include "Widgets.h"

// Everything lives in this component at a fixed design size; the editor scales it.
class MainView final : public juce::Component, private juce::Timer
{
public:
    static constexpr int designW = 1200, designH = 940;

    explicit MainView (OutsiderProcessor&);
    ~MainView() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void mouseDown (const juce::MouseEvent&) override;   // every click starts a new undo step
    void mouseMove (const juce::MouseEvent&) override;   // a dimmed sequencer lights up under the mouse
    void mouseExit (const juce::MouseEvent&) override;
    void updateSequencerFocus (juce::Point<int> mouse = { -1, -1 });
    bool keyPressed (const juce::KeyPress&) override;    // Cmd/Ctrl+Z, Shift+Cmd/Ctrl+Z, Ctrl+Y
    void showKnobMenu (Knob&);                            // right-click on a knob: MIDI learn
    int seenMidiMap = -1;
    juce::String learningParam;
public:
    void selectVoice (int v);
    int  editVoice() const;
    bool isLinked() const;
    void bindVoiceControls();
    void rebuildPresetList();
    int  currentPresetId() const;
    void selectPresetId (int id);
    void stepPreset (int delta);
    void importInstrument (int voice, bool storeInSlot = false);
    std::unique_ptr<juce::FileChooser> importChooser;

    OutsiderProcessor& proc;

    // header
    PresetNameButton presetButton;
    PresetBrowser browser;
    ProgramList programs { proc };
    SidBrowser sidBrowser { proc };
    std::vector<PresetEntry> presetEntries;
    juce::TextButton prevPreset, nextPreset;
    SaveIconButton savePreset;
    ListIconButton programsButton;
    const bool scopeDemo = juce::SystemStats::getEnvironmentVariable ("OUTSIDER_SCOPE_DEMO", {}).isNotEmpty();
    Scope scope { [this] (float* d, int n)
    {
        if (scopeDemo)   // screenshots without an audio device: a pulse wave with some filter ringing
        {
            for (int i = 0; i < n; ++i)
            {
                const float ph = std::fmod ((float) i / 96.0f, 1.0f);
                const float sq = ph < 0.35f ? 0.7f : -0.7f;
                d[i] = sq + 0.25f * std::sin ((float) i * 0.45f) * std::exp (-std::fmod ((float) i, 33.6f) / 12.0f);
            }
            return n;
        }
        return proc.readScope (d, n);
    } };
    bool showBlocks = true;    // C64 colour block strip under the header
    SavePresetOverlay saveOverlay;
    juce::Array<juce::File> userFiles;
    static constexpr int userIdBase = 1000;
    LogoButton logo;

    // global strip
    PanelBox globalPanel;
    Caption modeCap { "Play Mode" }, chipCap { "Chip" }, tickCap { "Player" },
            hrCap { "Hard Restart" }, legatoCap { "Legato" };
    std::unique_ptr<ChoiceSegmented> modeSeg, chipSeg, tickSeg, hrSeg;
    juce::ToggleButton legatoSwitch;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> legatoAtt;

    // voice panel
    PanelBox voicePanel;
    Caption voiceCap { "Voice", juce::Justification::centredLeft };
    Segmented voiceSel { { "1", "2", "3" } };
    juce::ToggleButton linkSwitch, filterSwitch;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> linkAtt, filterAtt;
    Caption envCap, pitchCap, pulseCap, vibCap;
    Knob atk { "Attack" }, dec { "Decay" }, sus { "Sustain" }, rel { "Release" };
    Knob transpose { "Transp." }, detune { "Detune" }, glide { "Glide" };
    Knob pwStart { "Width" }, pwSpeed { "Speed" }, pwMin { "Min" }, pwMax { "Max" };
    Knob vibDepth { "Depth" }, vibSpeed { "Speed" }, vibDelay { "Delay" };
    std::unique_ptr<ChoiceSegmented> pwModeSeg;

    // filter / global panel
    PanelBox soundPanel;
    Caption filterCap { "Filter", juce::Justification::centredLeft }, outCap { "Global", juce::Justification::centredLeft };
    std::unique_ptr<BoolSegmented> filterModes;
    Knob cutoff { "Cutoff" }, resonance { "Resonance" }, sweep { "Sweep" }, character { "Character" };
    Caption filterEnvCap;
    Knob fEnvA { "Attack" }, fEnvD { "Decay" }, fEnvS { "Sustain" }, fEnvR { "Release" }, fEnvAmt { "Amount" };
    PanelBox outPanel;
    juce::ToggleButton noiseSwitch;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> noiseAtt;
    Knob volume { "Volume" }, gain { "Output" }, arpSpeed { "Arp Speed" }, bend { "Bend" };

    // sequencer
    PanelBox seqPanel;
    std::unique_ptr<VoiceSequencer> sequencers[3];
    // frame around the selected voice's sequencer: its own layer right above the sequencers,
    // so the browser, save and program windows cover it
    struct FocusFrame final : public juce::Component
    {
        FocusFrame() { setInterceptsMouseClicks (false, false); }
        void paint (juce::Graphics& g) override
        {
            g.setColour (colours::accent.withAlpha (0.3f));     // a quiet hint, the dimming does the rest
            g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (1.0f), 10.0f, 1.0f);
        }
    } focusFrame;
    juce::Label hint;
    juce::ToggleButton hexSwitch;

    CreditsOverlay credits;

    int selectedVoice = 0, boundVoice = -1, seenGeneration = -1, seenPresetId = -1, seenPresetList = -1;
    bool seenLink = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainView)
};

class OutsiderEditor final : public juce::AudioProcessorEditor
{
public:
    explicit OutsiderEditor (OutsiderProcessor&);
    ~OutsiderEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    OutsiderProcessor& proc;
    SidManiaLookAndFeel lnf;
    juce::TooltipWindow tooltips { nullptr, 700 };
    MainView view;
    juce::ComponentBoundsConstrainer constrainer;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OutsiderEditor)
};
