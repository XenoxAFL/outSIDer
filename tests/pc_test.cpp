// Program change list test: two slots, MIDI program changes, state round trip.
#include "PluginProcessor.h"
#include "Presets.h"
#include "Importer.h"
#include <map>
using namespace juce;

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();

static long signature (OutsiderProcessor& p, int pc, double* rmsOut)
{
    AudioBuffer<float> buf (2, 512); double tot = 0; long zc = 0; int n = 0;
    for (int b = 0; b < 40; ++b)
    {
        MidiBuffer mb; buf.clear();
        if (b == 1 && pc >= 0) mb.addEvent (MidiMessage::programChange (1, pc), 0);
        if (b == 2) mb.addEvent (MidiMessage::noteOn (1, 48, (uint8) 100), 10);
        if (b == 30) mb.addEvent (MidiMessage::noteOff (1, 48), 0);
        p.processBlock (buf, mb);
        if (getenv ("DBG") && b < 12) { long z = 0; double mn = 1, mx = -1; for (int i = 1; i < 512; ++i) { z += (buf.getSample (0, i - 1) < 0) != (buf.getSample (0, i) < 0); mn = std::min (mn, (double) buf.getSample (0, i)); mx = std::max (mx, (double) buf.getSample (0, i)); }
                                        std::printf ("    b%d zc %ld min %.3f max %.3f\n", b, z, mn, mx); }
        if (b > 2 && b < 10) { double mean = 0; for (int i = 0; i < 512; ++i) mean += buf.getSample (0, i); mean /= 512;
                               for (int i = 0; i < 512; ++i) tot += (buf.getSample (0, i) - mean) * (buf.getSample (0, i) - mean); ++n;
                               for (int i = 1; i < 512; ++i) zc += (buf.getSample (0, i - 1) < mean) != (buf.getSample (0, i) < mean); }
        p.flushProgramChange();
    }
    for (int b = 0; b < 600; ++b) { MidiBuffer e; p.processBlock (buf, e); }
    p.flushProgramChange();
    *rmsOut = std::sqrt (tot / (n * 512));
    return zc;
}

static std::vector<float> renderNote (OutsiderProcessor& p)
{
    AudioBuffer<float> buf (2, 512); std::vector<float> out;
    for (int b = 0; b < 20; ++b)
    {
        MidiBuffer mb; buf.clear();
        if (b == 1) mb.addEvent (MidiMessage::noteOn (1, 48, (uint8) 100), 0);
        if (b == 15) mb.addEvent (MidiMessage::noteOff (1, 48), 0);
        p.processBlock (buf, mb);
        if (b > 3 && b < 14) for (int i = 0; i < 512; ++i) out.push_back (buf.getSample (0, i));
    }
    for (int b = 0; b < 300; ++b) { MidiBuffer e; buf.clear(); p.processBlock (buf, e); }
    return out;
}

// ring/sync import: the modulating voice must change the sound, and itself stay silent
static bool syncTest (OutsiderProcessor& p)
{
    bk::ImportedInstrument imp;
    imp.ok = true; imp.format = "SID"; imp.name = "sync test";
    imp.inst.attack = 0; imp.inst.decay = 0; imp.inst.sustain = 15; imp.inst.release = 0;
    bk::Step st; st.wave = 4; st.sync = true; st.gate = true; st.note = 12;
    imp.seq.steps = { st }; imp.seq.loop = -1;
    imp.needsModulator = true;
    String info;
    if (auto* v2 = p.getParameters()[0]) (void) v2;
    for (auto* prm : p.getParameters())
        if (auto* w = dynamic_cast<AudioProcessorParameterWithID*> (prm); w != nullptr && w->paramID == "v2_on")
            w->setValueNotifyingHost (0.0f);                                  // only voice 1 + its master
    auto run = [&] (int tr) { imp.modTranspose = tr; p.applyImported (0, imp, "x", info); return renderNote (p); };
    const auto a = run (0), b = run (5);
    double d = 0, e = 0;
    for (size_t i = 0; i < a.size(); ++i) { d += (a[i] - b[i]) * (a[i] - b[i]); e += a[i] * a[i]; }
    std::printf ("sync: %s | energy %.4f, difference master 0 vs +5: %.4f\n", info.toRawUTF8(), std::sqrt (e / a.size()), std::sqrt (d / a.size()));
    // the master itself is silent: a plain pulse sounds the same with and without it
    auto setP = [&] (const char* id, float v) { for (auto* prm : p.getParameters())
        if (auto* w = dynamic_cast<AudioProcessorParameterWithID*> (prm); w != nullptr && w->paramID == id) w->setValueNotifyingHost (v); };
    imp.seq.steps[0].sync = false;
    const auto withMaster = run (0);
    setP ("v3_on", 0.0f);
    const auto without = renderNote (p);
    double q = 0, dm = 0;
    for (size_t i = 0; i < withMaster.size(); ++i) dm += withMaster[i] - without[i];
    dm /= (double) withMaster.size();                                         // a constant offset is inaudible
    for (size_t i = 0; i < withMaster.size(); ++i) { const double x = withMaster[i] - without[i] - dm; q += x * x; }
    const auto again = renderNote (p);
    double base = 0, bm = 0;
    for (size_t i = 0; i < again.size(); ++i) bm += again[i] - without[i];
    bm /= (double) again.size();
    for (size_t i = 0; i < again.size(); ++i) { const double x = again[i] - without[i] - bm; base += x * x; }
    std::printf ("sync: plain pulse with / without the silent master differs by %.5f (two runs without it: %.5f)\n",
                 std::sqrt (q / withMaster.size()), std::sqrt (base / again.size()));
    return std::sqrt (d / a.size()) > 0.02 && info.contains ("voice 3") && std::sqrt (q / withMaster.size()) < 0.02;
}

// every factory preset loads and makes a sound
static bool bankTest (OutsiderProcessor& p)
{
    int silent = 0;
    const int n = p.getNumPrograms();
    std::map<juce::String, int> perCat;
    for (int i = 0; i < n; ++i)
    {
        p.setCurrentProgram (i);
        AudioBuffer<float> buf (2, 512);
        double e = 0;
        for (int b = 0; b < 40; ++b)
        {
            MidiBuffer mb; buf.clear();
            if (b == 1)  mb.addEvent (MidiMessage::noteOn (1, 60, (uint8) 100), 0);
            if (b == 1)  mb.addEvent (MidiMessage::noteOn (1, 64, (uint8) 100), 0);
            if (b == 30) { mb.addEvent (MidiMessage::noteOff (1, 60), 0); mb.addEvent (MidiMessage::noteOff (1, 64), 0); }
            p.processBlock (buf, mb);
            for (int k = 0; k < 512; ++k) e += buf.getSample (0, k) * buf.getSample (0, k);
        }
        for (int b = 0; b < 200; ++b) { MidiBuffer mb; buf.clear(); p.processBlock (buf, mb); }
        const double rms = std::sqrt (e / (40 * 512));
        ++perCat[p.factoryCategory (i)];
        if (rms < 0.003) { ++silent; std::printf ("  SILENT: %s\n", p.getProgramName (i).toRawUTF8()); }
    }
    std::printf ("factory bank: %d presets,", n);
    for (auto& [c, k] : perCat) std::printf (" %s %d", c.toRawUTF8(), k);
    std::printf (", first: %s, silent: %d\n", p.getProgramName (0).toRawUTF8(), silent);
    p.setCurrentProgram (0);
    return n == 64 && silent == 0 && p.getProgramName (0) == "Init";
}

int main()
{
    ScopedJuceInitialiser_GUI init;
    std::unique_ptr<OutsiderProcessor> p (dynamic_cast<OutsiderProcessor*> (createPluginFilter()));
    p->setPlayConfigDetails (0, 2, 48000, 512);
    p->prepareToPlay (48000, 512);

    std::printf ("first parameters:");
    for (int i = 0; i < 10; ++i) std::printf (" %s |", p->getParameters()[i]->getName (40).toRawUTF8());
    std::printf ("\n");
    int bass = -1, snare = -1;
    for (int i = 0; i < p->getNumPrograms(); ++i)
    {
        if (bass < 0 && p->getProgramName (i).containsIgnoreCase ("bass")) bass = i;
        if (snare < 0 && p->getProgramName (i).containsIgnoreCase ("snare")) snare = i;
    }
    std::printf ("slot 1 = %s, slot 2 = %s\n", p->getProgramName (bass).toRawUTF8(), p->getProgramName (snare).toRawUTF8());
    double r;
    p->setCurrentProgram (snare);
    { const long a1 = signature (*p, -1, &r); const long a2 = signature (*p, -1, &r); const long a3 = signature (*p, -1, &r);
      std::printf ("snare played 3x with pauses: zc %ld %ld %ld\n", a1, a2, a3); }
    p->setCurrentProgram (bass);
    { const long a1 = signature (*p, -1, &r); const long a2 = signature (*p, -1, &r);
      std::printf ("bass played 2x with pauses: zc %ld %ld\n", a1, a2); }
    p->setCurrentProgram (snare); p->storeSlot (1, "Snare");
    const long zs = signature (*p, -1, &r); std::printf ("reference snare: zc %ld rms %.4f\n", zs, r);
    p->setCurrentProgram (bass);  p->storeSlot (0, "Bass");
    const long zb = signature (*p, -1, &r); std::printf ("reference bass:  zc %ld rms %.4f\n", zb, r);

    auto dump = [] (OutsiderProcessor& x, const char* t) { auto c = x.currentPatch(); std::printf ("  %s: mode %d link %d HR %d vol %d cut %d lp%d bp%d hp%d | v1 on%d A%d D%d S%d R%d tr%d filt%d pw%d seq len %d loop %d step0 %08x\n", t,
        (int) c.global.mode, c.global.linkVoices, (int) c.global.hardRestart, c.global.volume, c.global.cutoff, c.global.lp, c.global.bp, c.global.hp,
        c.inst[0].enabled, c.inst[0].attack, c.inst[0].decay, c.inst[0].sustain, c.inst[0].release, c.inst[0].transpose, c.inst[0].filter, c.inst[0].pwStart,
        x.sequences[0].length.load(), x.sequences[0].loop.load(), (unsigned) x.sequences[0].steps[0].load()); };
    p->setCurrentProgram (snare); dump (*p, "snare preset");
    p->setCurrentProgram (bass);  dump (*p, "bass preset ");
    { AudioBuffer<float> b (2, 512); MidiBuffer mb; mb.addEvent (MidiMessage::programChange (1, 1), 0); p->processBlock (b, mb); p->flushProgramChange(); dump (*p, "after PC 2  "); }
    { AudioBuffer<float> b (2, 512); MidiBuffer mb; mb.addEvent (MidiMessage::programChange (1, 0), 0); p->processBlock (b, mb); p->flushProgramChange(); dump (*p, "after PC 1  "); }
    const long z1 = signature (*p, 1, &r); std::printf ("PC 2 -> snare:   zc %ld rms %.4f  header '%s'\n", z1, r, p->currentSoundName().toRawUTF8());
    const long z2 = signature (*p, 0, &r); std::printf ("PC 1 -> bass:    zc %ld rms %.4f  header '%s'\n", z2, r, p->currentSoundName().toRawUTF8());
    const long z3 = signature (*p, 7, &r); std::printf ("PC 8 empty:      zc %ld rms %.4f\n", z3, r);

    p->programChangeOn = false;
    const long z5 = signature (*p, 1, &r); std::printf ("PC off, PC 2:    zc %ld rms %.4f  (must stay bass)\n", z5, r);
    p->programChangeOn = true;
    // MIDI learn
    bool learnOk = false;
    {
        p->startMidiLearn ("cutoff");
        auto sendCC = [&] (int v) { AudioBuffer<float> b (2, 512); MidiBuffer mb; mb.addEvent (MidiMessage::controllerEvent (1, 74, v), 0); p->processBlock (b, mb); };
        sendCC (0);
        const float lo = p->apvts.getRawParameterValue ("cutoff")->load();
        sendCC (127);
        const float hi = p->apvts.getRawParameterValue ("cutoff")->load();
        std::printf ("MIDI learn: cutoff -> CC %d, CC 0 = %.0f, CC 127 = %.0f\n", p->ccFor ("cutoff"), lo, hi);
        learnOk = p->ccFor ("cutoff") == 74 && lo < 1.0f && hi > 2000.0f;
    }
    // project round trip
    MemoryBlock m; p->getStateInformation (m);
    std::unique_ptr<OutsiderProcessor> q (dynamic_cast<OutsiderProcessor*> (createPluginFilter()));
    q->setPlayConfigDetails (0, 2, 48000, 512);
    q->prepareToPlay (48000, 512);
    q->setStateInformation (m.getData(), (int) m.getSize());
    const long z4 = signature (*q, 1, &r); std::printf ("restored, PC 2: zc %ld, slots '%s' '%s' '%s'\n", z4,
        q->slotName (0).toRawUTF8(), q->slotName (1).toRawUTF8(), q->slotName (2).toRawUTF8());

    // a user preset saved with a bank brings it back; one without a bank keeps the current one
    bool presetOk = false;
    {
        const String name = "zz pc_test bank";
        q->saveUserPreset (name, "Test");
        q->clearSlot (0); q->clearSlot (1);
        const bool emptied = ! q->isSlotUsed (0) && ! q->isSlotUsed (1);
        q->loadUserPreset (OutsiderProcessor::userPresetFile (name));
        presetOk = emptied && q->slotName (0) == "Bass" && q->slotName (1) == "Snare";
        q->clearSlot (0); q->clearSlot (1);
        q->saveUserPreset (name + " plain", "Test");               // no bank in this one
        q->storeSlot (3, "Keep");
        q->loadUserPreset (OutsiderProcessor::userPresetFile (name + " plain"));
        presetOk = presetOk && q->slotName (3) == "Keep";
        OutsiderProcessor::userPresetFile (name).deleteFile();
        OutsiderProcessor::userPresetFile (name + " plain").deleteFile();
        q->clearSlot (3);
        q->setStateInformation (m.getData(), (int) m.getSize());
        std::printf ("preset with bank: %s\n", presetOk ? "ok" : "FAILED");
    }
    // the noise of the snare differs from hit to hit, so compare the kind of sound: snare = many zero crossings
    auto near = [] (long x, long y) { return (x > 60) == (y > 60); };
    const bool ok = ! near (zs, zb) && near (z1, zs) && near (z2, zb) && near (z3, zb) && near (z4, zs) && near (z5, zb)
                    && learnOk && presetOk && q->ccFor ("cutoff") == 74 && q->slotName (0) == "Bass" && q->slotName (1) == "Snare" && ! q->isSlotUsed (2);
    std::unique_ptr<OutsiderProcessor> fresh (dynamic_cast<OutsiderProcessor*> (createPluginFilter()));
    fresh->setPlayConfigDetails (0, 2, 48000, 512);
    fresh->prepareToPlay (48000, 512);
    const bool syncOk = syncTest (*fresh) && bankTest (*fresh);
    fresh->releaseResources();
    std::puts (ok && syncOk ? "PCTEST OK" : "PCTEST FAILED");
    p->releaseResources(); q->releaseResources();
    return ok && syncOk ? 0 : 1;
}
