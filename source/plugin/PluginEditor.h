// outSIDer – SID synthesizer
// Copyright (C) 2026  Frank "Xenox" Neumann / Particular Sound
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "LookAndFeel.h"
#include "PluginProcessor.h"
#include "PresetBrowser.h"
#include "ProgramList.h"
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
    std::vector<PresetEntry> presetEntries;
    juce::TextButton prevPreset, nextPreset;
    SaveIconButton savePreset;
    ListIconButton programsButton;
    SavePresetOverlay saveOverlay;
    juce::Array<juce::File> userFiles;
    static constexpr int userIdBase = 1000;
    LogoButton logo;

    // global strip
    PanelBox globalPanel;
    Caption modeCap { "Play Mode" }, chipCap { "Chip" }, clockCap { "Clock" }, tickCap { "Player" },
            hrCap { "Hard Restart" }, legatoCap { "Legato" };
    std::unique_ptr<ChoiceSegmented> modeSeg, chipSeg, clockSeg, tickSeg, hrSeg;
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
