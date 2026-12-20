// outSIDer – SID synthesizer
// Copyright (C) 2026  Frank "Xenox" Neumann / Particular Sound
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The SID "player": a tiny C64 style music driver on top of reSIDfp.
// It runs a tick (50 Hz PAL by default, multispeed possible) for every voice,
// steps through the waveform sequence, sweeps pulse width and filter and
// writes the result into the emulated chip register by register.

#pragma once

#include "Patch.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

namespace reSIDfp { class residfp; }

namespace bk
{

class SidEngine
{
public:
    SidEngine();
    ~SidEngine();

    // Not realtime safe. Call before rendering and whenever the sample rate changes.
    void prepare (double sampleRate);

    // Call once per block (audio thread) before render(). Applies chip changes.
    void setPatch (const Patch& p);

    // The sequences are owned by the caller (UI writes them, engine reads).
    void setSequences (const std::array<Sequence, kNumVoices>* seqs) { sequences = seqs; }

    // MIDI style input, happens "now", i.e. between render() calls.
    void noteOn  (int note, int velocity);
    void noteOff (int note);
    void pitchBend (int value14bit);   // 0..16383, centre 8192
    void setHostTempo (double bpm);     // used when the player speed is "Host"
    void modWheel  (int value7bit);
    void allNotesOff();
    void reset();

    // Produces exactly numSamples mono samples in the range [-1, 1].
    void render (float* out, int numSamples);

    // For the UI: current step of every voice (-1 = idle) – thread safe.
    int  currentStep (int voice) const { return uiStep[(size_t) voice].load (std::memory_order_relaxed); }
    bool voiceGate   (int voice) const { return uiGate[(size_t) voice].load (std::memory_order_relaxed); }

private:
    struct Voice
    {
        bool    running     = false;    // has been started, ticks are running
        bool    keyDown     = false;    // MIDI key held
        int     note        = 60;       // played MIDI note (incl. arp)
        double  pitch       = 60.0;     // current pitch in semitones (glide)
        double  glideRate   = 0.0;      // semitones per tick
        int     stepIndex   = 0;
        int     stepTimer   = 0;
        bool    looped      = false;    // the sequence has jumped back to its loop start since the note began
        Step    step;
        int     pw          = 2048;
        int     pwDir       = 1;
        int     tickCount   = 0;
        int64_t nextTick    = 0;        // cycle of the next tick
        int64_t startAt     = -1;       // pending (hard restart) start cycle
        bool    releaseAfterStart = false; // key released before the (hard restart) start
        int64_t gateOffAt   = -1;       // cycle the gate went off (for parking)
        bool    parked      = false;    // oscillator stopped with the test bit (clean mode)
        uint8_t ctrl        = 0;
        uint64_t age        = 0;        // for voice stealing
    };

    bool chipIsQuiet() const;                // no voice can make a sound (clean mode)
    int64_t quietSince = -1;                 // cycle since which the chip is quiet
    bool idle = false;                       // chip not clocked to save CPU

    const Instrument& instFor (int v) const;
    const Sequence*   seqFor  (int v) const;

    void triggerVoice (int v, int note, bool legato);
    void releaseVoice (int v);
    void startVoice   (int v);            // the actual start after hard restart
    void tickVoice    (int v, bool first);
    void applyStep    (int v, bool entered = true);
    void writeVoice   (int v);
    void tickGlobal();
    void writeFilter();
    void runEventsAt  (int64_t cycle);
    int64_t nextEventCycle() const;
    void write (int reg, uint8_t value);

    void applyChipSettings();
    void updateTickRate();
    double hostBpm = 125.0;
    void settle (double seconds);       // run the chip silently so DC steps die away

    std::unique_ptr<reSIDfp::residfp> sid;
    const std::array<Sequence, kNumVoices>* sequences = nullptr;

    Patch  patch;
    bool   chipIs6581 = true, chipNtsc = false;
    float  chipFilterChar = -1.0f;
    int    chipNoiseLevel = -1;

    double sampleRate     = 44100.0;
    double clockHz        = 985248.0;
    int    cyclesPerTick  = 19705;
    double cyclesPerSample = 985248.0 / 44100.0;
    double cycleFrac      = 0.0;

    int64_t now           = 0;          // emulated cycle counter
    int64_t nextGlobal    = 0;
    int     globalTicks   = 0;
    int     filterOffset  = 0;
    int     seqCutoff     = -1;         // cutoff set by a filter table step (-1 = use the knob)

    // filter envelope (runs on the global tick)
    enum class EnvStage { Idle, Attack, Decay, Sustain, Release };
    EnvStage fEnvStage    = EnvStage::Idle;
    double   fEnvLevel    = 0.0;          // 0..1
    void     tickFilterEnvelope();

    std::array<Voice, kNumVoices> voices;
    uint64_t ageCounter   = 0;

    // Note stacks for mono and arp modes
    std::vector<int> held;              // in press order
    int     arpIndex      = 0;
    int     arpTimer      = 0;

    double  bend          = 0.0;        // semitones
    double  mod           = 0.0;        // 0..1

    std::array<uint8_t, 32> shadow {};

    std::vector<short> tmp;
    std::vector<float> fifo;
    int fifoRead = 0, fifoWrite = 0, fifoCount = 0;

    std::array<std::atomic<int>, kNumVoices>  uiStep;
    std::array<std::atomic<bool>, kNumVoices> uiGate;
};

} // namespace bk
