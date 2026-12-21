// outSIDer – SID synthesizer
// Copyright (C) 2026  Frank "Xenox" Neumann / Particular Sound
// SPDX-License-Identifier: GPL-3.0-or-later

#include "PluginProcessor.h"
#include "BinaryData.h"
#include "PluginEditor.h"
#include "Importer.h"
#include <map>

using namespace juce;

namespace
{
    const char* globalIds[23] = {
        ids::mode, ids::link, ids::legato, ids::arpSpeed, ids::chip, ids::tickMul,
        ids::filterChar, ids::cutoff, ids::resonance, ids::lp, ids::bp, ids::hp, ids::fSweep,
        ids::volume, ids::hardRestart, ids::bendRange, ids::gain,
        ids::fEnvA, ids::fEnvD, ids::fEnvS, ids::fEnvR, ids::fEnvAmt, ids::origNoise };

    enum G { gMode, gLink, gLegato, gArp, gChip, gTick, gFChar, gCut, gRes, gLp, gBp, gHp,
             gSweep, gVol, gHR, gBend, gGain, gEnvA, gEnvD, gEnvS, gEnvR, gEnvAmt, gOrigNoise };
    enum V { vOn, vAtk, vDec, vSus, vRel, vTrans, vDetune, vFilter, vPwStart, vPwMode, vPwSpeed,
             vPwMin, vPwMax, vVibDepth, vVibSpeed, vVibDelay, vGlide, vSeqSpeed };

    const int attackMs[16]  = { 2, 8, 16, 24, 38, 56, 68, 80, 100, 250, 500, 800, 1000, 3000, 5000, 8000 };

    String msText (int ms)
    {
        return ms >= 1000 ? String (ms / 1000.0f, 1) + " s" : String (ms) + " ms";
    }

    // ---- text entry: understands what the knob displays ("120 ms", "1.5 s", "+12", "50 %", "Off")

    // first number in the text; accepts a leading + and a decimal comma
    double parseNumber (const String& text, double fallback = 0.0)
    {
        auto t = text.trim().replaceCharacter (',', '.');
        int i = 0;
        while (i < t.length() && ! (CharacterFunctions::isDigit (t[i]) || t[i] == '-' || t[i] == '+' || t[i] == '.')) ++i;
        if (i >= t.length()) return fallback;
        const bool neg = t[i] == '-';
        if (t[i] == '-' || t[i] == '+') ++i;
        const auto num = t.substring (i).initialSectionContainingOnly ("0123456789.");
        if (num.isEmpty()) return fallback;
        return neg ? -num.getDoubleValue() : num.getDoubleValue();
    }

    // "120", "120 ms", "1.5 s" -> nearest SID envelope step (decay/release take 3x the attack time)
    std::function<int (const String&)> envStepFromText (int multiplier)
    {
        return [multiplier] (const String& text)
        {
            double ms = parseNumber (text, -1.0);
            const auto lower = text.toLowerCase();
            if (lower.contains ("s") && ! lower.contains ("ms")) ms *= 1000.0;
            if (ms <= 0.0) return 0;
            int best = 0;
            double bestDist = 1e9;
            for (int i = 0; i < 16; ++i)
            {
                const double d = std::abs (std::log (ms / (attackMs[i] * multiplier)));
                if (d < bestDist) { bestDist = d; best = i; }
            }
            return best;
        };
    }

    int percentToPw (const String& text)
    {
        return jlimit (0, 4095, roundToInt (parseNumber (text) * 4096.0 / 100.0));
    }

    std::unique_ptr<AudioParameterInt> intP (const String& id, const String& name, int lo, int hi, int def,
                                             std::function<String (int, int)> toText = nullptr,
                                             std::function<int (const String&)> fromText = nullptr)
    {
        auto attr = AudioParameterIntAttributes();
        if (toText) attr = attr.withStringFromValueFunction (toText);
        attr = attr.withValueFromStringFunction ([fromText, lo, hi] (const String& t)
        {
            if (fromText) return jlimit (lo, hi, fromText (t));
            const auto lower = t.trim().toLowerCase();
            if (lower == "off") return jlimit (lo, hi, 0);
            return jlimit (lo, hi, roundToInt (parseNumber (t)));
        });
        return std::make_unique<AudioParameterInt> (ParameterID { id, 1 }, name, lo, hi, def, attr);
    }

    std::unique_ptr<AudioParameterBool> boolP (const String& id, const String& name, bool def)
    {
        return std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, name, def);
    }

    std::unique_ptr<AudioParameterChoice> choiceP (const String& id, const String& name, StringArray c, int def)
    {
        return std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, c, def);
    }

    std::unique_ptr<AudioParameterFloat> floatP (const String& id, const String& name, float lo, float hi,
                                                 float def, const String& unit, int decimals = 0)
    {
        return std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (lo, hi), def,
            AudioParameterFloatAttributes().withLabel (unit)
                .withStringFromValueFunction ([decimals] (float v, int) { return String (v, decimals); })
                .withValueFromStringFunction ([lo, hi] (const String& t) { return jlimit (lo, hi, (float) parseNumber (t)); }));
    }
}

AudioProcessorValueTreeState::ParameterLayout OutsiderProcessor::createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout layout;

    // all parameters by id; the groups below decide the order hosts see
    std::map<String, std::unique_ptr<RangedAudioParameter>> all;
    StringArray globalOrder;
    std::array<StringArray, bk::kNumVoices> voiceOrder;
    auto put = [&all] (std::unique_ptr<RangedAudioParameter> prm, StringArray& order)
    {
        order.add (prm->getParameterID());
        all[prm->getParameterID()] = std::move (prm);
    };
    put (choiceP (ids::mode, "Play Mode", { "Poly", "Mono", "Arp" }, 1), globalOrder);
    put (boolP   (ids::link, "Link Voices", false), globalOrder);
    put (boolP   (ids::legato, "Legato", false), globalOrder);
    put (intP    (ids::arpSpeed, "Arp Speed", 1, 16, 2, [] (int v, int) { return String (v) + " Ticks"; }), globalOrder);
    put (choiceP (ids::chip, "Chip", { "6581", "8580" }, 0), globalOrder);
    put (choiceP (ids::tickMul, "Player Speed", { "1x", "2x", "3x", "4x", "Host" }, 0), globalOrder);
    put (floatP  (ids::filterChar, "Filter Character", 0.0f, 1.0f, 0.5f, "", 2), globalOrder);
    put (intP    (ids::cutoff, "Cutoff", 0, 2047, 1024), globalOrder);
    put (intP    (ids::resonance, "Resonance", 0, 15, 8), globalOrder);
    put (boolP   (ids::lp, "Lowpass", true), globalOrder);
    put (boolP   (ids::bp, "Bandpass", false), globalOrder);
    put (boolP   (ids::hp, "Highpass", false), globalOrder);
    put (intP    (ids::fSweep, "Filter Sweep", -64, 64, 0, [] (int v, int) { return (v > 0 ? "+" : "") + String (v) + "/Tick"; }), globalOrder);
    put (intP    (ids::volume, "Volume", 0, 15, 15), globalOrder);
    put (choiceP (ids::hardRestart, "Hard Restart", { "Off", "Short", "Long", "2 Frames" }, 1), globalOrder);
    put (intP    (ids::bendRange, "Pitch Bend Range", 1, 24, 2, [] (int v, int) { return String (v) + " st"; }), globalOrder);
    put (floatP  (ids::gain, "Output", -24.0f, 12.0f, 0.0f, "dB", 1), globalOrder);
    put (intP    (ids::fEnvA, "Filter Env Attack", 0, 15, 0,  [] (int x, int) { return msText (attackMs[x & 15]); }, envStepFromText (1)), globalOrder);
    put (intP    (ids::fEnvD, "Filter Env Decay", 0, 15, 8,   [] (int x, int) { return msText (attackMs[x & 15] * 3); }, envStepFromText (3)), globalOrder);
    put (intP    (ids::fEnvS, "Filter Env Sustain", 0, 15, 0), globalOrder);
    put (intP    (ids::fEnvR, "Filter Env Release", 0, 15, 4, [] (int x, int) { return msText (attackMs[x & 15] * 3); }, envStepFromText (3)), globalOrder);
    put (boolP   (ids::origNoise, "Original SID Noise", false), globalOrder);
    put (intP    (ids::fEnvAmt, "Filter Env Amount", -2047, 2047, 0, [] (int x, int) { return (x > 0 ? "+" : "") + String (x); }), globalOrder);

    for (int v = 0; v < bk::kNumVoices; ++v)
    {
        const String n = "V" + String (v + 1) + " ";
        put (boolP (ids::v (v, "on"), n + "On", v == 0), voiceOrder[(size_t) v]);
        put (intP  (ids::v (v, "atk"), n + "Attack", 0, 15, 0,  [] (int x, int) { return msText (attackMs[x & 15]); }, envStepFromText (1)), voiceOrder[(size_t) v]);
        put (intP  (ids::v (v, "dec"), n + "Decay", 0, 15, 9,   [] (int x, int) { return msText (attackMs[x & 15] * 3); }, envStepFromText (3)), voiceOrder[(size_t) v]);
        put (intP  (ids::v (v, "sus"), n + "Sustain", 0, 15, 10), voiceOrder[(size_t) v]);
        put (intP  (ids::v (v, "rel"), n + "Release", 0, 15, 4, [] (int x, int) { return msText (attackMs[x & 15] * 3); }, envStepFromText (3)), voiceOrder[(size_t) v]);
        put (intP  (ids::v (v, "transpose"), n + "Transpose", -36, 36, 0, [] (int x, int) { return (x > 0 ? "+" : "") + String (x); }), voiceOrder[(size_t) v]);
        put (floatP (ids::v (v, "detune"), n + "Detune", -100.0f, 100.0f, 0.0f, "ct"), voiceOrder[(size_t) v]);
        put (boolP (ids::v (v, "filter"), n + "Filter", false), voiceOrder[(size_t) v]);
        put (intP  (ids::v (v, "pwStart"), n + "Pulse Width", 0, 4095, 2048, [] (int x, int) { return String (x * 100.0f / 4096.0f, 1) + " %"; }, percentToPw), voiceOrder[(size_t) v]);
        put (choiceP (ids::v (v, "pwMode"), n + "PW Mode", { "Static", "Ping-Pong", "Rising" }, 0), voiceOrder[(size_t) v]);
        put (intP  (ids::v (v, "pwSpeed"), n + "PW Speed", 0, 255, 32), voiceOrder[(size_t) v]);
        put (intP  (ids::v (v, "pwMin"), n + "PW Min", 0, 4095, 512,  [] (int x, int) { return String (x * 100.0f / 4096.0f, 1) + " %"; }, percentToPw), voiceOrder[(size_t) v]);
        put (intP  (ids::v (v, "pwMax"), n + "PW Max", 0, 4095, 3584, [] (int x, int) { return String (x * 100.0f / 4096.0f, 1) + " %"; }, percentToPw), voiceOrder[(size_t) v]);
        put (floatP (ids::v (v, "vibDepth"), n + "Vibrato Depth", 0.0f, 100.0f, 0.0f, "ct"), voiceOrder[(size_t) v]);
        put (intP  (ids::v (v, "vibSpeed"), n + "Vibrato Speed", 2, 64, 8, [] (int x, int) { return String (x) + " Ticks"; }), voiceOrder[(size_t) v]);
        put (intP  (ids::v (v, "vibDelay"), n + "Vibrato Delay", 0, 100, 10, [] (int x, int) { return String (x) + " Ticks"; }), voiceOrder[(size_t) v]);
        put (intP  (ids::v (v, "glide"), n + "Glide", 0, 64, 0, [] (int x, int) { return x == 0 ? String ("Off") : String (x) + " Ticks"; }), voiceOrder[(size_t) v]);
        put (intP  (ids::v (v, "seqSpeed"), n + "Seq Speed", 1, 16, 1, [] (int x, int) { return String (x) + " Tick" + (x > 1 ? "s" : ""); }), voiceOrder[(size_t) v]);
    }

    // The first eight parameters are the main sound controls. Hosts that show
    // "the first page" of a plug-in (e.g. the Maschine+ panel) get these on their knobs.
    const StringArray mainIds { ids::cutoff, ids::resonance, ids::v (0, "atk"), ids::v (0, "dec"),
                                ids::v (0, "sus"), ids::v (0, "rel"), ids::v (0, "pwStart"), ids::volume };
    auto take = [&all] (const String& id) { auto prm = std::move (all[id]); all.erase (id); return prm; };

    auto mainGroup = std::make_unique<AudioProcessorParameterGroup> ("main", "Main", "|");
    for (const auto& id : mainIds) mainGroup->addChild (take (id));
    layout.add (std::move (mainGroup));

    auto group = std::make_unique<AudioProcessorParameterGroup> ("global", "Global", "|");
    for (const auto& id : globalOrder) if (all.count (id) != 0) group->addChild (take (id));
    layout.add (std::move (group));

    for (int v = 0; v < bk::kNumVoices; ++v)
    {
        auto g = std::make_unique<AudioProcessorParameterGroup> ("voice" + String (v + 1), "Voice " + String (v + 1), "|");
        for (const auto& id : voiceOrder[(size_t) v]) if (all.count (id) != 0) g->addChild (take (id));
        layout.add (std::move (g));
    }
    jassert (all.empty());
    return layout;
}

OutsiderProcessor::OutsiderProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, &undoManager, "OUTSIDER", createLayout())
{
    for (auto& c : ccParam) c = -1;
    for (int i = 0; i < 23; ++i)
        gp[i] = apvts.getRawParameterValue (globalIds[i]);

    for (int v = 0; v < bk::kNumVoices; ++v)
        for (int i = 0; i < ids::voiceParams.size(); ++i)
            vp[(size_t) v].p[(size_t) i] = apvts.getRawParameterValue (ids::v (v, ids::voiceParams[i].toRawUTF8()));

    engine.setSequences (&sequences);
    setCurrentProgram (0);
}

bool OutsiderProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    return out == AudioChannelSet::mono() || out == AudioChannelSet::stereo();
}

// ---------------------------------------------------------------------------

namespace
{
    // raw parameter values in the order of globalIds / ids::voiceParams
    struct RawValues { float g[23] {}; float v[bk::kNumVoices][18] {}; };

    bk::Patch patchFromRaw (const RawValues& r)
    {
    auto i = [] (float x) { return (int) std::lround (x); };
    auto f = [] (float x) { return x; };
    auto b = [] (float x) { return x > 0.5f; };
    const float* gp = r.g;

    bk::Patch p;
    auto& g = p.global;
    g.mode        = (bk::PlayMode) i (gp[gMode]);
    g.linkVoices  = b (gp[gLink]);
    g.legato      = b (gp[gLegato]);
    g.arpSpeed    = i (gp[gArp]);
    g.is6581      = i (gp[gChip]) == 0;
    g.ntsc        = false;   // always PAL (the PAL/NTSC switch was removed in 0.8.0)
    g.tickMul     = i (gp[gTick]) + 1;
    g.filterChar  = f (gp[gFChar]);
    g.cutoff      = i (gp[gCut]);
    g.resonance   = i (gp[gRes]);
    g.lp          = b (gp[gLp]);
    g.bp          = b (gp[gBp]);
    g.hp          = b (gp[gHp]);
    g.filterSweep = i (gp[gSweep]);
    g.volume      = i (gp[gVol]);
    g.hardRestart = (bk::HardRestart) i (gp[gHR]);
    g.bendRange   = i (gp[gBend]);
    g.outputGainDb = f (gp[gGain]);
    g.fEnvAttack  = i (gp[gEnvA]);
    g.fEnvDecay   = i (gp[gEnvD]);
    g.fEnvSustain = i (gp[gEnvS]);
    g.fEnvRelease = i (gp[gEnvR]);
    g.fEnvAmount  = i (gp[gEnvAmt]);
    g.origNoise   = b (gp[gOrigNoise]);

    for (int v = 0; v < bk::kNumVoices; ++v)
    {
        const float* q = r.v[v];
        auto& in = p.inst[(size_t) v];
        in.enabled   = b (q[vOn]);
        in.attack    = i (q[vAtk]);
        in.decay     = i (q[vDec]);
        in.sustain   = i (q[vSus]);
        in.release   = i (q[vRel]);
        in.transpose = i (q[vTrans]);
        in.detune    = f (q[vDetune]);
        in.filter    = b (q[vFilter]);
        in.pwStart   = i (q[vPwStart]);
        in.pwMode    = (bk::PulseMode) i (q[vPwMode]);
        in.pwSpeed   = i (q[vPwSpeed]);
        in.pwMin     = i (q[vPwMin]);
        in.pwMax     = i (q[vPwMax]);
        in.vibDepth  = f (q[vVibDepth]);
        in.vibSpeed  = i (q[vVibSpeed]);
        in.vibDelay  = i (q[vVibDelay]);
        in.glide     = i (q[vGlide]);
        in.seqSpeed  = i (q[vSeqSpeed]);
    }
    return p;
    }
} // namespace

bk::Patch OutsiderProcessor::currentPatch() const
{
    RawValues r;
    for (int k = 0; k < 23; ++k) r.g[k] = gp[k]->load (std::memory_order_relaxed);
    for (int v = 0; v < bk::kNumVoices; ++v)
        for (int k = 0; k < 18; ++k) r.v[v][k] = vp[(size_t) v].p[(size_t) k]->load (std::memory_order_relaxed);
    return patchFromRaw (r);
}

// Patch stored in a state tree (project, preset, program slot); missing parameters use their default
bk::Patch OutsiderProcessor::patchFromState (const ValueTree& state) const
{
    auto value = [this, &state] (const String& id) -> float
    {
        const auto t = state.getChildWithProperty ("id", id);
        if (t.isValid()) return (float) (double) t.getProperty ("value");
        if (auto* rp = dynamic_cast<RangedAudioParameter*> (apvts.getParameter (id)))
            return rp->convertFrom0to1 (rp->getDefaultValue());
        return 0.0f;
    };
    RawValues r;
    for (int k = 0; k < 23; ++k) r.g[k] = value (globalIds[k]);
    for (int v = 0; v < bk::kNumVoices; ++v)
        for (int k = 0; k < 18; ++k) r.v[v][k] = value (ids::v (v, ids::voiceParams[k].toRawUTF8()));
    return patchFromRaw (r);
}

void OutsiderProcessor::loadPatch (const bk::Patch& p)
{
    auto set = [this] (const String& id, float value)
    {
        if (auto* param = apvts.getParameter (id))
            param->setValueNotifyingHost (param->convertTo0to1 (value));
    };
    auto bf = [] (bool x) { return x ? 1.0f : 0.0f; };

    const auto& g = p.global;
    set (ids::mode, (float) (int) g.mode);
    set (ids::link, bf (g.linkVoices));
    set (ids::legato, bf (g.legato));
    set (ids::arpSpeed, (float) g.arpSpeed);
    set (ids::chip, g.is6581 ? 0.0f : 1.0f);
    set (ids::tickMul, (float) (g.tickMul - 1));
    set (ids::filterChar, g.filterChar);
    set (ids::cutoff, (float) g.cutoff);
    set (ids::resonance, (float) g.resonance);
    set (ids::lp, bf (g.lp));
    set (ids::bp, bf (g.bp));
    set (ids::hp, bf (g.hp));
    set (ids::fSweep, (float) g.filterSweep);
    set (ids::volume, (float) g.volume);
    set (ids::hardRestart, (float) (int) g.hardRestart);
    set (ids::bendRange, (float) g.bendRange);
    set (ids::gain, g.outputGainDb);
    set (ids::fEnvA, (float) g.fEnvAttack);
    set (ids::fEnvD, (float) g.fEnvDecay);
    set (ids::fEnvS, (float) g.fEnvSustain);
    set (ids::fEnvR, (float) g.fEnvRelease);
    set (ids::fEnvAmt, (float) g.fEnvAmount);

    for (int v = 0; v < bk::kNumVoices; ++v)
    {
        const auto& in = p.inst[(size_t) v];
        set (ids::v (v, "on"), bf (in.enabled));
        set (ids::v (v, "atk"), (float) in.attack);
        set (ids::v (v, "dec"), (float) in.decay);
        set (ids::v (v, "sus"), (float) in.sustain);
        set (ids::v (v, "rel"), (float) in.release);
        set (ids::v (v, "transpose"), (float) in.transpose);
        set (ids::v (v, "detune"), in.detune);
        set (ids::v (v, "filter"), bf (in.filter));
        set (ids::v (v, "pwStart"), (float) in.pwStart);
        set (ids::v (v, "pwMode"), (float) (int) in.pwMode);
        set (ids::v (v, "pwSpeed"), (float) in.pwSpeed);
        set (ids::v (v, "pwMin"), (float) in.pwMin);
        set (ids::v (v, "pwMax"), (float) in.pwMax);
        set (ids::v (v, "vibDepth"), in.vibDepth);
        set (ids::v (v, "vibSpeed"), (float) in.vibSpeed);
        set (ids::v (v, "vibDelay"), (float) in.vibDelay);
        set (ids::v (v, "glide"), (float) in.glide);
        set (ids::v (v, "seqSpeed"), (float) in.seqSpeed);
    }
    clearUndoSoon();
}

// ---------------------------------------------------------------------------
// Programs = factory presets
// ---------------------------------------------------------------------------

const std::vector<OutsiderProcessor::FactoryEntry>& OutsiderProcessor::factoryList()
{
    static const std::vector<FactoryEntry> list = []
    {
        std::vector<FactoryEntry> embedded;
        FactoryEntry init;
        for (int i = 0; i < BinaryData::namedResourceListSize; ++i)
        {
            const String file (BinaryData::originalFilenames[i]);
            if (! file.endsWithIgnoreCase (".outsider")) continue;
            int size = 0;
            const char* data = BinaryData::getNamedResource (BinaryData::namedResourceList[i], size);
            if (data == nullptr || size <= 0) continue;
            FactoryEntry e;
            e.name = file.upToLastOccurrenceOf (".", false, false);
            e.xml  = String::fromUTF8 (data, size);
            if (auto xml = XmlDocument::parse (e.xml))
                e.category = xml->getStringAttribute ("category", "Other");
            else
                continue;
            if (e.name.equalsIgnoreCase ("Init")) { e.name = "Init"; init = e; }
            else embedded.push_back (e);
        }
        std::sort (embedded.begin(), embedded.end(), [] (const FactoryEntry& a, const FactoryEntry& b)
                   { return a.name.compareNatural (b.name) < 0; });

        std::vector<FactoryEntry> out;
        const auto& code = bk::factoryPresets();
        if (init.xml.isNotEmpty()) out.push_back (init);
        else out.push_back ({ "Init", "Other", 0, {} });
        const auto& cats = bk::presetCategories();
        auto known = [&] (const String& c) { for (auto& k : cats) if (c == String (k)) return true; return false; };
        for (const auto& cat : cats)
        {
            for (int i = 0; i < (int) code.size(); ++i)
                if (code[(size_t) i].category == cat && code[(size_t) i].name != "Init")
                    out.push_back ({ String (code[(size_t) i].name), String (cat), i, {} });
            for (const auto& e : embedded)
                if (e.category == String (cat) || (cat == "Other" && ! known (e.category)))
                    out.push_back (e);
        }
        return out;
    }();
    return list;
}

String OutsiderProcessor::factoryCategory (int index) const
{
    const auto& list = factoryList();
    return isPositiveAndBelow (index, (int) list.size()) ? list[(size_t) index].category : String ("Other");
}

int OutsiderProcessor::getNumPrograms()
{
    return (int) factoryList().size();
}

const String OutsiderProcessor::getProgramName (int index)
{
    const auto& list = factoryList();
    return isPositiveAndBelow (index, (int) list.size()) ? list[(size_t) index].name : String();
}

void OutsiderProcessor::setCurrentProgram (int index)
{
    const auto& list = factoryList();
    if (! isPositiveAndBelow (index, (int) list.size())) return;
    const auto& e = list[(size_t) index];

    if (e.code < 0)
    {
        if (auto xml = XmlDocument::parse (e.xml))
            applyPresetXml (*xml);
    }
    else
    {
        const auto& pr = bk::factoryPresets()[(size_t) e.code];
        loadPatch (pr.patch);
        for (int v = 0; v < bk::kNumVoices; ++v)
            bk::writeSequence (sequences[(size_t) v], pr.seq[(size_t) v]);
        ++sequenceGeneration;
    }
    currentProgram = index;
    currentUserPreset = {};
    slotSoundName = {};
    resetRequested = true;
}

// ---------------------------------------------------------------------------
// Audio
// ---------------------------------------------------------------------------

void OutsiderProcessor::prepareToPlay (double sampleRate, int)
{
    engine.setPatch (currentPatch());
    engine.prepare (sampleRate);
    sidPreview.prepare (sampleRate);
    keyboardState.reset();
}

void OutsiderProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    ScopedNoDenormals noDenormals;

    keyboardState.processNextMidiBuffer (midi, 0, buffer.getNumSamples(), true);

    engine.setPatch (programOverride.load() ? overridePatch : currentPatch());

    double bpm = 125.0;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto b = pos->getBpm())
                bpm = *b;
    engine.setHostTempo (bpm);

    if (resetRequested.exchange (false))
        engine.allNotesOff();

    float* out = buffer.getWritePointer (0);
    const int numSamples = buffer.getNumSamples();
    int pos = 0;

    for (const auto meta : midi)
    {
        const int at = jlimit (0, numSamples, meta.samplePosition);
        if (at > pos) { engine.render (out + pos, at - pos); pos = at; }

        const auto m = meta.getMessage();
        if (m.isNoteOn())                          engine.noteOn (m.getNoteNumber(), m.getVelocity());
        else if (m.isNoteOff())                    engine.noteOff (m.getNoteNumber());
        else if (m.isPitchWheel())                 engine.pitchBend (m.getPitchWheelValue());
        else if (m.isControllerOfType (1))         engine.modWheel (m.getControllerValue());
        else if (m.isAllNotesOff() || m.isAllSoundOff()) engine.allNotesOff();
        else if (m.isProgramChange())              applyProgramChange (m.getProgramChangeNumber());

        // MIDI learn and learned controllers (CC 120+ are channel mode messages)
        if (m.isController() && m.getControllerNumber() < 120)
        {
            const int cc = m.getControllerNumber();
            if (const int target = learnTarget.exchange (-1); target >= 0)
            {
                for (auto& c : ccParam)
                    if (c.load() == target) c = -1;
                ccParam[(size_t) cc] = target;
                ++midiMapGeneration;
            }
            if (const int idx = ccParam[(size_t) cc].load(); idx >= 0)
                if (auto* prm = getParameters()[idx])
                    prm->setValueNotifyingHost ((float) m.getControllerValue() / 127.0f);
        }
    }
    if (pos < numSamples)
        engine.render (out + pos, numSamples - pos);

    sidPreview.render (out, numSamples);      // song of the .sid import browser, if playing

    // oscilloscope: keep the last samples (written here, read by the editor)
    {
        int w = scopeWrite.load (std::memory_order_relaxed);
        for (int i = 0; i < numSamples; ++i)
            scopeRing[(size_t) ((w + i) & (kScopeSize - 1))] = out[i];
        scopeWrite.store ((w + numSamples) & (kScopeSize - 1), std::memory_order_release);
    }

    for (int ch = 1; ch < buffer.getNumChannels(); ++ch)
        buffer.copyFrom (ch, 0, buffer, 0, 0, numSamples);
}

int OutsiderProcessor::readScope (float* dest, int maxSamples) const
{
    const int n = jmin (maxSamples, kScopeSize / 2);
    const int end = scopeWrite.load (std::memory_order_acquire);
    for (int i = 0; i < n; ++i)
        dest[i] = scopeRing[(size_t) ((end - n + i) & (kScopeSize - 1))];
    return n;
}

// ---------------------------------------------------------------------------
// State
// ---------------------------------------------------------------------------

ValueTree OutsiderProcessor::createState()
{
    auto state = apvts.copyState();
    state.removeChild (state.getChildWithName ("SEQUENCES"), nullptr);

    ValueTree seqs ("SEQUENCES");
    for (int v = 0; v < bk::kNumVoices; ++v)
    {
        const auto& s = sequences[(size_t) v];
        ValueTree t ("SEQ");
        t.setProperty ("voice", v, nullptr);
        t.setProperty ("length", s.length.load(), nullptr);
        t.setProperty ("loop", s.loop.load(), nullptr);
        StringArray steps;
        for (int i = 0; i < bk::kMaxSteps; ++i)
            steps.add (String::toHexString ((int) s.steps[(size_t) i].load()));
        t.setProperty ("steps", steps.joinIntoString (","), nullptr);

        // pulse and filter tables, only written when used
        StringArray pws, cuts;
        bool anyPw = false, anyCut = false;
        for (int i = 0; i < bk::kMaxSteps; ++i)
        {
            pws.add (String (s.getPw (i)));      anyPw  |= s.getPw (i) >= 0;
            cuts.add (String (s.getCutoff (i))); anyCut |= s.getCutoff (i) >= 0;
        }
        if (anyPw)  t.setProperty ("pw", pws.joinIntoString (","), nullptr);
        if (anyCut) t.setProperty ("cut", cuts.joinIntoString (","), nullptr);
        seqs.appendChild (t, nullptr);
    }
    state.appendChild (seqs, nullptr);
    return state;
}

bool OutsiderProcessor::applyState (ValueTree state)
{
    if (! state.hasType (apvts.state.getType())) return false;

    if (auto seqs = state.getChildWithName ("SEQUENCES"); seqs.isValid())
    {
        for (auto t : seqs)
        {
            const int v = t.getProperty ("voice", -1);
            if (! isPositiveAndBelow (v, bk::kNumVoices)) continue;
            auto& s = sequences[(size_t) v];
            auto steps = StringArray::fromTokens (t.getProperty ("steps").toString(), ",", "");
            for (int i = 0; i < bk::kMaxSteps; ++i)
                s.steps[(size_t) i].store (i < steps.size() ? (uint32_t) steps[i].getHexValue32() : bk::Step().pack());
            auto pws  = StringArray::fromTokens (t.getProperty ("pw").toString(), ",", "");
            auto cuts = StringArray::fromTokens (t.getProperty ("cut").toString(), ",", "");
            for (int i = 0; i < bk::kMaxSteps; ++i)
            {
                s.setPw (i, i < pws.size() ? pws[i].getIntValue() : -1);
                s.setCutoff (i, i < cuts.size() ? cuts[i].getIntValue() : -1);
            }
            s.length = jlimit (1, bk::kMaxSteps, (int) t.getProperty ("length", 1));
            s.loop   = jlimit (-1, bk::kMaxSteps - 1, (int) t.getProperty ("loop", 0));
        }
        state.removeChild (seqs, nullptr);
    }
    // only parameters go into the APVTS
    for (auto* key : { "program", "uiScale", "hexView", "userPreset", "presetName", "category" })
        state.removeProperty (key, nullptr);
    // older presets/projects lack newer parameters: give those their default
    for (auto* param : getParameters())
        if (auto* rp = dynamic_cast<RangedAudioParameter*> (param))
            if (! state.getChildWithProperty ("id", rp->getParameterID()).isValid())
            {
                ValueTree pt ("PARAM");
                pt.setProperty ("id", rp->getParameterID(), nullptr);
                pt.setProperty ("value", rp->convertFrom0to1 (rp->getDefaultValue()), nullptr);
                state.appendChild (pt, nullptr);
            }
    apvts.replaceState (state);
    ++sequenceGeneration;
    resetRequested = true;
    clearUndoSoon();
    return true;
}

void OutsiderProcessor::getStateInformation (MemoryBlock& destData)
{
    auto state = createState();
    state.setProperty ("program", currentProgram, nullptr);
    state.setProperty ("userPreset", currentUserPreset, nullptr);
    state.setProperty ("uiScale", uiScale, nullptr);
    state.setProperty ("hexView", hexView, nullptr);
    state.setProperty ("slotSound", slotSoundName, nullptr);
    state.setProperty ("pcOn", programChangeOn.load(), nullptr);
    state.setProperty ("midiMap", midiMapToString(), nullptr);
    state.appendChild (slotsToTree(), nullptr);

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void OutsiderProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr) return;

    auto state = ValueTree::fromXml (*xml);
    if (! state.hasType (apvts.state.getType())) return;

    currentProgram    = state.getProperty ("program", 0);
    currentUserPreset = state.getProperty ("userPreset", String()).toString();
    uiScale = (float) (double) state.getProperty ("uiScale", 0.85);
    hexView = (bool) state.getProperty ("hexView", false);
    slotSoundName = state.getProperty ("slotSound", String()).toString();
    state.removeProperty ("slotSound", nullptr);
    programChangeOn = (bool) state.getProperty ("pcOn", true);
    state.removeProperty ("pcOn", nullptr);
    midiMapFromString (state.getProperty ("midiMap", String()).toString());
    state.removeProperty ("midiMap", nullptr);
    if (auto slots = state.getChildWithName ("PROGRAMS"); slots.isValid())
    {
        slotsFromTree (slots);
        state.removeChild (slots, nullptr);
    }
    else
        slotsFromTree ({});
    applyState (state);
}

// ---------------------------------------------------------------------------
// User presets: one XML file per preset in
// ~/Library/Audio/Presets/Particular-Sound/outSIDer (macOS)
// ---------------------------------------------------------------------------

File OutsiderProcessor::userPresetFolder()
{
   #if JUCE_MAC
    auto dir = File::getSpecialLocation (File::userHomeDirectory).getChildFile ("Library/Audio/Presets/Particular-Sound/outSIDer");
   #else
    auto dir = File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("Particular-Sound/outSIDer/Presets");
   #endif
    return dir;
}

Array<File> OutsiderProcessor::getUserPresets() const
{
    auto files = userPresetFolder().findChildFiles (File::findFiles, false, "*.outsider");
    std::sort (files.begin(), files.end(), [] (const File& a, const File& b)
               { return a.getFileNameWithoutExtension().compareNatural (b.getFileNameWithoutExtension()) < 0; });
    return files;
}

File OutsiderProcessor::userPresetFile (const String& name)
{
    return userPresetFolder().getChildFile (File::createLegalFileName (name.trim()) + ".outsider");
}

bool OutsiderProcessor::saveUserPreset (const String& name, const String& category)
{
    const auto clean = name.trim();
    if (clean.isEmpty()) return false;

    auto dir = userPresetFolder();
    if (! dir.createDirectory()) return false;

    auto state = createState();
    state.setProperty ("presetName", clean, nullptr);
    state.setProperty ("category", category, nullptr);
    // the program change list (instrument bank) travels with the preset when it is in use
    bool anySlot = false;
    for (int i = 0; i < kNumSlots; ++i) anySlot = anySlot || isSlotUsed (i);
    if (anySlot)
    {
        state.setProperty ("pcOn", programChangeOn.load(), nullptr);
        state.appendChild (slotsToTree(), nullptr);
    }
    auto xml = state.createXml();
    if (xml == nullptr || ! xml->writeTo (userPresetFile (clean))) return false;

    currentUserPreset = clean;
    slotSoundName = {};
    ++presetListGeneration;
    return true;
}

bool OutsiderProcessor::deleteUserPreset (const File& file)
{
    if (file.getParentDirectory() != userPresetFolder() || ! file.hasFileExtension ("outsider")) return false;
    if (! file.deleteFile()) return false;
    if (file.getFileNameWithoutExtension() == currentUserPreset) currentUserPreset = {};
    ++presetListGeneration;
    return true;
}

String OutsiderProcessor::readPresetCategory (const File& file)
{
    // only the root element's attributes are needed
    XmlDocument doc (file);
    if (auto xml = doc.getDocumentElementIfTagMatches ("OUTSIDER"))
        return xml->getStringAttribute ("category", "Other");
    return "Other";
}

String OutsiderProcessor::currentCategory() const
{
    if (currentUserPreset.isNotEmpty())
        return readPresetCategory (userPresetFile (currentUserPreset));
    return factoryCategory (currentProgram);
}

bool OutsiderProcessor::applyPresetXml (const XmlElement& xml)
{
    // "Original SID noise" is a personal preference, not part of a sound
    auto* noiseParam = apvts.getParameter (ids::origNoise);
    const float keepNoise = noiseParam->getValue();
    auto state = ValueTree::fromXml (xml);
    // a preset saved with an instrument bank brings it back; presets without one keep the current bank
    const auto slots = state.getChildWithName ("PROGRAMS");
    const bool pcOn = (bool) state.getProperty ("pcOn", programChangeOn.load());
    if (slots.isValid()) state.removeChild (slots, nullptr);
    state.removeProperty ("pcOn", nullptr);
    if (! applyState (state)) return false;
    if (slots.isValid())
    {
        slotsFromTree (slots);
        programChangeOn = pcOn;
    }
    noiseParam->setValueNotifyingHost (keepNoise);
    return true;
}

bool OutsiderProcessor::loadUserPreset (const File& file)
{
    auto xml = XmlDocument::parse (file);
    if (xml == nullptr || ! applyPresetXml (*xml)) return false;
    currentUserPreset = file.getFileNameWithoutExtension();
    slotSoundName = {};
    return true;
}

// ---------------------------------------------------------------------------

AudioProcessorEditor* OutsiderProcessor::createEditor()
{
    return new OutsiderEditor (*this);
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new OutsiderProcessor();
}

// ---------------------------------------------------------------------------
// Instrument import
// ---------------------------------------------------------------------------
String OutsiderProcessor::importInstrument (int voice, const File& file, String& info)
{
    voice = jlimit (0, bk::kNumVoices - 1, voice);
    MemoryBlock mb;
    if (! file.loadFileAsData (mb) || mb.getSize() == 0)
        return "Could not read " + file.getFileName();
    if (mb.getSize() > 65536)
        return file.getFileName() + " is too large for an instrument file.";

    const auto* bytes = static_cast<const uint8_t*> (mb.getData());
    const std::vector<uint8_t> data (bytes, bytes + mb.getSize());
    const auto imp = bk::importInstrument (data, file.getFileExtension().toLowerCase().trimCharactersAtStart (".").toStdString());
    if (! imp.ok)
        return String (imp.error);

    applyImported (voice, imp, file.getFileNameWithoutExtension(), info);
    return {};
}

void OutsiderProcessor::applyImported (int voice, const bk::ImportedInstrument& imp, const String& fallbackName,
                                       String& info, int tickMul)
{
    voice = jlimit (0, bk::kNumVoices - 1, voice);
    auto p = currentPatch();
    auto in = imp.inst;
    in.enabled = true;
    in.detune  = 0.0f;
    in.glide   = 0;
    p.inst[(size_t) voice] = in;
    if (imp.usesFilter)
    {
        // the SID has one filter: the imported settings replace the current ones
        p.global.cutoff      = imp.cutoff;
        p.global.resonance   = imp.resonance;
        p.global.lp          = imp.lp;
        p.global.bp          = imp.bp;
        p.global.hp          = imp.hp;
        p.global.filterSweep = 0;
        p.global.fEnvAmount  = 0;
    }
    if (tickMul > 0) p.global.tickMul = jlimit (1, 4, tickMul);

    // ring modulation / sync: the voice before this one runs silently at the measured distance
    const int modVoice = (voice + bk::kNumVoices - 1) % bk::kNumVoices;
    if (imp.needsModulator)
    {
        bk::Instrument m;
        m.enabled = true;
        m.attack = m.decay = m.sustain = m.release = 0;
        m.transpose = jlimit (-36, 36, imp.modTranspose);
        m.detune = jlimit (-50.0f, 50.0f, imp.modDetune);
        m.vibDepth = 0.0f;
        p.inst[(size_t) modVoice] = m;
    }
    loadPatch (p);
    if (imp.needsModulator)
    {
        // no waveform, gate on: the oscillator runs (that is all ring / sync need) without a sound
        bk::SeqData ms;
        bk::Step st;
        st.wave = 0; st.gate = true; st.absNote = false; st.note = 0;
        ms.steps.push_back (st);
        ms.loop = -1;
        bk::writeSequence (sequences[(size_t) modVoice], ms);
    }
    bk::writeSequence (sequences[(size_t) voice], imp.seq);
    ++sequenceGeneration;

    const String name = String (imp.name).isNotEmpty() ? String (imp.name) : fallbackName;
    lastImportedName = name;
    auto u = [] (const char* t) { return String::fromUTF8 (t); };
    info = u ("Imported \xe2\x80\x9c") + name + u ("\xe2\x80\x9d (") + String (imp.format) + ") into voice " + String (voice + 1);
    if (imp.usesFilter)        info << u (" \xc2\xb7 filter settings replaced");
    if (imp.needsModulator)
        info << u (" \xc2\xb7 voice ") << (modVoice + 1) << " runs silently for ring/sync ("
             << (imp.modTranspose > 0 ? "+" : "") << imp.modTranspose << ")";
    if (tickMul > 1)                        info << u (" \xc2\xb7 player speed set to ") << p.global.tickMul << "x";
    else if (tickMul == 0 && p.global.tickMul != 1) info << u (" \xc2\xb7 tracker sounds are timed for player 1x");
}

// ---------------------------------------------------------------------------
// Program change list
// ---------------------------------------------------------------------------
bool OutsiderProcessor::isSlotUsed (int slot) const
{
    return isPositiveAndBelow (slot, kNumSlots) && slotStates[(size_t) slot].isValid();
}

String OutsiderProcessor::slotName (int slot) const
{
    return isSlotUsed (slot) ? slotNames[(size_t) slot] : String();
}

void OutsiderProcessor::storeSlot (int slot, const String& name)
{
    if (! isPositiveAndBelow (slot, kNumSlots)) return;
    auto st = createState();
    for (auto* key : { "program", "uiScale", "hexView", "userPreset", "presetName", "category", "slotSound" })
        st.removeProperty (key, nullptr);
    slotStates[(size_t) slot] = st;
    slotNames[(size_t) slot]  = name.trim().isNotEmpty() ? name.trim() : "Sound " + String (slot + 1);
    rebuildSlotSound (slot);
    ++slotListGeneration;
}

void OutsiderProcessor::renameSlot (int slot, const String& name)
{
    if (! isSlotUsed (slot) || name.trim().isEmpty()) return;
    const bool shown = slotSoundName == slotNames[(size_t) slot] && activeSlot == slot;
    slotNames[(size_t) slot] = name.trim();
    if (shown) { slotSoundName = slotNames[(size_t) slot]; ++presetListGeneration; }
    ++slotListGeneration;
}

void OutsiderProcessor::clearSlot (int slot)
{
    if (! isPositiveAndBelow (slot, kNumSlots)) return;
    slotStates[(size_t) slot] = {};
    slotNames[(size_t) slot]  = {};
    rebuildSlotSound (slot);
    if (activeSlot == slot) activeSlot = -1;
    ++slotListGeneration;
}

bool OutsiderProcessor::loadSlot (int slot)
{
    if (! isSlotUsed (slot)) return false;
    // keep the instance settings (chip, noise, output) like a program change does
    const auto keep = currentPatch();
    applyState (slotStates[(size_t) slot].createCopy());
    auto p = currentPatch();
    p.global.is6581 = keep.global.is6581;  p.global.ntsc = keep.global.ntsc;
    p.global.origNoise = keep.global.origNoise;  p.global.outputGainDb = keep.global.outputGainDb;
    loadPatch (p);
    currentUserPreset = {};
    slotSoundName = slotNames[(size_t) slot];
    activeSlot = slot;
    ++presetListGeneration;
    ++slotListGeneration;
    return true;
}

String OutsiderProcessor::currentSoundName() const
{
    return slotSoundName;
}

void OutsiderProcessor::rebuildSlotSound (int slot)
{
    // build outside the lock, copy in under it
    SlotSound tmp;
    const auto& st = slotStates[(size_t) slot];
    if (st.isValid())
    {
        tmp.used  = true;
        tmp.patch = patchFromState (st);
        for (auto t : st.getChildWithName ("SEQUENCES"))
        {
            const int v = t.getProperty ("voice", -1);
            if (! isPositiveAndBelow (v, bk::kNumVoices)) continue;
            auto& s = tmp.seq[(size_t) v];
            auto steps = StringArray::fromTokens (t.getProperty ("steps").toString(), ",", "");
            auto pws   = StringArray::fromTokens (t.getProperty ("pw").toString(), ",", "");
            auto cuts  = StringArray::fromTokens (t.getProperty ("cut").toString(), ",", "");
            for (int i = 0; i < bk::kMaxSteps; ++i)
            {
                s.steps[(size_t) i].store (i < steps.size() ? (uint32_t) steps[i].getHexValue32() : bk::Step().pack());
                s.setPw (i, i < pws.size() ? pws[i].getIntValue() : -1);
                s.setCutoff (i, i < cuts.size() ? cuts[i].getIntValue() : -1);
            }
            s.length = jlimit (1, bk::kMaxSteps, (int) t.getProperty ("length", 1));
            s.loop   = jlimit (-1, bk::kMaxSteps - 1, (int) t.getProperty ("loop", 0));
        }
    }

    const SpinLock::ScopedLockType lock (slotLock);
    auto& dst = (*slotSounds)[(size_t) slot];
    dst.used  = tmp.used;
    dst.patch = tmp.patch;
    for (int v = 0; v < bk::kNumVoices; ++v)
    {
        auto& a = dst.seq[(size_t) v];
        const auto& b = tmp.seq[(size_t) v];
        for (int i = 0; i < bk::kMaxSteps; ++i)
        {
            a.steps[(size_t) i].store (b.steps[(size_t) i].load());
            a.setPw (i, b.getPw (i));
            a.setCutoff (i, b.getCutoff (i));
        }
        a.length = b.length.load();
        a.loop   = b.loop.load();
    }
}

void OutsiderProcessor::applyProgramChange (int slot)
{
    if (! isPositiveAndBelow (slot, kNumSlots) || ! programChangeOn.load()) return;
    const SpinLock::ScopedTryLockType lock (slotLock);
    if (! lock.isLocked()) return;
    const auto& src = (*slotSounds)[(size_t) slot];
    if (! src.used) return;   // empty slot: keep the current sound

    // the instance settings stay: chip, background noise and output level
    const auto keep = programOverride.load() ? overridePatch : currentPatch();
    overridePatch = src.patch;
    overridePatch.global.is6581       = keep.global.is6581;
    overridePatch.global.ntsc         = keep.global.ntsc;
    overridePatch.global.origNoise    = keep.global.origNoise;
    overridePatch.global.outputGainDb = keep.global.outputGainDb;

    for (int v = 0; v < bk::kNumVoices; ++v)
    {
        auto& d = sequences[(size_t) v];
        const auto& s = src.seq[(size_t) v];
        for (int i = 0; i < bk::kMaxSteps; ++i)
        {
            d.steps[(size_t) i].store (s.steps[(size_t) i].load (std::memory_order_relaxed), std::memory_order_relaxed);
            d.setPw (i, s.getPw (i));
            d.setCutoff (i, s.getCutoff (i));
        }
        d.length = s.length.load();
        d.loop   = s.loop.load();
    }
    engine.setPatch (overridePatch);

    ++programGen;
    pendingSlot = slot;
    programOverride = true;
    activeSlot = slot;
    triggerAsyncUpdate();
}

void OutsiderProcessor::handleAsyncUpdate()
{
    const int gen  = programGen.load();
    const int slot = pendingSlot.exchange (-1);
    if (isSlotUsed (slot))
    {
        auto p = patchFromState (slotStates[(size_t) slot]);
        const auto keep = currentPatch();
        p.global.is6581 = keep.global.is6581;  p.global.ntsc = keep.global.ntsc;
        p.global.origNoise = keep.global.origNoise;  p.global.outputGainDb = keep.global.outputGainDb;
        loadPatch (p);
        currentUserPreset = {};
        slotSoundName = slotNames[(size_t) slot];
        ++sequenceGeneration;
        ++presetListGeneration;
        ++slotListGeneration;
    }
    if (programGen.load() == gen)
        programOverride = false;
}

ValueTree OutsiderProcessor::slotsToTree() const
{
    ValueTree t ("PROGRAMS");
    for (int i = 0; i < kNumSlots; ++i)
        if (isSlotUsed (i))
        {
            ValueTree s ("SLOT");
            s.setProperty ("index", i, nullptr);
            s.setProperty ("name", slotNames[(size_t) i], nullptr);
            s.appendChild (slotStates[(size_t) i].createCopy(), nullptr);
            t.appendChild (s, nullptr);
        }
    return t;
}

void OutsiderProcessor::slotsFromTree (const ValueTree& t)
{
    for (int i = 0; i < kNumSlots; ++i)
    {
        slotStates[(size_t) i] = {};
        slotNames[(size_t) i]  = {};
    }
    for (auto s : t)
    {
        const int i = s.getProperty ("index", -1);
        if (! isPositiveAndBelow (i, kNumSlots) || s.getNumChildren() == 0) continue;
        slotStates[(size_t) i] = s.getChild (0).createCopy();
        slotNames[(size_t) i]  = s.getProperty ("name").toString();
    }
    for (int i = 0; i < kNumSlots; ++i)
        rebuildSlotSound (i);
    activeSlot = -1;
    ++slotListGeneration;
}

// ---------------------------------------------------------------------------
// MIDI learn
// ---------------------------------------------------------------------------
int OutsiderProcessor::paramIndexOf (const String& paramId) const
{
    const auto& ps = getParameters();
    for (int i = 0; i < ps.size(); ++i)
        if (auto* p = dynamic_cast<AudioProcessorParameterWithID*> (ps[i]); p != nullptr && p->paramID == paramId)
            return i;
    return -1;
}

void OutsiderProcessor::startMidiLearn (const String& paramId)  { learnTarget = paramIndexOf (paramId); }

bool OutsiderProcessor::isLearning (const String& paramId) const
{
    return learnTarget.load() >= 0 && learnTarget.load() == paramIndexOf (paramId);
}

void OutsiderProcessor::forgetMidi (const String& paramId)
{
    const int idx = paramIndexOf (paramId);
    for (auto& c : ccParam)
        if (c.load() == idx) c = -1;
    ++midiMapGeneration;
}

int OutsiderProcessor::ccFor (const String& paramId) const
{
    const int idx = paramIndexOf (paramId);
    for (int cc = 0; cc < 128; ++cc)
        if (idx >= 0 && ccParam[(size_t) cc].load() == idx) return cc;
    return -1;
}

String OutsiderProcessor::midiMapToString() const
{
    StringArray parts;
    const auto& ps = getParameters();
    for (int cc = 0; cc < 128; ++cc)
        if (const int idx = ccParam[(size_t) cc].load(); idx >= 0)
            if (auto* p = dynamic_cast<AudioProcessorParameterWithID*> (ps[idx]))
                parts.add (String (cc) + "=" + p->paramID);
    return parts.joinIntoString (";");
}

void OutsiderProcessor::midiMapFromString (const String& s)
{
    for (auto& c : ccParam) c = -1;
    for (const auto& part : StringArray::fromTokens (s, ";", ""))
    {
        const int cc = part.upToFirstOccurrenceOf ("=", false, false).getIntValue();
        const int idx = paramIndexOf (part.fromFirstOccurrenceOf ("=", false, false));
        if (isPositiveAndBelow (cc, 120) && idx >= 0) ccParam[(size_t) cc] = idx;
    }
    ++midiMapGeneration;
}
