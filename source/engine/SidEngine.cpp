// outSIDer – SID synthesizer
// Copyright (C) 2026  Frank "Xenox" Neumann / Particular Sound
// SPDX-License-Identifier: GPL-3.0-or-later

#include "SidEngine.h"

#include "residfp/residfp.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace bk
{

namespace
{
    constexpr double kPalClock  = 985248.0;
    constexpr double kNtscClock = 1022730.0;
    constexpr int    kMaxChunk  = 8192;
    constexpr int    kFifoSize  = 1 << 15;
    constexpr int64_t kNever    = std::numeric_limits<int64_t>::max();

    template <typename T> T clampv (T v, T lo, T hi) { return v < lo ? lo : (v > hi ? hi : v); }
}

SidEngine::SidEngine()
{
    for (auto& s : uiStep) s.store (-1);
    for (auto& g : uiGate) g.store (false);
    tmp.resize (kMaxChunk * 2 + 64);
    fifo.resize (kFifoSize);
}

SidEngine::~SidEngine() = default;

void SidEngine::prepare (double newSampleRate)
{
    sampleRate = newSampleRate > 1000.0 ? newSampleRate : 44100.0;

    if (sid == nullptr)
        sid = std::make_unique<reSIDfp::residfp>();

    chipFilterChar = -1.0f;
    chipNoiseLevel = -1;
    applyChipSettings();
    reset();
    settle (0.6);    // power-on DC thump dies away before anything is heard
}

void SidEngine::settle (double seconds)
{
    if (sid == nullptr) return;
    int64_t cycles = (int64_t) (seconds * clockHz);
    while (cycles > 0)
    {
        const int chunk = (int) std::min<int64_t> (cycles, kMaxChunk);
        sid->clock ((unsigned int) chunk, tmp.data());
        cycles -= chunk;
    }
}

void SidEngine::applyChipSettings()
{
    chipIs6581 = patch.global.is6581;
    chipNtsc   = patch.global.ntsc;

    sid->setChipModel (chipIs6581 ? reSIDfp::MOS6581 : reSIDfp::CSG8580);

    clockHz = chipNtsc ? kNtscClock : kPalClock;
    sid->setSamplingParameters (clockHz, reSIDfp::RESAMPLE, sampleRate);
    cyclesPerSample = clockHz / sampleRate;

    updateTickRate();

    // the model change may have reset internal state – rewrite every register
    shadow.fill (0xff);
    for (int r = 0; r < 25; ++r)
        sid->write (r, 0);
    shadow.fill (0);
    writeFilter();
    for (int v = 0; v < kNumVoices; ++v)
        if (voices[(size_t) v].running)
            writeVoice (v);
}

void SidEngine::setPatch (const Patch& p)
{
    const bool chipChanged = p.global.is6581 != chipIs6581 || p.global.ntsc != chipNtsc;
    const bool tickChanged = p.global.tickMul != patch.global.tickMul;
    patch = p;

    if (sid == nullptr) return;

    if (chipChanged)
    {
        applyChipSettings();
        if (! patch.global.origNoise)
            settle (0.3);
    }
    else if (tickChanged)
    {
        updateTickRate();
    }

    // background noise of the analog chip: reSIDfp level 5 = authentic, 1 = nearly silent
    // (level 0 is avoided: its noise generator setup is undefined)
    if (const int lvl = patch.global.origNoise ? 5 : 1; lvl != chipNoiseLevel)
    {
        chipNoiseLevel = lvl;
        sid->noiseLevel (lvl);
    }

    if (patch.global.filterChar != chipFilterChar || chipChanged)
    {
        chipFilterChar = patch.global.filterChar;
        if (chipIs6581) sid->setFilter6581Curve (clampv ((double) chipFilterChar, 0.0, 1.0));
        else            sid->setFilter8580Curve (clampv ((double) chipFilterChar, 0.0, 1.0));
    }
}

// Player tick length. With "Host", one tick is 1/24 of a quarter note, so at
// 125 BPM a tick lasts exactly one PAL frame (20 ms) and a 16th note is 6 ticks,
// the classic tracker speed.
void SidEngine::updateTickRate()
{
    if (patch.global.tickMul >= 5)
        cyclesPerTick = (int) std::lround (clockHz * 60.0 / (clampv (hostBpm, 20.0, 400.0) * 24.0));
    else
    {
        const double frameRate = chipNtsc ? 60.0 : 50.0;
        cyclesPerTick = (int) std::lround (clockHz / (frameRate * clampv (patch.global.tickMul, 1, 4)));
    }
    cyclesPerTick = std::max (cyclesPerTick, 100);
}

void SidEngine::setHostTempo (double bpm)
{
    if (bpm <= 0.0 || std::abs (bpm - hostBpm) < 1e-6) return;
    hostBpm = bpm;
    if (patch.global.tickMul >= 5 && sid != nullptr)
        updateTickRate();
}

void SidEngine::reset()
{
    if (sid == nullptr) return;
    sid->reset();
    for (int r = 0; r < 25; ++r) sid->write (r, 0);
    shadow.fill (0);

    for (int v = 0; v < kNumVoices; ++v)
    {
        voices[(size_t) v] = Voice();
        uiStep[(size_t) v].store (-1);
        uiGate[(size_t) v].store (false);
    }
    held.clear();
    now = 0;
    nextGlobal = cyclesPerTick;
    filterOffset = 0;
    seqCutoff = -1;
    fEnvStage = EnvStage::Idle;
    fEnvLevel = 0.0;
    fifoRead = fifoWrite = fifoCount = 0;
    writeFilter();
}

// ---------------------------------------------------------------------------

const Instrument& SidEngine::instFor (int v) const
{
    return patch.global.linkVoices ? patch.inst[0] : patch.inst[(size_t) v];
}

const Sequence* SidEngine::seqFor (int v) const
{
    if (sequences == nullptr) return nullptr;
    return patch.global.linkVoices ? &(*sequences)[0] : &(*sequences)[(size_t) v];
}

void SidEngine::write (int reg, uint8_t value)
{
    if (shadow[(size_t) reg] == value) return;
    shadow[(size_t) reg] = value;
    sid->write (reg, value);
}

// ---------------------------------------------------------------------------
// MIDI
// ---------------------------------------------------------------------------

void SidEngine::noteOn (int note, int /*velocity*/)
{
    if (sid == nullptr) return;
    const auto mode = patch.global.mode;

    if (mode == PlayMode::Poly)
    {
        int best = -1;
        // 1. same note already sounding
        for (int v = 0; v < kNumVoices; ++v)
            if (patch.inst[(size_t) v].enabled && voices[(size_t) v].keyDown && voices[(size_t) v].note == note)
                best = v;
        // 2. oldest free voice, 3. oldest held voice
        for (int pass = 0; pass < 2 && best < 0; ++pass)
        {
            uint64_t oldest = std::numeric_limits<uint64_t>::max();
            for (int v = 0; v < kNumVoices; ++v)
            {
                const auto& vc = voices[(size_t) v];
                if (! patch.inst[(size_t) v].enabled) continue;
                if (pass == 0 && vc.keyDown) continue;
                if (vc.age < oldest) { oldest = vc.age; best = v; }
            }
        }
        if (best >= 0)
            triggerVoice (best, note, false);
        return;
    }

    const bool wasHeld = ! held.empty();
    held.erase (std::remove (held.begin(), held.end(), note), held.end());
    held.push_back (note);

    if (mode == PlayMode::Mono)
    {
        const bool legato = patch.global.legato && wasHeld;
        for (int v = 0; v < kNumVoices; ++v)
            if (patch.inst[(size_t) v].enabled)
                triggerVoice (v, note, legato);
    }
    else // Arp
    {
        if (! wasHeld)
        {
            arpIndex = 0;
            arpTimer = std::max (1, patch.global.arpSpeed);
            for (int v = 0; v < kNumVoices; ++v)
                if (patch.inst[(size_t) v].enabled)
                    triggerVoice (v, note, false);
        }
    }
}

void SidEngine::noteOff (int note)
{
    if (sid == nullptr) return;
    const auto mode = patch.global.mode;

    if (mode == PlayMode::Poly)
    {
        for (int v = 0; v < kNumVoices; ++v)
            if (voices[(size_t) v].keyDown && voices[(size_t) v].note == note)
                releaseVoice (v);
        return;
    }

    const bool wasLast = ! held.empty() && held.back() == note;
    held.erase (std::remove (held.begin(), held.end(), note), held.end());

    if (held.empty())
    {
        for (int v = 0; v < kNumVoices; ++v)
            if (voices[(size_t) v].keyDown)
                releaseVoice (v);
        return;
    }

    if (mode == PlayMode::Mono && wasLast)
    {
        // fall back to the previously held note without retriggering
        for (int v = 0; v < kNumVoices; ++v)
            if (patch.inst[(size_t) v].enabled && voices[(size_t) v].keyDown)
                triggerVoice (v, held.back(), true);
    }
    else if (mode == PlayMode::Arp)
    {
        arpIndex %= (int) held.size();
    }
}

void SidEngine::pitchBend (int value14bit)
{
    bend = clampv ((value14bit - 8192) / 8192.0, -1.0, 1.0);
}

void SidEngine::modWheel (int value7bit)
{
    mod = clampv (value7bit / 127.0, 0.0, 1.0);
}

void SidEngine::allNotesOff()
{
    held.clear();
    for (int v = 0; v < kNumVoices; ++v)
        if (voices[(size_t) v].keyDown)
            releaseVoice (v);
}

// ---------------------------------------------------------------------------
// Voices
// ---------------------------------------------------------------------------

void SidEngine::triggerVoice (int v, int note, bool legato)
{
    auto& vc = voices[(size_t) v];
    const auto& in = instFor (v);

    vc.keyDown = true;
    vc.releaseAfterStart = false;
    vc.age = ++ageCounter;

    const bool canGlide = in.glide > 0 && (vc.running || vc.startAt >= 0);

    if (legato && (vc.running || vc.startAt >= 0))
    {
        vc.note = note;
        if (canGlide) vc.glideRate = std::abs (note - vc.pitch) / (double) in.glide;
        else          vc.pitch = note;
        return;
    }

    vc.note = note;
    if (canGlide) vc.glideRate = std::abs (note - vc.pitch) / (double) in.glide;
    else          vc.pitch = note;

    // "Hard restart": silence the ADSR for a moment so the envelope always
    // starts cleanly (avoids the infamous ADSR delay bug).
    const int base = v * 7;
    int delay = 2;
    switch (patch.global.hardRestart)
    {
        case HardRestart::Off:
            write (base + 4, (uint8_t) (vc.ctrl & ~0x01));
            delay = 2;
            break;
        case HardRestart::Short:
            write (base + 5, 0x00);
            write (base + 6, 0x00);
            write (base + 4, (uint8_t) ((vc.ctrl & 0xf0) | 0x08)); // test bit: oscillator reset
            delay = 300;
            break;
        case HardRestart::Long:        // one video frame, like most C64 players
        case HardRestart::TwoFrames:   // two frames, like SID-Wizard HR type 2
        {
            write (base + 5, 0x00);
            write (base + 6, 0x00);
            write (base + 4, (uint8_t) (vc.ctrl & ~0x01));
            const int frame = (int) std::lround (clockHz / (chipNtsc ? 60.0 : 50.0));
            delay = patch.global.hardRestart == HardRestart::TwoFrames ? 2 * frame : frame;
            break;
        }
    }

    vc.startAt  = now + delay;
    vc.nextTick = kNever;
    vc.running  = false;
}

void SidEngine::releaseVoice (int v)
{
    auto& vc = voices[(size_t) v];
    if (vc.startAt >= 0)
    {
        // very short note during hard restart: let it sound for one tick
        vc.releaseAfterStart = true;
        return;
    }
    vc.keyDown = false;
    if (vc.running)
        writeVoice (v);   // clears the gate immediately
}

void SidEngine::startVoice (int v)
{
    auto& vc = voices[(size_t) v];
    const auto& in = instFor (v);

    vc.startAt   = -1;
    vc.running   = true;
    vc.stepIndex = 0;
    vc.stepTimer = std::max (1, in.seqSpeed);
    vc.tickCount = 0;
    vc.pw        = clampv (in.pwStart, 0, 4095);
    vc.pwDir     = 1;

    if (in.filter)
    {
        filterOffset = 0;
        seqCutoff = -1;   // back to the knob until a filter table step says otherwise
        fEnvStage = EnvStage::Attack;     // retrigger from the current level
    }

    // restart the global tick grid together with the note, so arps and
    // filter sweeps are tight to the key press
    if (patch.global.mode != PlayMode::Poly)
    {
        nextGlobal = now + cyclesPerTick;
        globalTicks = 0;
    }

    vc.looped = false;
    applyStep (v);
    tickVoice (v, true);
    vc.nextTick = now + cyclesPerTick;
}

void SidEngine::applyStep (int v, bool entered)
{
    auto& vc = voices[(size_t) v];
    const Sequence* seq = seqFor (v);
    if (seq == nullptr) { vc.step = Step(); return; }

    const int len = clampv (seq->length.load (std::memory_order_relaxed), 1, kMaxSteps);
    vc.stepIndex = clampv (vc.stepIndex, 0, len - 1);
    vc.step = seq->get (vc.stepIndex);

    if (! entered) return;

    // pulse table: set the pulse width; the PW modulation carries on from there. With the
    // PW modulation switched on, the table only shapes the first pass: when the sequence
    // loops, the modulation takes over instead of being pulled back every time.
    const bool pwmOn = instFor (v).pwMode != PulseMode::Static;
    if (const int pw = seq->getPw (vc.stepIndex); pw >= 0 && ! (pwmOn && vc.looped))
        vc.pw = pw;

    // filter table: set the cutoff of the (shared) SID filter
    if (const int fc = seq->getCutoff (vc.stepIndex); fc >= 0)
    {
        seqCutoff = fc;
        writeFilter();
    }
}

void SidEngine::tickVoice (int v, bool first)
{
    auto& vc = voices[(size_t) v];
    const auto& in = instFor (v);

    if (! first)
    {
        if (vc.releaseAfterStart)
        {
            vc.releaseAfterStart = false;
            vc.keyDown = false;
        }

        // --- waveform sequence ---
        if (--vc.stepTimer <= 0)
        {
            vc.stepTimer = std::max (1, in.seqSpeed);
            const Sequence* seq = seqFor (v);
            if (seq != nullptr)
            {
                const int len  = clampv (seq->length.load (std::memory_order_relaxed), 1, kMaxSteps);
                const int loop = seq->loop.load (std::memory_order_relaxed);
                int next = vc.stepIndex + 1;
                if (next >= len)
                {
                    next = (loop >= 0 && loop < len) ? loop : len - 1;
                    if (loop >= 0 && loop < len) vc.looped = true;
                }
                const bool entered = next != vc.stepIndex;     // a held step does not set its table values again
                vc.stepIndex = next;
                applyStep (v, entered);
            }
            else
                applyStep (v, false);
        }

        // --- glide ---
        if (vc.pitch != vc.note)
        {
            const double d = vc.note - vc.pitch;
            if (vc.glideRate <= 0.0 || std::abs (d) <= vc.glideRate) vc.pitch = vc.note;
            else vc.pitch += d > 0 ? vc.glideRate : -vc.glideRate;
        }

        // --- pulse width ---
        int lo = clampv (in.pwMin, 0, 4095), hi = clampv (in.pwMax, 0, 4095);
        if (lo > hi) std::swap (lo, hi);
        switch (in.pwMode)
        {
            case PulseMode::Static: break;
            case PulseMode::PingPong:
                vc.pw += vc.pwDir * in.pwSpeed;
                if (vc.pw >= hi) { vc.pw = hi; vc.pwDir = -1; }
                if (vc.pw <= lo) { vc.pw = lo; vc.pwDir =  1; }
                break;
            case PulseMode::Rising:
                vc.pw += in.pwSpeed;
                if (vc.pw > hi) vc.pw = lo;
                if (vc.pw < lo) vc.pw = lo;
                break;
        }
        ++vc.tickCount;
    }

    writeVoice (v);

    uiStep[(size_t) v].store (vc.stepIndex, std::memory_order_relaxed);
}

void SidEngine::writeVoice (int v)
{
    auto& vc = voices[(size_t) v];
    const auto& in = instFor (v);
    const Step& st = vc.step;
    const int base = v * 7;

    // --- pitch ---
    double p;
    if (st.absNote)
    {
        p = st.note;
    }
    else
    {
        p = vc.pitch + st.note + in.transpose + bend * patch.global.bendRange;

        double depth = mod * 50.0;                       // mod wheel: up to 50 cents
        if (vc.tickCount >= in.vibDelay) depth += in.vibDepth;
        if (depth > 0.0)
        {
            const int period = std::max (2, in.vibSpeed);
            const double ph  = (vc.tickCount % period) / (double) period;
            const double tri = 4.0 * std::abs (ph - 0.5) - 1.0;
            p += depth / 100.0 * tri;
        }
    }
    p += in.detune / 100.0;

    const double hz  = 440.0 * std::pow (2.0, (p - 69.0) / 12.0);
    const int    reg = (int) clampv (std::lround (hz * 16777216.0 / clockHz), 0L, 65535L);

    // --- control register ---
    const bool gate = st.gate && vc.keyDown;
    uint8_t ctrl = (uint8_t) ((st.wave & 0x0f) << 4);
    if (st.ring) ctrl |= 0x04;
    if (st.sync) ctrl |= 0x02;
    if (gate)    ctrl |= 0x01;

    // clean mode: once a released note has fully died away, stop its oscillator
    // with the test bit, so no tone leaks through the chip's output
    if (gate)
    {
        vc.gateOffAt = -1;
        vc.parked = false;
    }
    else if (vc.gateOffAt < 0)
        vc.gateOffAt = now;

    if (! gate && ! vc.parked && ! patch.global.origNoise && vc.gateOffAt >= 0)
    {
        static const int releaseMs[16] = { 6, 24, 48, 72, 114, 168, 204, 240, 300, 750, 1500, 2400, 3000, 9000, 15000, 24000 };
        const double ms = releaseMs[clampv (in.release, 0, 15)] * 1.5 + 30.0;
        if ((double) (now - vc.gateOffAt) > ms * 0.001 * clockHz)
            vc.parked = true;
    }
    if (vc.parked && ! patch.global.origNoise)
        ctrl = 0x08;
    else
        vc.ctrl = ctrl;

    write (base + 0, (uint8_t) (reg & 0xff));
    write (base + 1, (uint8_t) (reg >> 8));
    write (base + 2, (uint8_t) (vc.pw & 0xff));
    write (base + 3, (uint8_t) ((vc.pw >> 8) & 0x0f));
    write (base + 5, (uint8_t) ((clampv (in.attack, 0, 15) << 4) | clampv (in.decay, 0, 15)));
    write (base + 6, (uint8_t) ((clampv (in.sustain, 0, 15) << 4) | clampv (in.release, 0, 15)));
    write (base + 4, ctrl);

    uiGate[(size_t) v].store (gate, std::memory_order_relaxed);
}

// ---------------------------------------------------------------------------
// Global tick: filter sweep and arpeggio
// ---------------------------------------------------------------------------

void SidEngine::tickGlobal()
{
    ++globalTicks;
    filterOffset = clampv (filterOffset + patch.global.filterSweep, -2047, 2047);
    tickFilterEnvelope();

    if (patch.global.mode == PlayMode::Arp && ! held.empty())
    {
        if (--arpTimer <= 0)
        {
            arpTimer = std::max (1, patch.global.arpSpeed);
            std::vector<int> sorted (held);
            std::sort (sorted.begin(), sorted.end());
            arpIndex = (arpIndex + 1) % (int) sorted.size();
            const int n = sorted[(size_t) arpIndex];
            for (int v = 0; v < kNumVoices; ++v)
            {
                auto& vc = voices[(size_t) v];
                if (patch.inst[(size_t) v].enabled && vc.keyDown)
                {
                    vc.note = n;
                    vc.pitch = n;
                }
            }
        }
    }

    writeFilter();
}

void SidEngine::tickFilterEnvelope()
{
    // same 16 time steps as the SID's own ADSR (attack; decay and release are 3x longer)
    static const double attackMs[16] = { 2, 8, 16, 24, 38, 56, 68, 80, 100, 250, 500, 800, 1000, 3000, 5000, 8000 };
    const auto& g = patch.global;
    const double tickMs = 1000.0 * cyclesPerTick / clockHz;
    auto stepFor = [tickMs] (double ms) { return ms <= tickMs ? 1.0 : tickMs / ms; };

    bool anyKey = false;
    for (int v = 0; v < kNumVoices; ++v)
        if (voices[(size_t) v].keyDown && instFor (v).filter) anyKey = true;
    if (! anyKey && fEnvStage != EnvStage::Idle && fEnvStage != EnvStage::Release)
        fEnvStage = EnvStage::Release;

    const double sustain = clampv (g.fEnvSustain, 0, 15) / 15.0;
    switch (fEnvStage)
    {
        case EnvStage::Idle: break;
        case EnvStage::Attack:
            fEnvLevel += stepFor (attackMs[clampv (g.fEnvAttack, 0, 15)]);
            if (fEnvLevel >= 1.0) { fEnvLevel = 1.0; fEnvStage = EnvStage::Decay; }
            break;
        case EnvStage::Decay:
            fEnvLevel -= stepFor (attackMs[clampv (g.fEnvDecay, 0, 15)] * 3.0);
            if (fEnvLevel <= sustain) { fEnvLevel = sustain; fEnvStage = EnvStage::Sustain; }
            break;
        case EnvStage::Sustain:
            fEnvLevel = sustain;
            break;
        case EnvStage::Release:
            fEnvLevel -= stepFor (attackMs[clampv (g.fEnvRelease, 0, 15)] * 3.0);
            if (fEnvLevel <= 0.0) { fEnvLevel = 0.0; fEnvStage = EnvStage::Idle; }
            break;
    }
}

void SidEngine::writeFilter()
{
    if (sid == nullptr) return;
    const auto& g = patch.global;
    const int base = seqCutoff >= 0 ? seqCutoff : g.cutoff;
    const int fc = clampv (base + filterOffset + (int) std::lround (fEnvLevel * g.fEnvAmount), 0, 2047);

    uint8_t route = 0;
    for (int v = 0; v < kNumVoices; ++v)
        if (instFor (v).filter) route |= (uint8_t) (1 << v);

    write (0x15, (uint8_t) (fc & 0x07));
    write (0x16, (uint8_t) (fc >> 3));
    write (0x17, (uint8_t) ((clampv (g.resonance, 0, 15) << 4) | route));
    write (0x18, (uint8_t) ((g.hp ? 0x40 : 0) | (g.bp ? 0x20 : 0) | (g.lp ? 0x10 : 0) | clampv (g.volume, 0, 15)));
}

// ---------------------------------------------------------------------------
// Scheduling and rendering
// ---------------------------------------------------------------------------

int64_t SidEngine::nextEventCycle() const
{
    int64_t e = nextGlobal;
    for (const auto& vc : voices)
    {
        if (vc.startAt >= 0) e = std::min (e, vc.startAt);
        if (vc.running)      e = std::min (e, vc.nextTick);
    }
    return e;
}

void SidEngine::runEventsAt (int64_t cycle)
{
    for (int v = 0; v < kNumVoices; ++v)
    {
        auto& vc = voices[(size_t) v];
        if (vc.startAt >= 0 && vc.startAt <= cycle)
            startVoice (v);
        else if (vc.running && vc.nextTick <= cycle)
        {
            tickVoice (v, false);
            vc.nextTick += cyclesPerTick;
            if (vc.nextTick <= cycle) vc.nextTick = cycle + cyclesPerTick;
        }
    }
    if (nextGlobal <= cycle)
    {
        tickGlobal();
        nextGlobal += cyclesPerTick;
        if (nextGlobal <= cycle) nextGlobal = cycle + cyclesPerTick;
    }
}

bool SidEngine::chipIsQuiet() const
{
    if (patch.global.origNoise || ! held.empty())
        return false;
    for (const auto& vc : voices)
        if (vc.keyDown || vc.startAt >= 0 || (vc.running && ! vc.parked))
            return false;
    return true;
}

void SidEngine::render (float* out, int numSamples)
{
    if (sid == nullptr)
    {
        std::fill (out, out + numSamples, 0.0f);
        return;
    }

    // Idle: when no voice can sound (all released and parked, clean mode) for a moment,
    // stop clocking the chip. The timeline and the tick events keep running, so nothing
    // changes when a note comes; this saves nearly all CPU while the plug-in is silent.
    if (chipIsQuiet())
    {
        if (quietSince < 0) quietSince = now;
        if (! idle && now - quietSince > (int64_t) (0.25 * clockHz))
            idle = true;
    }
    else
    {
        quietSince = -1;
        idle = false;
    }
    if (idle)
    {
        const double exact = numSamples * cyclesPerSample + cycleFrac;
        const int64_t cycles = (int64_t) exact;
        cycleFrac = exact - (double) cycles;
        const int64_t end = now + cycles;
        for (int guard = 0; guard < 100000; ++guard)
        {
            const int64_t ev = nextEventCycle();
            if (ev > end) break;
            now = std::max (now, ev);
            runEventsAt (now);
        }
        now = end;
        fifoCount = 0;
        fifoRead = fifoWrite;
        std::fill (out, out + numSamples, 0.0f);
        return;
    }

    // keep the fifo small and bounded
    while (numSamples > 4096)
    {
        render (out, 4096);
        out += 4096;
        numSamples -= 4096;
    }

    while (fifoCount < numSamples)
    {
        const double exact = (numSamples - fifoCount) * cyclesPerSample + cycleFrac;
        int64_t cycles = (int64_t) exact;
        cycleFrac = exact - (double) cycles;
        if (cycles < 1) { cycles = 1; cycleFrac = 0.0; }

        while (cycles > 0)
        {
            const int64_t ev = nextEventCycle();
            if (ev <= now) { runEventsAt (now); continue; }

            const int chunk = (int) std::min<int64_t> ({ cycles, ev - now, (int64_t) kMaxChunk });
            const int got = sid->clock ((unsigned int) chunk, tmp.data());
            for (int i = 0; i < got && fifoCount < kFifoSize; ++i)
            {
                fifo[(size_t) fifoWrite] = tmp[(size_t) i] * (1.0f / 32768.0f);
                fifoWrite = (fifoWrite + 1) & (kFifoSize - 1);
                ++fifoCount;
            }
            now    += chunk;
            cycles -= chunk;
            if (now >= ev) runEventsAt (now);
        }
    }

    const float gain = std::pow (10.0f, patch.global.outputGainDb / 20.0f);
    for (int i = 0; i < numSamples; ++i)
    {
        out[i] = fifo[(size_t) fifoRead] * gain;
        fifoRead = (fifoRead + 1) & (kFifoSize - 1);
        --fifoCount;
    }
}

} // namespace bk
